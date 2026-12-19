/**
 * @file nui.h
 * Native UI: small anti-aliased 2D renderer for the colour T-Embed screens.
 *
 * Draws into a plain RGB565 surface (byte-swapped, the order the ST7789 DMA
 * path expects). Views that render natively paint the display backdrop with it
 * and leave the 128x64 mono canvas empty.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "nui_assets.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t* px;
    int16_t w, h;
    int16_t stride; /* in pixels */
} NuiSurface;

/** Byte-swapped RGB565 from 8-bit RGB. */
static inline uint16_t nui_rgb(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t v = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return (uint16_t)((v << 8) | (v >> 8));
}

/** Mix two byte-swapped colours, a = 0..255 weight of `fg`. */
uint16_t nui_mix(uint16_t bg, uint16_t fg, uint8_t a);

void nui_fill_rect(NuiSurface* s, int x, int y, int w, int h, uint16_t c);
/** Vertical gradient c0 (top) -> c1 (bottom). */
void nui_fill_rect_vgrad(NuiSurface* s, int x, int y, int w, int h, uint16_t c0, uint16_t c1);
/** Filled rounded rectangle with anti-aliased corners. */
void nui_fill_round_rect(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c);

/** Rounded rectangle with a horizontal gradient c0 (left) -> c1 (right), anti-aliased corners. */
void nui_fill_round_rect_hgrad(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c0, uint16_t c1);
/** Blend colour c with alpha a (0..255) over a rounded rectangle (translucent fill). */
void nui_blend_round_rect(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c, uint8_t a);
/** 1-px anti-aliased outline of a rounded rectangle, colour c at alpha a. */
void nui_round_rect_outline(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c, uint8_t a);
/** Crescent moon (Die N8schicht), gradient c0 (top) -> c1 (bottom). */
void nui_moon(NuiSurface* s, int cx, int cy, int r, uint16_t c0, uint16_t c1);
/** Four-pointed sparkle star. */
void nui_sparkle(NuiSurface* s, int cx, int cy, int r, uint16_t c, uint8_t a);

/** Draw UTF-8 text with its top at y. Returns the advance width in pixels.
 *  max_w > 0 clips the text and ends it with an ellipsis when it does not fit. */
int nui_text(NuiSurface* s, const NuiFont* f, int x, int y, const char* utf8, uint16_t c, int max_w);
int nui_text_width(const NuiFont* f, const char* utf8);

/** Colour sprite for a mono menu icon (NULL if none exists at that size). */
const NuiIconEntry* nui_icon_find(const Icon* icon, uint8_t size);
/** Draw a colour icon in the accent colour `c` (gradient + red mark), or
 *  (tint=true) its whole shape flat in `c`. */
void nui_icon_draw(NuiSurface* s, const NuiIconEntry* e, int x, int y, bool tint, uint16_t c);

/** Colours of the active profile, derived from the display's field/ink. */
typedef struct {
    uint16_t bg; /* screen background */
    uint16_t bg2; /* bottom of the background gradient */
    uint16_t panel; /* raised surfaces (unselected rows, scrollbar track) */
    uint16_t accent; /* selection, highlights */
    uint16_t on_accent; /* text on the selection */
    uint16_t text; /* primary text */
    uint16_t text_dim; /* secondary text */
    /* N8schicht look (N8 Theme 2): glass panels and accent gradients */
    uint16_t accent2; /* second stop of the accent gradient */
    uint16_t glass; /* tint of glass panels (white on dark, white on light) */
    uint8_t glass_a; /* alpha of the glass fill */
    uint8_t border_a; /* alpha of the glass border */
    uint8_t light; /* 1 = light profile (Daylight) */
} NuiTheme;

/** Use an app's accent colour on top of the profile theme (night sky stays). */
void nui_theme_set_app_accent(NuiTheme* t, uint16_t accent);
/** N8 glass panel: translucent fill, hairline border and a top highlight. */
void nui_glass(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, int r);
/** N8 selection: soft accent fill with an accent border (text stays t->text). */
void nui_select(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, int r);

/** Build the theme from the current UI colours (furi_hal_display field/ink). */
void nui_theme_from_colors(NuiTheme* t, uint16_t field, uint16_t ink);

#ifdef __cplusplus
}
#endif
