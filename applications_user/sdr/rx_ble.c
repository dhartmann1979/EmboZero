/* BLE decoder: the ESP32-S3's own Bluetooth radio scans passively (2402/2426/2480 MHz advertising channels), every
 * advertisement goes through ble_proto.c. One line per device (address), kept up to date: type, name, values,
 * RSSI and how often it was seen. Trackers (AirTag, SmartTag, Tile, Google Find My) are marked.
 *
 * Radio ownership as in the Wardriver app: wlan_hal_survey_begin() leases the radio, the Bluetooth stack is set up
 * and torn down on the Wi-Fi worker, callbacks are drained before the lease ends. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "ble_proto.h"

#include <wifi/wlan_hal.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <string.h>

#define TAG "SdrBle"

#define ADV_QUEUE   48
#define MAX_DEVICES 40
#define ADV_MAX     62 /* advertising data + scan response */

typedef struct {
    uint8_t mac[6];
    int8_t rssi;
    bool random;
    uint8_t len;
    uint8_t data[ADV_MAX];
} Adv;

typedef struct {
    uint8_t mac[6];
    uint32_t serial; /* decoder view entry */
    uint32_t count;
    uint32_t first;
    uint32_t last;
    int8_t rssi;
    BleClass cls;
} Device;

typedef struct {
    RfSpectrumApp* app;
    FuriMessageQueue* queue;
    volatile uint32_t drops;
    volatile esp_err_t error;
    volatile int params; /* 0 waiting, 1 ok, 2 failed */
    volatile int started;
    bool owned;
    Device dev[MAX_DEVICES];
    uint8_t n;
    uint32_t trackers;
} BleCtx;

static BleCtx* volatile owner;
static volatile uint32_t in_callback;

static void gap_event(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* p) {
    __atomic_add_fetch(&in_callback, 1, __ATOMIC_ACQ_REL);
    BleCtx* c = __atomic_load_n(&owner, __ATOMIC_ACQUIRE);
    if(c && p) {
        if(event == ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT) {
            c->params = p->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS ? 1 : 2;
        } else if(event == ESP_GAP_BLE_SCAN_START_COMPLETE_EVT) {
            c->started = p->scan_start_cmpl.status == ESP_BT_STATUS_SUCCESS ? 1 : 2;
        } else if(event == ESP_GAP_BLE_SCAN_RESULT_EVT && p->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
            Adv a;
            memcpy(a.mac, p->scan_rst.bda, 6);
            a.rssi = (int8_t)p->scan_rst.rssi;
            a.random = p->scan_rst.ble_addr_type == BLE_ADDR_TYPE_RANDOM ||
                       p->scan_rst.ble_addr_type == BLE_ADDR_TYPE_RPA_RANDOM;
            size_t len = (size_t)p->scan_rst.adv_data_len + p->scan_rst.scan_rsp_len;
            if(len > ADV_MAX) len = ADV_MAX;
            if(len > sizeof(p->scan_rst.ble_adv)) len = sizeof(p->scan_rst.ble_adv);
            a.len = (uint8_t)len;
            memcpy(a.data, p->scan_rst.ble_adv, len);
            if(furi_message_queue_put(c->queue, &a, 0) != FuriStatusOk) c->drops++;
        }
    }
    __atomic_sub_fetch(&in_callback, 1, __ATOMIC_ACQ_REL);
}

static void setup_ble(void* context) {
    BleCtx* c = context;
    c->error = ESP_ERR_INVALID_STATE;
    if(esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_UNINITIALIZED ||
       esp_bt_controller_get_status() != ESP_BT_CONTROLLER_STATUS_IDLE)
        return;
    esp_bt_controller_config_t config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    config.ble_max_act = 1; /* one passive scanner */
    c->error = esp_bt_controller_init(&config);
    if(c->error != ESP_OK) return;
    c->owned = true;
    c->error = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if(c->error == ESP_OK) c->error = esp_bluedroid_init();
    if(c->error == ESP_OK) c->error = esp_bluedroid_enable();
    if(c->error == ESP_OK) c->error = esp_ble_gap_register_callback(gap_event);
    esp_ble_scan_params_t params = {
        .scan_type = BLE_SCAN_TYPE_PASSIVE, /* receive only: the SDR never transmits */
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50,
        .scan_window = 0x30,
        .scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE,
    };
    if(c->error == ESP_OK) c->error = esp_ble_gap_set_scan_params(&params);
}

static void start_scan(void* context) {
    BleCtx* c = context;
    c->error = esp_ble_gap_start_scanning(0);
}

static void stop_scan(void* context) {
    BleCtx* c = context;
    if(c->owned && esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) esp_ble_gap_stop_scanning();
}

static void release_ble(void* context) {
    BleCtx* c = context;
    if(!c->owned) return;
    if(esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) esp_bluedroid_disable();
    if(esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) esp_bluedroid_deinit();
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) esp_bt_controller_disable();
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) esp_bt_controller_deinit();
    c->owned = false;
}

static Device* find_device(BleCtx* c, const uint8_t mac[6], bool* fresh) {
    for(uint8_t i = 0; i < c->n; i++) {
        if(!memcmp(c->dev[i].mac, mac, 6)) {
            *fresh = false;
            return &c->dev[i];
        }
    }
    *fresh = true;
    Device* d;
    if(c->n < MAX_DEVICES) {
        d = &c->dev[c->n++];
    } else {
        /* replace the device seen longest ago (its screen entry stays as history) */
        d = &c->dev[0];
        for(uint8_t i = 1; i < c->n; i++)
            if(c->dev[i].last < d->last) d = &c->dev[i];
    }
    memset(d, 0, sizeof(*d));
    memcpy(d->mac, mac, 6);
    d->first = furi_get_tick();
    return d;
}

