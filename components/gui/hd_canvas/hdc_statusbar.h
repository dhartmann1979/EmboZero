/**
 * @file hdc_statusbar.h
 * HD status bar: a native 320x14 strip at the top of colour panels that stays
 * visible on every screen (desktop, menus, apps, third-party FAPs).
 *
 *   left   accent mark + name of the running app ("Embo" on the desktop)
 *   right  state icons (lock, mute, USB/Studio link, Bluetooth, WLAN, SD),
 *          date, clock, battery level with percentage and charge bolt
 *
 * The 128x64 UI moves into the 320x156 area below it (same 2.4375 scale as
 * before, so nothing gets smaller). The bar is drawn in the Embo colours
 * (warm black, warm white, the app's accent line) independent of the colour
 * profile, so every screen looks the same at the top.
 *
 * The renderer is plain C over a pixel buffer so the PC preview
 * (tools/native_ui/hd_host) can draw exactly the same picture.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HDC_STATUSBAR_H 14
#define HDC_STATUSBAR_W 320
#define HDC_STATUSBAR_TITLE_LEN 28

typedef struct {
    bool time_valid;
    uint8_t hour, minute;
    uint8_t day, month;
    bool battery_valid;
    uint8_t battery_pct;
    bool charging;
    bool sd; /* card mounted */
    bool sd_error; /* card present but not usable */
    bool bt; /* Bluetooth on */
    bool bt_connected;
    bool wifi; /* WLAN connected */
    bool rpc; /* Studio / qFlipper session over USB or BLE */
    bool locked;
    bool stealth; /* silent mode */
    uint32_t accent; /* RGB888 of the accent line (app colour or Embo orange) */
    char title[HDC_STATUSBAR_TITLE_LEN];
} HdcStatusState;

/** Draw the bar into `px` (byte-swapped RGB565, HDC_STATUSBAR_W x HDC_STATUSBAR_H, stride in pixels). */
void hdc_statusbar_render(uint16_t* px, int stride, const HdcStatusState* st);

/* ---- firmware side (hdc_statusbar_fw.c) --------------------------------- */

/** On/off (Settings > Sound & Display > Status Bar). Default on. */
void hdc_statusbar_set_enabled(bool enabled);
bool hdc_statusbar_is_enabled(void);

/** Title shown on the left; NULL or "" shows "Embo". Called by the loader. */
void hdc_statusbar_set_title(const char* title);

/** Cached values the timer refreshes (battery is read over I2C, so not per frame). */
void hdc_statusbar_poll(void);

/** True if the cached clock/battery differ from what the bar shows now. */
bool hdc_statusbar_needs_redraw(void);

/** Called by the GUI thread every frame with the flags it knows; renders the
 *  strip when something changed and hands it to the display. Returns the
 *  height the bar takes (0 when off or the panel has no room for it). */
uint16_t hdc_statusbar_frame(
    bool sd,
    bool sd_error,
    bool bt,
    bool bt_connected,
    bool wifi,
    bool rpc,
    bool locked);

#ifdef __cplusplus
}
#endif
