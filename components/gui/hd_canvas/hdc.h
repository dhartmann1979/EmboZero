/**
 * @file hdc.h
 * HD canvas: draws every Flipper canvas operation a second time, in the
 * panel's native resolution (320x170 on the T-Embed), as an 8-bit coverage
 * mask. The display then mixes background and ink by that mask instead of
 * upscaling the 128x64 mono buffer. Text uses anti-aliased outline fonts,
 * boxes and frames are snapped to whole panel pixels, lines and circles are
 * anti-aliased, and bitmaps are smoothed while they are scaled up.
 *
 * Layout stays exactly that of the 128x64 screen: every coordinate is the
 * mono coordinate times the scale factor. A frame that uses an operation the
 * HD canvas cannot follow (raw buffer access, rotated canvas) falls back to
 * the classic upscaled picture.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HDC_W 320
#define HDC_H 170

/** u8g2 draw colours: 0 clears, 1 sets, 2 inverts. */
typedef enum {
    HdcClear = 0,
    HdcSet = 1,
    HdcXor = 2,
} HdcMode;

typedef enum {
    HdcFontPrimary,
    HdcFontSecondary,
    HdcFontKeyboard,
    HdcFontBigNumbers,
    HdcFontBatteryPercent,
    HdcFontCount,
} HdcFont;

typedef enum {
    HdcAlignLeft,
    HdcAlignRight,
    HdcAlignCenter,
} HdcAlign;

/** Switch the HD canvas on or off (Settings > Sound & Display > Screen Scaling: HD). */
void hdc_set_enabled(bool enabled);
bool hdc_is_enabled(void);

/** Placement of the 128x64 screen on the panel: panel = offset + mono * scale. */
void hdc_get_geometry(float* ox, float* oy, float* sx, float* sy);
void hdc_set_geometry(float ox, float oy, float sx, float sy);

/** Start a new frame (called when the canvas is cleared). */
void hdc_frame_begin(void);
/** The frame used something the HD canvas cannot follow. */
void hdc_frame_invalidate(void);
/** True when the coverage mask is a faithful HD picture of this frame. */
bool hdc_frame_valid(void);
/** Coverage mask, HDC_W x HDC_H bytes, 0 = background, 255 = ink. NULL if not allocated. */
const uint8_t* hdc_coverage(void);
/** Accent mask, HDC_W x HDC_H bytes: 1 where the ink comes from a box or frame
 *  (selection bars, buttons, scrollbar), 0 for text, lines and pictures.
 *  NULL when the frame is not valid. Used by the app look (hdc_app.h). */
const uint8_t* hdc_accent_mask(void);

/** Pause mirroring of canvas calls (a widget draws its own HD version). */
void hdc_suspend(bool suspend);
/** True while canvas calls are mirrored into the HD canvas. */
bool hdc_mirroring(void);

/** Rounded box with a chosen set of rounded corners (bit 0 top-left, 1 top-right,
 *  2 bottom-right, 3 bottom-left). */
#define HDC_CORNERS_ALL 0x0F
#define HDC_CORNERS_TOP 0x03
#define HDC_CORNERS_BOTTOM 0x0C
void hdc_rbox_corners(HdcMode m, int x, int y, int w, int h, int r, uint8_t corners);
/** Filled triangle in mono coordinates (vertices at mono pixel centres). */
void hdc_triangle(HdcMode m, float x0, float y0, float x1, float y1, float x2, float y2);

void hdc_box(HdcMode m, int x, int y, int w, int h);
/** Box with partial coverage (alpha 0..255), e.g. a faint scrollbar track. */
void hdc_box_alpha(HdcMode m, int x, int y, int w, int h, uint8_t alpha);
/** Panel-pixel line, `width` panel pixels wide, centred on mono column x (vertical). */
void hdc_vline_thin(HdcMode m, int x, int y0, int y1, float width, uint8_t alpha);
void hdc_frame(HdcMode m, int x, int y, int w, int h);
void hdc_rbox(HdcMode m, int x, int y, int w, int h, int r);
void hdc_rframe(HdcMode m, int x, int y, int w, int h, int r);
void hdc_line(HdcMode m, int x1, int y1, int x2, int y2);
void hdc_circle(HdcMode m, int x, int y, int r);
void hdc_disc(HdcMode m, int x, int y, int r);
void hdc_dot(HdcMode m, int x, int y);

