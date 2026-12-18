/**
 * @file hdc_statusbar_fw.c
 * Firmware side of the HD status bar: collects the state, keeps the strip
 * and hands it to the display (see hdc_statusbar.h).
 */
#include "hdc_statusbar.h"
#include "hdc_app.h"
#include "momentum_settings.h"
#include <furi.h>
#include <furi_hal_display.h>
#include <furi_hal_power.h>
#include <furi_hal_rtc.h>
#include <datetime.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

/* Cached by hdc_statusbar_poll() (timer task), read by the GUI thread. A torn
 * read only costs one extra redraw a second later. */
typedef struct {
    bool time_valid;
    uint8_t hour, minute, day, month;
    bool battery_valid;
    uint8_t battery_pct;
    bool charging;
    bool stealth;
} HdcStatusCache;

static volatile HdcStatusCache cache;
static uint32_t poll_count = 0;

static char title[HDC_STATUSBAR_TITLE_LEN];

static uint16_t* strip = NULL;
static HdcStatusState shown;
static bool shown_valid = false;

void hdc_statusbar_set_enabled(bool enabled) {
    momentum_settings_set_hd_statusbar(enabled);
}

bool hdc_statusbar_is_enabled(void) {
    return momentum_settings_get_hd_statusbar();
}

void hdc_statusbar_set_title(const char* t) {
    char buf[HDC_STATUSBAR_TITLE_LEN] = {0};
    if(t) strlcpy(buf, t, sizeof(buf));
    FURI_CRITICAL_ENTER();
    memcpy(title, buf, sizeof(title));
    FURI_CRITICAL_EXIT();
}

void hdc_statusbar_poll(void) {
    HdcStatusCache c;
    memcpy(&c, (const void*)&cache, sizeof(c));
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    c.time_valid = dt.year >= 2024 && dt.month >= 1 && dt.month <= 12;
    c.hour = dt.hour;
    /* Settings -> System -> Time Format */
    if(furi_hal_rtc_get_locale_timeformat() == FuriHalRtcLocaleTimeFormat12h) {
        c.hour = dt.hour % 12;
        if(c.hour == 0) c.hour = 12;
    }
    c.minute = dt.minute;
    c.day = dt.day;
    c.month = dt.month;
    c.stealth = furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode);
    /* The fuel gauge sits on I2C: every 5 s is plenty for a percentage. */
    if(poll_count++ % 5 == 0) {
        c.battery_pct = furi_hal_power_get_pct();
        c.charging = furi_hal_power_is_charging();
        c.battery_valid = true;
    }
    memcpy((void*)&cache, &c, sizeof(c));
}

bool hdc_statusbar_needs_redraw(void) {
    if(!shown_valid) return true;
    HdcStatusCache c;
    memcpy(&c, (const void*)&cache, sizeof(c));
    return c.time_valid != shown.time_valid || c.minute != shown.minute ||
           c.hour != shown.hour || c.battery_pct != shown.battery_pct ||
           c.charging != shown.charging || c.battery_valid != shown.battery_valid ||
           c.stealth != shown.stealth;
}

static bool panel_has_room(void) {
    return furi_hal_display_get_h_res() == HDC_STATUSBAR_W && furi_hal_display_get_v_res() >= 150;
}

uint16_t hdc_statusbar_frame(
    bool sd,
    bool sd_error,
    bool bt,
    bool bt_connected,
    bool wifi,
    bool rpc,
    bool locked) {
    if(!panel_has_room() || !hdc_statusbar_is_enabled()) {
        furi_hal_display_topbar_set(NULL, 0);
        shown_valid = false;
        return 0;
    }
    if(!strip) {
#ifdef ESP_PLATFORM
        strip = heap_caps_malloc(
            HDC_STATUSBAR_W * HDC_STATUSBAR_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
        if(!strip) strip = malloc(HDC_STATUSBAR_W * HDC_STATUSBAR_H * sizeof(uint16_t));
        if(!strip) return 0;
        /* First frame after boot: read the values now instead of waiting for the timer. */
        hdc_statusbar_poll();
    }

    HdcStatusState st;
    memset(&st, 0, sizeof(st));
    HdcStatusCache c;
    memcpy(&c, (const void*)&cache, sizeof(c));
    st.time_valid = c.time_valid;
    st.hour = c.hour;
    st.minute = c.minute;
    st.day = c.day;
    st.month = c.month;
    st.battery_valid = c.battery_valid;
    st.battery_pct = c.battery_pct;
    st.charging = c.charging;
    st.stealth = c.stealth;
    st.sd = sd;
    st.sd_error = sd_error;
    st.bt = bt;
    st.bt_connected = bt_connected;
    st.wifi = wifi;
    st.rpc = rpc;
    st.locked = locked;
    st.accent = hdc_app_theme_accent_rgb();
    FURI_CRITICAL_ENTER();
    memcpy(st.title, title, sizeof(st.title));
    FURI_CRITICAL_EXIT();
    st.title[sizeof(st.title) - 1] = 0;
    if(!st.title[0]) st.accent = 0; /* desktop and menus: Embo orange */

    if(!shown_valid || memcmp(&st, &shown, sizeof(st)) != 0) {
        hdc_statusbar_render(strip, HDC_STATUSBAR_W, &st);
        shown = st;
        shown_valid = true;
        furi_hal_display_topbar_set(strip, HDC_STATUSBAR_H);
        furi_hal_display_topbar_invalidate();
    } else {
        furi_hal_display_topbar_set(strip, HDC_STATUSBAR_H);
    }
    return HDC_STATUSBAR_H;
}
