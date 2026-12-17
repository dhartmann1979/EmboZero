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
/** Accent of the running app as RGB888, 0 when no app runs (status bar). */
uint32_t hdc_app_theme_accent_rgb(void);
/** Text colour on the given field (byte-swapped RGB565 both). */
uint16_t hdc_app_theme_ink(uint16_t field);

/** Hand the look to the display for the frame about to be committed. */
void hdc_app_theme_commit(void);

/* ---- Native HD drawing for apps ------------------------------------------
 * An app's draw callback may paint the whole 320x170 colour screen itself:
 * hdc_app_surface_begin() hands out the display backdrop (byte-swapped
 * RGB565) together with the colours of the app look, the app draws into it
 * and calls hdc_app_surface_end(). It then leaves the 128x64 canvas empty
 * (canvas_clear only). begin() returns false on mono screens or with the
 * native look switched off: draw the classic 128x64 picture then. */
typedef struct {
    uint16_t* px;
    int16_t w, h;
    int16_t stride; /* pixels */
    uint16_t bg; /* screen background */
    uint16_t bg2; /* bottom of the background gradient */
    uint16_t panel; /* raised surfaces, header/footer bars */
    uint16_t text; /* primary text */
    uint16_t text_dim; /* secondary text */
    uint16_t accent; /* the app's colour */
    uint16_t on_accent; /* text on the accent */
} HdcAppSurface;

typedef enum {
    HdcAppFontTiny, /* JetBrains Mono 9 px: axis labels */
    HdcAppFontMono, /* JetBrains Mono 11 px semibold: numbers */
    HdcAppFontSmall, /* IBM Plex Sans 11 px semibold */
    HdcAppFontBody, /* IBM Plex Sans 13 px */
    HdcAppFontTitle, /* IBM Plex Sans 17 px semibold */
} HdcAppFont;

bool hdc_app_surface_begin(HdcAppSurface* s);
void hdc_app_surface_end(void);

/** Byte-swapped RGB565 from RGB888. */
uint16_t hdc_app_rgb(uint32_t rgb);
/** Mix two byte-swapped colours, a = 0..255 weight of fg. */
uint16_t hdc_app_mix(uint16_t bg, uint16_t fg, uint8_t a);

void hdc_app_fill(HdcAppSurface* s, int x, int y, int w, int h, uint16_t c);
void hdc_app_fill_round(HdcAppSurface* s, int x, int y, int w, int h, int r, uint16_t c);
/** Vertical gradient c0 (top) -> c1 (bottom). */
void hdc_app_vgrad(HdcAppSurface* s, int x, int y, int w, int h, uint16_t c0, uint16_t c1);
/** Text with its top at y; returns the advance. max_w > 0 clips with an ellipsis. */
int hdc_app_text(HdcAppSurface* s, HdcAppFont f, int x, int y, const char* utf8, uint16_t c, int max_w);
int hdc_app_text_width(HdcAppFont f, const char* utf8);
/** Line height and ascent of a font in pixels. */
int hdc_app_font_height(HdcAppFont f);
int hdc_app_font_ascent(HdcAppFont f);

#ifdef __cplusplus
}
#endif
