/**
 * @file nui_app.h
 * Building blocks for native HD app screens (cards, footer bar, rings,
 * scrollbar). Used by built-in apps' own views; everything draws on the
 * surface from nui_screen_begin().
 */
#pragma once
#include "nui.h"
#include "nui_dialog.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NUI_FOOTER_H 24

/** Card row: optional badge square on the left (badge text, coloured),
 *  title in the body font, optional sub line in the small font. */
void nui_card_row(
    NuiSurface* s,
    const NuiTheme* t,
    int x,
    int y,
    int w,
    int h,
    const char* badge,
    uint16_t badge_color,
    const char* title,
    const char* sub,
    bool selected);

/** Footer bar at the bottom: left/right pills (NULL = none), centre text
 *  in the small font (dim). Returns the y of the bar's top edge. */
int nui_footer(
    NuiSurface* s,
    const NuiTheme* t,
    const char* left,
    const char* center,
    const char* right);

/** Thin vertical scrollbar (nothing if count <= visible). */
void nui_scrollbar(NuiSurface* s, const NuiTheme* t, int x, int y, int h, size_t first, size_t visible, size_t count);

/** Anti-aliased ring (circle outline) of radius r and thickness th. */
void nui_ring(NuiSurface* s, int cx, int cy, float r, float th, uint16_t c);
/** Anti-aliased filled disc. */
void nui_disc(NuiSurface* s, int cx, int cy, float r, uint16_t c);

/** Horizontal level meter (0..255) with rounded track. */
void nui_meter(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, uint8_t level, uint16_t c);

/** Native progress screen (updates, transfers): ring with the percent on the
 *  left, title/status/detail on the right, optional pills at the bottom.
 *  percent > 100: unknown, the ring shows a running segment (phase 0..255). */
typedef struct {
    const char* title;
    const char* status;
    const char* detail; /* small, dim (sizes, speed, file) */
    const char* note; /* small line above the pills ("Do not power off") */
    const char* left; /* pill labels, NULL = none */
    const char* right;
    uint8_t percent;
    uint8_t phase;
    bool error;
} NuiProgress;

void nui_progress_draw(NuiSurface* s, const NuiTheme* t, const NuiProgress* p);

/** Small rounded chip with text; returns its width. */
int nui_chip(NuiSurface* s, const NuiFont* f, int x, int y, const char* label, uint16_t bg, uint16_t fg);

/** 22x22 file icons: folder, document with extension label, "parent folder" arrow. */
void nui_icon_folder(NuiSurface* s, int x, int y, uint16_t c, uint16_t c2);
void nui_icon_doc(NuiSurface* s, const NuiTheme* t, int x, int y, const char* ext, uint16_t c);
void nui_icon_back(NuiSurface* s, int x, int y, uint16_t c);
/** 1-bpp XBM (LSB first, rows padded to bytes) at integer 2x, pixel-sharp. */
void nui_bitmap_2x(NuiSurface* s, int x, int y, const uint8_t* data, int w, int h, uint16_t c);

#ifdef __cplusplus
}
#endif
