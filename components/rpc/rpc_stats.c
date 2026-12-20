/**
 * @file rpc_stats.c
 * Property categories for the Embo Zero Studio:
 *   "stats" – live hardware values for the statistics page (memory, CPU load
 *             per core, chip temperature, uptime, Wi-Fi, busiest tasks).
 *   "theme" – the stored look (profile, custom colour, scaling, menus, bar),
 *             changed by starting the Theme app with "studio ..." arguments.
 * CPU loads are deltas since the previous "stats" request (first call: since
 * boot), so the Studio polls about once a second.
 */
#include "rpc_stats.h"

#include <furi.h>
#include <furi_hal_display.h>
#include <furi_hal_light.h>
#include <notification/notification.h>
#include <momentum_settings.h>
#include <notification/notification_app.h>

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <esp_clk_tree.h>
#include <driver/temperature_sensor.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STATS_MAX_TASKS 48
#define STATS_TOP_TASKS 10

typedef struct {
    TaskHandle_t handle;
    configRUN_TIME_COUNTER_TYPE runtime;
} StatsTaskPrev;

static FuriMutex* stats_mutex = NULL;
static StatsTaskPrev stats_prev[STATS_MAX_TASKS];
static size_t stats_prev_count = 0;
static configRUN_TIME_COUNTER_TYPE stats_prev_idle[2];
static uint64_t stats_prev_time = 0;
static temperature_sensor_handle_t stats_tsens = NULL;

static float stats_temperature(bool* ok) {
    *ok = false;
    if(!stats_tsens) {
        temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
        if(temperature_sensor_install(&cfg, &stats_tsens) != ESP_OK) {
            stats_tsens = NULL;
            return 0;
        }
    }
    float c = 0;
    if(temperature_sensor_enable(stats_tsens) == ESP_OK) {
        *ok = temperature_sensor_get_celsius(stats_tsens, &c) == ESP_OK;
        temperature_sensor_disable(stats_tsens);
    }
    return c;
}

static configRUN_TIME_COUNTER_TYPE stats_prev_runtime(TaskHandle_t h, bool* found) {
    for(size_t i = 0; i < stats_prev_count; i++) {
        if(stats_prev[i].handle == h) {
            *found = true;
            return stats_prev[i].runtime;
        }
    }
    *found = false;
    return 0;
}

static int stats_core(TaskHandle_t h) {
    const BaseType_t c = xTaskGetCoreID(h);
    return c == tskNO_AFFINITY ? -1 : (int)c;
}

typedef struct {
    const char* name;
    uint32_t load_x10; /* per mille of one core */
    uint32_t stack_free;
    int core;
} StatsTop;