/** Scale up a region of a 128x64 u8g2 tile buffer (vertical, LSB on top),
 *  smoothing its edges. Set bits are drawn with `m`; with `opaque` the clear
 *  bits of the region erase what is below (u8g2 bitmap mode 0). */
void hdc_mono_region(
    HdcMode m,
    const uint8_t* tiles,
    int x,
    int y,
    int w,
    int h,
    bool opaque);

/** Draw a string in the HD version of a Flipper font. `x` is where the mono
 *  string starts, `baseline` its mono baseline, `mono_w` its mono width; the
 *  HD string is fitted into that box according to `align`. */
void hdc_text(HdcMode m, HdcFont f, int x, int baseline, int mono_w, HdcAlign align, const char* utf8);

/** True if the HD font has a glyph for every character of the string. */
bool hdc_text_supported(HdcFont f, const char* utf8);

/* ---- Vector drawing in mono coordinates (floats, pixel edges) ------------
 * Shapes are anti-aliased in panel pixels. Coordinates and radii are mono
 * units (1 mono pixel = 2.4375 panel pixels); `stroke` and `width` are panel
 * pixels; stroke 0 fills. alpha 255 = full ink. */
void hdc_v_rrect(HdcMode m, float x, float y, float w, float h, float r, float stroke, uint8_t alpha);
void hdc_v_capsule(HdcMode m, float x0, float y0, float x1, float y1, float width, uint8_t alpha);
void hdc_v_disc(HdcMode m, float cx, float cy, float r, uint8_t alpha);
/* Arc of radius r around cx,cy from angle a0 to a1 (radians, 0 = right,
 * clockwise because y points down), round ends. */
void hdc_v_arc(HdcMode m, float cx, float cy, float r, float a0, float a1, float width, uint8_t alpha);
/* Filled polygon (convex or not, even-odd), up to 16 points. */
void hdc_v_poly(HdcMode m, const float* xy, int n, uint8_t alpha);

/** Vector stand-ins for small mono icons (status bar). draw() gets the
 *  drawing mode and the icon's top-left mono position. hdc_vicon() returns true if it drew one. */
typedef void (*HdcViconDraw)(HdcMode m, float x, float y);
void hdc_vicon_register(const void* icon, HdcViconDraw draw);
bool hdc_vicon(const void* icon, HdcMode m, int x, int y);

/** Colour replacement for a mono icon (Embo instead of the dolphin, the
 *  T-Embed instead of the Flipper). The hook returns true when it has queued
 *  a colour sprite for the icon at mono position x,y; the icon is then left
 *  out of the HD coverage. Installed by the sprite module, NULL otherwise. */
typedef bool (*HdcSpriteHook)(const void* icon, int x, int y);
void hdc_set_sprite_hook(HdcSpriteHook hook);
bool hdc_sprite(const void* icon, int x, int y);

/* Colour pictures placed in this frame (panel pixels); the display lays them
 * over the mixed frame. rgb is byte-swapped RGB565, alpha 8-bit. */
typedef struct {
    const uint16_t* rgb;
    const uint8_t* alpha;
    int16_t x, y;
    uint16_t w, h;
} HdcSprite;
#define HDC_SPRITES_MAX 8
/* Place a picture whose top-left corner sits at mono (x, y). */
bool hdc_place_sprite(const uint16_t* rgb, const uint8_t* alpha, int w, int h, int x, int y);
/* Same, top-left corner in panel pixels. */
bool hdc_place_sprite_px(const uint16_t* rgb, const uint8_t* alpha, int w, int h, int px, int py);
const HdcSprite* hdc_placed_sprites(size_t* n);
/* Install the firmware's Embo picture set (hdc_sprites.c). */
void hdc_sprites_init(void);
/* Show /ext/embo/ui/<name>.hds instead of this mono icon on the HD canvas. */
void hdc_sprites_register(const void* icon, const char* name);
/* Colour picture of a registered icon for native screens (loads it from SD on
 * first use; call from the GUI thread). False if there is none. */
bool hdc_sprites_get(
    const void* icon,
    const uint16_t** rgb,
    const uint8_t** alpha,
    uint16_t* w,
    uint16_t* h);

#ifdef __cplusplus
}
#endif
