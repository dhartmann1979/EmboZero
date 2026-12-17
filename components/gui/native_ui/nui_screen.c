/**
 * @file nui_screen.c
 * Native frame glue: paints into the display backdrop (furi_hal_display).
 */
#include "nui_screen.h"
#include <furi_hal_display.h>
#include "hdc_app.h"
#include <esp_heap_caps.h>
#include <string.h>

static volatile bool nui_enabled = true;
static NuiSurface nui_surface;
/* Copy of the last native frame (PSRAM). A redraw that changes nothing, or
 * only the selection bar, then sends just the changed rows/columns. */
static uint16_t* nui_prev = NULL;
static bool nui_prev_valid = false;
/* Rows taken by the HD status bar above the surface (furi_hal_display_topbar). */
static uint16_t nui_top = 0;

void nui_screen_set_enabled(bool enabled) {
    nui_enabled = enabled;
}

bool nui_screen_is_enabled(void) {
    return nui_enabled;
}

NuiSurface* nui_screen_begin(NuiTheme* theme) {
    if(!nui_enabled) return NULL;
    const uint16_t w = furi_hal_display_get_h_res(), h = furi_hal_display_get_v_res();
    if(w <= 128) return NULL; /* mono OLED boards: classic UI only */
    uint16_t* px = furi_hal_display_backdrop_get();
    if(!px) return NULL;
    if(furi_hal_display_backdrop_claim(0x4E554900u)) nui_prev_valid = false;
    /* The status bar stays on top: native screens get the area below it. */
    uint16_t top = furi_hal_display_topbar_height();
    if(top >= h / 2) top = 0;
    if(top != nui_top) {
        nui_top = top;
        nui_prev_valid = false;
    }
    nui_surface.px = px + (size_t)top * w;
    nui_surface.w = (int16_t)w;
    nui_surface.h = (int16_t)(h - top);
    nui_surface.stride = (int16_t)w;
    px = nui_surface.px;
    const uint16_t hh = (uint16_t)(h - top);
    /* Another backdrop user (Embo animations) may have painted since our last
     * frame; then the panel no longer shows nui_prev and a full frame is due. */
    if(nui_prev_valid && memcmp(px, nui_prev, (size_t)w * hh * sizeof(uint16_t)) != 0) {
        nui_prev_valid = false;
    }
    /* fg_color is the field, bg_color the ink (see furi_hal_display.c). */
    if(hdc_app_theme_active()) {
        /* App look: the app's accent replaces the profile's ink. */
        nui_theme_from_colors(theme, furi_hal_display_get_fg_color(), hdc_app_theme_accent());
        theme->text = hdc_app_theme_ink(furi_hal_display_get_fg_color());
        theme->text_dim = nui_mix(theme->text, theme->bg, 110);
    } else {
        nui_theme_from_colors(theme, furi_hal_display_get_fg_color(), furi_hal_display_get_bg_color());
    }
    return &nui_surface;
}

void nui_screen_end(void) {
    const int w = nui_surface.w, h = nui_surface.h;
    /* full panel size, so a later frame without the status bar still fits */
    const size_t bytes = (size_t)w * furi_hal_display_get_v_res() * sizeof(uint16_t);
    if(!nui_prev) nui_prev = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
    int x0 = 0, y0 = 0, x1 = w, y1 = h;
    if(nui_prev && nui_prev_valid) {
        x0 = w; y0 = h; x1 = 0; y1 = 0;
        for(int y = 0; y < h; y++) {
            const uint16_t* a = &nui_surface.px[y * nui_surface.stride];
            const uint16_t* b = &nui_prev[y * w];
            if(memcmp(a, b, (size_t)w * sizeof(uint16_t)) == 0) continue;
            int l = 0, r = w - 1;
            while(a[l] == b[l]) l++;
            while(a[r] == b[r]) r--;
            if(l < x0) x0 = l;
            if(r + 1 > x1) x1 = r + 1;
            if(y < y0) y0 = y;
            y1 = y + 1;
        }
    }
    if(x1 > x0 && y1 > y0) {
        furi_hal_display_backdrop_mark_dirty(x0, y0 + nui_top, x1, y1 + nui_top);
        if(nui_prev) {
            for(int y = y0; y < y1; y++) {
                memcpy(&nui_prev[y * w], &nui_surface.px[y * nui_surface.stride], (size_t)w * sizeof(uint16_t));
            }
            nui_prev_valid = true;
        }
    }
    furi_hal_display_backdrop_request();
}

void nui_screen_invalidate(void) {
    nui_prev_valid = false;
}

void nui_screen_background_frame(void) {
    const FuriHalDisplayScaleMode mode = furi_hal_display_get_scale_mode();
    if(mode != FuriHalDisplayScaleSmooth && mode != FuriHalDisplayScaleHd) return;
    NuiTheme theme;
    NuiSurface* surface = nui_screen_begin(&theme);
    if(!surface) return;
    nui_draw_background(surface, &theme);
    nui_screen_end();
}