void rpc_stats_get(PropertyValueCallback out, char sep, void* context) {
    furi_check(out);
    if(!stats_mutex) stats_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    furi_mutex_acquire(stats_mutex, FuriWaitForever);

    FuriString* key = furi_string_alloc();
    FuriString* value = furi_string_alloc();
    PropertyValueContext ctx = {
        .key = key, .value = value, .out = out, .sep = sep, .last = false, .context = context};

    property_value_out(&ctx, NULL, 2, "format", "major", "1");
    property_value_out(&ctx, NULL, 2, "format", "minor", "0");

    /* uptime and clocks */
    const uint64_t now = (uint64_t)esp_timer_get_time();
    property_value_out(&ctx, "%lu", 2, "uptime", "s", (unsigned long)(now / 1000000ULL));
    uint32_t cpu_hz = 0;
    esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &cpu_hz);
    property_value_out(&ctx, "%lu", 2, "cpu", "mhz", (unsigned long)(cpu_hz / 1000000));

    /* memory */
    property_value_out(
        &ctx, "%u", 2, "heap", "free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    property_value_out(
        &ctx, "%u", 2, "heap", "total", (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    property_value_out(
        &ctx,
        "%u",
        2,
        "heap",
        "min",
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    property_value_out(
        &ctx,
        "%u",
        2,
        "heap",
        "block",
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    property_value_out(
        &ctx, "%u", 2, "psram", "free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    property_value_out(
        &ctx, "%u", 2, "psram", "total", (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    property_value_out(
        &ctx, "%u", 2, "psram", "min", (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));

    /* temperature */
    bool temp_ok = false;
    const float temp = stats_temperature(&temp_ok);
    if(temp_ok) {
        /* no float printf on boards with newlib nano */
        const int t10 = (int)(temp * 10.0f + (temp < 0 ? -0.5f : 0.5f));
        property_value_out(
            &ctx, "%s%d.%d", 2, "temp", "chip", t10 < 0 ? "-" : "", abs(t10) / 10, abs(t10) % 10);
    }

    /* tasks and CPU load (delta since the last request) */
    const UBaseType_t n_alloc = uxTaskGetNumberOfTasks() + 4;
    TaskStatus_t* tasks = malloc(sizeof(TaskStatus_t) * n_alloc);
    configRUN_TIME_COUNTER_TYPE total = 0;
    const UBaseType_t n = uxTaskGetSystemState(tasks, n_alloc, &total);
    property_value_out(&ctx, "%u", 2, "tasks", "count", (unsigned)n);

    /* first request: no previous sample yet, loads read 0 (32-bit run time
     * counters wrap after ~71 min, so "since boot" would be wrong) */
    const uint64_t span = stats_prev_time ? now - stats_prev_time : 0;
    StatsTop top[STATS_TOP_TASKS];
    size_t top_n = 0;
    for(int core = 0; core < portNUM_PROCESSORS && core < 2; core++) {
        TaskHandle_t idle = xTaskGetIdleTaskHandleForCore(core);
        configRUN_TIME_COUNTER_TYPE rt = 0;
        for(UBaseType_t i = 0; i < n; i++)
            if(tasks[i].xHandle == idle) rt = tasks[i].ulRunTimeCounter;
        const uint64_t idle_delta = (configRUN_TIME_COUNTER_TYPE)(rt - stats_prev_idle[core]);
        stats_prev_idle[core] = rt;
        unsigned load = 0;
        if(span > 0) {
            const uint64_t idle_pm = idle_delta * 1000ULL / span;
            load = idle_pm >= 1000 ? 0 : (unsigned)(1000 - idle_pm);
        }
        char name[8];
        snprintf(name, sizeof(name), "load%d", core);
        property_value_out(&ctx, "%u.%u", 2, "cpu", name, load / 10, load % 10);
    }

    for(UBaseType_t i = 0; i < n; i++) {
        bool found = false;
        const configRUN_TIME_COUNTER_TYPE prev = stats_prev_runtime(tasks[i].xHandle, &found);
        /* unsigned subtraction keeps the delta right across a counter wrap;
         * a task new since the last sample has no delta yet */
        const uint64_t delta =
            found ? (configRUN_TIME_COUNTER_TYPE)(tasks[i].ulRunTimeCounter - prev) : 0;
        const uint32_t pm = span ? (uint32_t)(delta * 1000ULL / span) : 0;
        if(!strncmp(tasks[i].pcTaskName, "IDLE", 4)) continue;
        StatsTop t = {
            .name = tasks[i].pcTaskName,
            .load_x10 = pm > 1000 ? 1000 : pm,
            .stack_free = (uint32_t)tasks[i].usStackHighWaterMark,
            .core = stats_core(tasks[i].xHandle),
        };
        /* insertion into the top list (largest load first) */
        size_t pos = top_n;
        while(pos > 0 && top[pos - 1].load_x10 < t.load_x10) pos--;
        if(pos < STATS_TOP_TASKS) {
            const size_t last = top_n < STATS_TOP_TASKS ? top_n : STATS_TOP_TASKS - 1;
            for(size_t j = last; j > pos; j--) top[j] = top[j - 1];
            top[pos] = t;
            if(top_n < STATS_TOP_TASKS) top_n++;
        }
    }
    for(size_t i = 0; i < top_n; i++) {
        char idx[4];
        snprintf(idx, sizeof(idx), "%u", (unsigned)i);
        property_value_out(&ctx, NULL, 3, "task", idx, "name", top[i].name);
        property_value_out(
            &ctx, "%lu.%lu", 3, "task", idx, "cpu", top[i].load_x10 / 10, top[i].load_x10 % 10);
        property_value_out(&ctx, "%lu", 3, "task", idx, "stack", (unsigned long)top[i].stack_free);
        property_value_out(&ctx, "%d", 3, "task", idx, "core", top[i].core);
    }

    /* remember this sample */
    stats_prev_count = 0;
    for(UBaseType_t i = 0; i < n && stats_prev_count < STATS_MAX_TASKS; i++) {
        stats_prev[stats_prev_count].handle = tasks[i].xHandle;
        stats_prev[stats_prev_count].runtime = tasks[i].ulRunTimeCounter;
        stats_prev_count++;
    }
    stats_prev_time = now;
    free(tasks);

    /* Wi-Fi (only while connected as a station) */
    wifi_ap_record_t ap;
    const bool wifi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    property_value_out(&ctx, NULL, 2, "wifi", "connected", wifi ? "1" : "0");
    if(wifi) {
        property_value_out(&ctx, NULL, 2, "wifi", "ssid", (const char*)ap.ssid);
        property_value_out(&ctx, "%d", 2, "wifi", "rssi", (int)ap.rssi);
        property_value_out(&ctx, "%u", 2, "wifi", "channel", (unsigned)ap.primary);
        esp_netif_t* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        esp_netif_ip_info_t ip;
        if(sta && esp_netif_get_ip_info(sta, &ip) == ESP_OK)
            property_value_out(&ctx, IPSTR, 2, "wifi", "ip", IP2STR(&ip.ip));
    }

    ctx.last = true;
    property_value_out(&ctx, NULL, 2, "end", "ok", "1");

    furi_string_free(key);
    furi_string_free(value);
    furi_mutex_release(stats_mutex);
}

static volatile uint32_t embo_job_tick = 0;

bool rpc_embo_job_active(void) {
    return embo_job_tick && furi_get_tick() - embo_job_tick < furi_ms_to_ticks(4000);
}

static PropertyValueCallbackGetter embo_pet_getter = NULL;
static RpcEmboPetCommand embo_pet_command = NULL;

void rpc_embo_pet_register(PropertyValueCallbackGetter get, RpcEmboPetCommand command) {
    embo_pet_getter = get;
    embo_pet_command = command;
}

bool rpc_embo_pet_get(PropertyValueCallback out, char sep, void* context) {
    if(!embo_pet_getter) return false;
    embo_pet_getter(out, sep, context);
    return true;
}

const char* rpc_embo_command(const char* cmd) {
    if(!strncmp(cmd, "pet.", 4) || !strncmp(cmd, "env.", 4)) {
        return embo_pet_command ? embo_pet_command(cmd) : "off";
    }
    if(!strncmp(cmd, "progress.", 9)) {
        const char* v = cmd + 9;
        if(!strcmp(v, "end")) {
            embo_job_tick = 0;
            notification_led_progress_end();
            return "ok";
        }
        embo_job_tick = furi_get_tick() | 1;
        if(!strcmp(v, "busy")) {
            notification_led_progress(NotificationLedProgressBusy, 0, 0);
        } else {
            notification_led_progress(NotificationLedProgressFill, (uint8_t)atoi(v), 0);
        }
    }
    return "ok";
}

void rpc_theme_get(PropertyValueCallback out, char sep, void* context) {
    furi_check(out);
    FuriString* key = furi_string_alloc();
    FuriString* value = furi_string_alloc();
    PropertyValueContext ctx = {
        .key = key, .value = value, .out = out, .sep = sep, .last = false, .context = context};

    NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
    const NotificationSettings* s = &n->settings;
    property_value_out(&ctx, NULL, 2, "format", "major", "1");
    property_value_out(&ctx, "%u", 2, "color", "field", (unsigned)s->ui_color_index);
    property_value_out(&ctx, "%u", 2, "color", "ink", (unsigned)s->ui_fg_color_index);
    property_value_out(&ctx, "%u", 2, "color", "profile_base", (unsigned)UI_COLOR_PROFILE_BASE);
    property_value_out(&ctx, "%u", 2, "color", "custom_index", (unsigned)UI_COLOR_CUSTOM_INDEX);
    if(s->ui_custom_color_set)
        property_value_out(
            &ctx, "%06lX", 2, "color", "custom", (unsigned long)(s->ui_custom_color & 0xFFFFFF));
    /* LED ring (Studio mirrors it on its knob ring) */
    property_value_out(&ctx, "%06lX", 2, "led", "color", (unsigned long)(s->led_color & 0xFFFFFF));
    property_value_out(&ctx, "%u", 2, "led", "brightness", (unsigned)(s->led_brightness * 100.0f + 0.5f));
    property_value_out(&ctx, "%u", 2, "led", "effect", (unsigned)s->led_effect);
    property_value_out(&ctx, "%lu", 2, "led", "speed", (unsigned long)s->led_speed_tick_ms);
    property_value_out(&ctx, "%lu", 2, "led", "timeout", (unsigned long)s->led_off_delay_ms);
    property_value_out(&ctx, "%u", 2, "led", "count", (unsigned)furi_hal_light_pixel_count());
    const bool hd = furi_hal_display_get_h_res() > 128;
    property_value_out(&ctx, NULL, 2, "display", "hd", hd ? "1" : "0");
    property_value_out(&ctx, "%u", 2, "display", "scale", (unsigned)n->ui_scale_mode);
    property_value_out(&ctx, "%u", 2, "display", "menus", (unsigned)n->ui_native_menus);
    ctx.last = true;
    property_value_out(
        &ctx, NULL, 2, "display", "statusbar", momentum_settings_get_hd_statusbar() ? "1" : "0");
    furi_record_close(RECORD_NOTIFICATION);

    furi_string_free(key);
    furi_string_free(value);
}
