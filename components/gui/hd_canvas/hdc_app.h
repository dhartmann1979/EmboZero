/**
 * @file hdc_app.h
 * App look ("Akzentleiste"): every app gets its own muted accent colour that
 * matches Embo and the logo. On the HD screen the filled boxes an app draws
 * (selection bars, buttons, scrollbars, progress bars) take that colour, text
 * and lines stay warm white, and a thin accent bar runs down the left edge.
 * Native lists (submenu, variable item list) use the accent for the
 * selection. The loader picks the colour from the app's category (the SD
 * folder of the .fap, e.g. /ext/apps/NFC) or its appid; an app may pick its
 * own colour. Off when the native menu look is switched off.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HdcAppAccentBrand, /* Embo orange: Sub-GHz, settings, everything else */
    HdcAppAccentNfc,
    HdcAppAccentRfid, /* 125 kHz RFID, iButton */
    HdcAppAccentInfrared,
    HdcAppAccentBluetooth, /* BLE, USB, nRF24 */
    HdcAppAccentWifi, /* WLAN, ESP-NOW */
    HdcAppAccentTools, /* GPIO, tools, debug, media */
    HdcAppAccentGames,
    HdcAppAccentCount,
} HdcAppAccent;

/** RGB888 of an accent (for app code that draws its own colour). */
uint32_t hdc_app_accent_rgb(HdcAppAccent accent);

/** Accent for an app: by SD category folder in `path` first, then by appid. */
HdcAppAccent hdc_app_accent_for(const char* appid, const char* path);

/** Called by the loader when an app starts / ends. */
void hdc_app_theme_begin(const char* appid, const char* path);
void hdc_app_theme_end(void);

/** Let the running app choose its colour (RGB888). */
void hdc_app_theme_set_rgb(uint32_t rgb);

/** True while an app runs and the native look is on. */
bool hdc_app_theme_active(void);
/** Accent of the running app, byte-swapped RGB565. */
uint16_t hdc_app_theme_accent(void);
/** Text colour on the given field (byte-swapped RGB565 both). */
uint16_t hdc_app_theme_ink(uint16_t field);

/** Hand the look to the display for the frame about to be committed. */
void hdc_app_theme_commit(void);

#ifdef __cplusplus
}
#endif
