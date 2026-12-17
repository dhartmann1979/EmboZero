#pragma once
#include "rf_spectrum.h"

/* Native 320x170 colour picture of the spectrum view (app look, waterfall in
 * colour). Returns false on mono screens / classic look: draw 128x64 then. */
bool spectrum_draw_hd(const SpecModel* m, const char* source_name, const char* mode_name);

/* "433.920" (kHz resolution) or "2442 MHz" for column x of the window. */
void spectrum_format_freq(char* out, size_t len, const SpecWindow* win, uint8_t x);

/* Shared HD helpers (also used by the protocol scanner). */
#include <gui/hd_canvas/hdc_app.h>

/* Small float helpers: the firmware API exports no libm. */
static inline float hd_floorf(float v) {
    const int i = (int)v;
    return (float)((v < (float)i) ? i - 1 : i);
}
static inline float hd_ceilf(float v) {
    const int i = (int)v;
    return (float)((v > (float)i) ? i + 1 : i);
}
static inline float hd_fminf(float a, float b) {
    return a < b ? a : b;
}
static inline int hd_lroundf(float v) {
    return v < 0 ? -(int)(-v + 0.5f) : (int)(v + 0.5f);
}
static inline float hd_sqrtf(float v) {
    if(v <= 0) return 0;
    float r = v > 1 ? v / 2 : 1;
    for(int i = 0; i < 8; i++) r = 0.5f * (r + v / r);
    return r;
}
void hd_put(HdcAppSurface* s, int x, int y, uint16_t c, uint8_t a);
/* Anti-aliased polyline segment, ~1.2 px wide. */
void hd_line(HdcAppSurface* s, float x0, float y0, float x1, float y1, uint16_t c);
/* Colour of the waterfall heat scale, v = 0..255. */
uint16_t hd_heat(uint8_t v);
