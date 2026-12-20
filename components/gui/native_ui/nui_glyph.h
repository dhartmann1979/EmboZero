/**
 * @file nui_glyph.h
 * Small vector glyphs for native HD screens (quick menu, theme screens):
 * anti-aliased lines and arcs, drawn at any size without bitmaps.
 */
#pragma once
#include "nui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NuiVGlyphBluetooth,
    NuiVGlyphWifi,
    NuiVGlyphLink, /* qFlipper bridge */
    NuiVGlyphUsb, /* USB mass storage */
    NuiVGlyphGlobe, /* web file server */
    NuiVGlyphMesh,
    NuiVGlyphPalette,
    NuiVGlyphLock,
    NuiVGlyphUnlock,
    NuiVGlyphBack, /* the Back key: curved arrow */
    NuiVGlyphBolt, /* charging */
    NuiVGlyphCheck,
    NuiVGlyphCount,
} NuiVGlyph;

/** Anti-aliased line with round caps, width w (px), colour c at alpha a. */
void nui_line(NuiSurface* s, float x0, float y0, float x1, float y1, float w, uint16_t c, uint8_t a);

/** Anti-aliased arc around (cx, cy): radius r, width w, from angle a0 to a1
 *  in degrees (0 = right, 90 = up, counter-clockwise), round caps. */
void nui_arc(NuiSurface* s, float cx, float cy, float r, float a0, float a1, float w, uint16_t c);

/** Draw glyph g into the square box (x, y, size, size). */
void nui_vglyph(NuiSurface* s, NuiVGlyph g, int x, int y, int size, uint16_t c);

/** Colour sprite with alpha (RGB565 byte-swapped + 8-bit alpha), clipped. */
void nui_sprite(NuiSurface* s, int x, int y, const uint16_t* rgb, const uint8_t* alpha, int w, int h);

/** Colour sprite scaled to dw x dh (box filter, for shrinking), clipped. */
void nui_sprite_scaled(
    NuiSurface* s,
    int x,
    int y,
    const uint16_t* rgb,
    const uint8_t* alpha,
    int w,
    int h,
    int dw,
    int dh);

#ifdef __cplusplus
}
#endif
