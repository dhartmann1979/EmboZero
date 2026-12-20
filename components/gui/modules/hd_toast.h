/**
 * @file hd_toast.h
 * Native HD message card laid over whatever the panel shows (also over Embo
 * colour animations): lock/unlock hints, short notices, charging. Drawn into
 * its own picture and placed as an HD sprite, so it never takes over the
 * display backdrop.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <nui_glyph.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HD_TOAST_NO_GLYPH  NuiVGlyphCount
#define HD_TOAST_NO_METER  255

typedef struct {
    NuiVGlyph glyph; /* HD_TOAST_NO_GLYPH: none */
    const char* title;
    const char* text; /* optional second line(s) */
    uint8_t meter; /* 0..100 level bar under the text, HD_TOAST_NO_METER: none */
    uint32_t accent; /* 0xRRGGBB, 0: theme accent */
    bool big; /* larger card with a big glyph (charging screen) */
} HdToast;

/** Draw the card for this frame (call from a view draw callback).
 *  Returns false when the HD canvas is off: draw the classic version then. */
bool hd_toast_draw(const HdToast* toast);

/** Show a card over every screen for duration_ms (any thread). Strings are
 *  copied. A new post replaces the current card. */
void hd_toast_post(const HdToast* toast, uint32_t duration_ms);

/** Update the meter/text of the posted card without restarting its time. */
void hd_toast_update(const HdToast* toast);

/** Remove the posted card. */
void hd_toast_dismiss(void);

/** GUI thread, once per frame: draws the posted card if one is due. */
void hd_toast_frame(void);

#ifdef __cplusplus
}
#endif