static void handle_adv(BleCtx* c, const Adv* a) {
    RfSpectrumApp* app = c->app;
    BleInfo info;
    ble_describe(a->data, a->len, &info);
    bool fresh;
    Device* d = find_device(c, a->mac, &fresh);
    d->count++;
    d->last = furi_get_tick();
    d->rssi = a->rssi;
    d->cls = info.cls;

    char meta[DEC_META_LEN], text[DEC_TEXT_LEN];
    snprintf(
        meta,
        sizeof(meta),
        "%02X:%02X:%02X:%02X %d dBm",
        a->mac[2],
        a->mac[3],
        a->mac[4],
        a->mac[5],
        a->rssi);
    const uint32_t secs = (d->last - d->first) / 1000u;
    snprintf(
        text,
        sizeof(text),
        "%s%s%s%s%s %s(%lux, %lus%s)",
        info.cls == BleClassTracker ? "! " : "",
        info.kind,
        info.name[0] ? " \"" : "",
        info.name,
        info.name[0] ? "\"" : "",
        info.detail[0] ? info.detail : "",
        (unsigned long)d->count,
        (unsigned long)secs,
        a->random ? ", zufaellige Adr." : "");
    if(fresh) {
        d->serial = decoder_view_add(app->decoder_view, meta, text);
        if(info.cls == BleClassTracker) {
            c->trackers++;
            if(app->settings.beep) sdr_audio_beep(2200, 80);
        } else if(app->settings.beep) {
            sdr_audio_beep(1500, 25);
        }
        if(app->settings.log_to_sd) {
            char line[DEC_META_LEN + DEC_TEXT_LEN + 24];
            snprintf(
                line,
                sizeof(line),
                "%02X:%02X:%02X:%02X:%02X:%02X;%d;%s;%s;%s",
                a->mac[0],
                a->mac[1],
                a->mac[2],
                a->mac[3],
                a->mac[4],
                a->mac[5],
                a->rssi,
                info.kind,
                info.name,
                info.detail);
            sdr_log(app, "ble.csv", line);
        }
    } else if((d->count & 3) == 0 || info.cls == BleClassSensor) {
        decoder_view_update(app->decoder_view, d->serial, meta, text);
    }
    /* level strip: RSSI of the newest advertisement, -100..-30 dBm */
    int lv = (a->rssi + 100) * 100 / 70;
    if(lv < 0) lv = 0;
    decoder_view_push_level(app->decoder_view, (uint8_t)lv);
}

int32_t ble_worker(void* context) {
    RfSpectrumApp* app = context;
    BleCtx* c = calloc(1, sizeof(BleCtx));
    if(!c) {
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        return 0;
    }
    c->app = app;
    c->queue = furi_message_queue_alloc(ADV_QUEUE, sizeof(Adv));
    if(!c->queue) {
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        free(c);
        return 0;
    }
    decoder_view_set_info(app->decoder_view, "Start ...");
    if(!wlan_hal_survey_begin(false)) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Funk belegt:\n%s", wlan_hal_survey_status());
        decoder_view_set_status(app->decoder_view, msg);
        furi_message_queue_free(c->queue);
        free(c);
        return 0;
    }
    __atomic_store_n(&owner, c, __ATOMIC_RELEASE);
    bool ok = wlan_hal_survey_run(setup_ble, c) && c->error == ESP_OK;
    uint32_t t0 = furi_get_tick();
    while(ok && !c->params && furi_get_tick() - t0 < 3000)
        furi_delay_ms(10);
    ok = ok && c->params == 1 && wlan_hal_survey_run(start_scan, c) && c->error == ESP_OK;
    if(!ok) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Bluetooth startet nicht\n(0x%x)", (unsigned)c->error);
        decoder_view_set_status(app->decoder_view, msg);
    }

    uint32_t last_info = 0;
    while(ok && app->dec_run) {
        Adv a;
        if(furi_message_queue_get(c->queue, &a, 50) == FuriStatusOk) {
            handle_adv(c, &a);
            unsigned burst = 0;
            while(burst++ < 16 && furi_message_queue_get(c->queue, &a, 0) == FuriStatusOk)
                handle_adv(c, &a);
        }
        const uint32_t now = furi_get_tick();
        if(now - last_info >= 500) {
            last_info = now;
            char info[24];
            if(c->drops) {
                snprintf(info, sizeof(info), "%u Ger. +", c->n);
                c->drops = 0;
            } else if(c->trackers) {
                snprintf(info, sizeof(info), "%u Ger. %luT", c->n, (unsigned long)c->trackers);
            } else {
                snprintf(info, sizeof(info), "%u Geraete", c->n);
            }
            decoder_view_set_info(app->decoder_view, info);
        }
    }

    __atomic_store_n(&owner, NULL, __ATOMIC_RELEASE);
    wlan_hal_survey_run(stop_scan, c);
    wlan_hal_survey_run(release_ble, c);
    while(__atomic_load_n(&in_callback, __ATOMIC_ACQUIRE))
        furi_delay_ms(1);
    wlan_hal_survey_end();
    furi_message_queue_free(c->queue);
    free(c);
    return 0;
}
