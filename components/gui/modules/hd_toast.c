#include "hd_toast.h"
#include <nui.h>
#include <nui_app.h>
#include <nui_dialog.h>
#include <hdc.h>
#include <hdc_app.h>
#include <furi_hal_display.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>
#include <furi.h>
#include "../gui.h"
void gui_update(Gui* gui); /* gui_i.h, kept out so host previews build */

#define TOAST_MAX_W 300
#define TOAST_MAX_H 128
#define TOAST_R 14

typedef struct {
    uint16_t* rgb;
    uint8_t* alpha;
    int w, h;
    uint32_t key;
} ToastBuf;

/* two pictures: a new card goes into the other one, so the display sees the
 * change (it compares sprite pointers to find out what to send) */
static ToastBuf slots[2][2]; /* [0] view cards, [1] posted card */
static int slot_cur[2] = {-1, -1};

static uint32_t fnv(uint32_t h, const void* data, size_t n) {
    const uint8_t* p = data;
    for(size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint32_t toast_key(const HdToast* t, uint16_t field, uint16_t ink) {
    uint32_t h = 2166136261u;
    h = fnv(h, &t->glyph, sizeof(t->glyph));
    h = fnv(h, &t->meter, 1);
    h = fnv(h, &t->accent, sizeof(t->accent));
    h = fnv(h, &t->big, 1);
    h = fnv(h, &field, 2);
    h = fnv(h, &ink, 2);
    if(t->title) h = fnv(h, t->title, strlen(t->title));
    h = fnv(h, "|", 1);
    if(t->text) h = fnv(h, t->text, strlen(t->text));
    return h | 1;
}

static void card_alpha(uint8_t* a, int w, int h, int r, uint8_t max) {
    for(int y = 0; y < h; y++) {
        for(int x = 0; x < w; x++) {
            /* signed distance to the rounded rectangle */
            const float px = x + 0.5f, py = y + 0.5f;
            const float qx = fabsf(px - w / 2.0f) - (w / 2.0f - r);
            const float qy = fabsf(py - h / 2.0f) - (h / 2.0f - r);
            const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
            const float d = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
            float c = 0.5f - d;
            if(c < 0) c = 0;
            if(c > 1) c = 1;
            a[y * w + x] = (uint8_t)(c * max);
        }
    }
}

static void render(ToastBuf* b, const HdToast* t, const NuiTheme* th) {
    NuiSurface s = {.px = b->rgb, .w = (int16_t)b->w, .h = (int16_t)b->h, .stride = (int16_t)b->w};
    const uint16_t acc = t->accent ? nui_rgb(t->accent >> 16, t->accent >> 8, t->accent) : th->accent;
    /* opaque card in the night sky colours with a soft accent tint */
    nui_fill_rect_vgrad(&s, 0, 0, b->w, b->h, nui_mix(th->bg, acc, 28), nui_mix(th->bg2, acc, 12));
    nui_round_rect_outline(&s, 0, 0, b->w, b->h, TOAST_R, acc, 150);
    nui_fill_rect(&s, TOAST_R, 1, b->w - 2 * TOAST_R, 1, nui_mix(th->bg, th->glass, 60));

    const int gs = t->big ? 56 : 30; /* glyph disc */
    int x = 14;
    const bool glyph = t->glyph < NuiVGlyphCount;
    if(glyph) {
        const int cy = b->h / 2;
        nui_fill_round_rect(&s, x, cy - gs / 2, gs, gs, gs / 2, nui_mix(th->bg, acc, 70));
        const int gi = gs * 2 / 3;
        nui_vglyph(&s, t->glyph, x + (gs - gi) / 2, cy - gi / 2, gi, acc);
        x += gs + 12;
    }
    const int tw = b->w - x - 14;
    const NuiFont* tf = t->big ? &nui_font_title : &nui_font_title;
    const int tl = t->title && *t->title ? nui_text_wrap(&s, tf, 0, 0, tw, t->title, 0, 2, false, false) : 0;
    const int bl = t->text && *t->text ? nui_text_wrap(&s, &nui_font_body, 0, 0, tw, t->text, 0, 3, false, false) : 0;
    const bool meter = t->meter <= 100;
    const int block = tl * tf->line_height + (tl && bl ? 2 : 0) + bl * nui_font_body.line_height + (meter ? 14 : 0);
    int y = (b->h - block) / 2;
    if(tl) {
        nui_text_wrap(&s, tf, x, y, tw, t->title, th->text, 2, !glyph, true);
        y += tl * tf->line_height + 2;
    }
    if(bl) {
        nui_text_wrap(&s, &nui_font_body, x, y, tw, t->text, th->text_dim, 3, !glyph, true);
        y += bl * nui_font_body.line_height;
    }
    if(meter) nui_meter(&s, th, x, y + 6, tw, 8, (uint8_t)(t->meter * 255 / 100), acc);
}

static bool toast_draw_slot(int slot, const HdToast* t) {
    ToastBuf* bufs = slots[slot];
    int cur = slot_cur[slot];
    if(!hdc_frame_valid() || !furi_hal_display_hd_available()) return false;
    NuiTheme th;
    const uint16_t field = furi_hal_display_get_fg_color(), ink = furi_hal_display_get_bg_color();
    nui_theme_from_colors(&th, field, ink);
    if(hdc_app_theme_active()) nui_theme_set_app_accent(&th, hdc_app_theme_accent());

    /* card size from the content */
    const bool glyph = t->glyph < NuiVGlyphCount;
    int w = t->big ? 280 : 0, h = t->big ? 112 : 64;
    if(!t->big) {
        int tw = t->title ? nui_text_width(&nui_font_title, t->title) : 0;
        if(t->text) {
            /* widest line of the text */
            const char* p = t->text;
            while(*p) {
                const char* e = strchr(p, '\n');
                char line[64];
                size_t n = e ? (size_t)(e - p) : strlen(p);
                if(n >= sizeof(line)) n = sizeof(line) - 1;
                memcpy(line, p, n);
                line[n] = 0;
                const int lw = nui_text_width(&nui_font_body, line);
                if(lw > tw) tw = lw;
                if(!e) break;
                p = e + 1;
            }
        }
        w = tw + 28 + (glyph ? 42 : 0);
        if(w < 140) w = 140;
        if(w > TOAST_MAX_W) w = TOAST_MAX_W;
        int lines = (t->title ? 1 : 0);
        for(const char* p = t->text; p && *p; p++)
            if(*p == '\n') lines++;
        if(t->text && *t->text) lines++;
        h = 22 + lines * 20 + (t->meter <= 100 ? 14 : 0);
        if(h < 56) h = 56;
        if(h > TOAST_MAX_H) h = TOAST_MAX_H;
    }

    const uint32_t key = toast_key(t, field, ink) ^ (uint32_t)(w * 131 + h);
    if(cur < 0 || bufs[cur].key != key) {
        const int next = cur < 0 ? 0 : 1 - cur;
        ToastBuf* b = &bufs[next];
        if(!b->rgb) {
            b->rgb = heap_caps_malloc(TOAST_MAX_W * TOAST_MAX_H * 2, MALLOC_CAP_SPIRAM);
            b->alpha = heap_caps_malloc(TOAST_MAX_W * TOAST_MAX_H, MALLOC_CAP_SPIRAM);
            if(!b->rgb || !b->alpha) {
                heap_caps_free(b->rgb);
                heap_caps_free(b->alpha);
                b->rgb = NULL;
                b->alpha = NULL;
                return false;
            }
        }
        b->w = w;
        b->h = h;
        render(b, t, &th);
        card_alpha(b->alpha, w, h, TOAST_R, 255);
        b->key = key;
        cur = next;
        slot_cur[slot] = cur;
    }
    const ToastBuf* b = &bufs[cur];
    const int top = furi_hal_display_topbar_height();
    const int ph = furi_hal_display_get_v_res(), pw = furi_hal_display_get_h_res();
    const int px = (pw - b->w) / 2;
    const int py = top + (ph - top - b->h) / 2;
    return hdc_place_sprite_px(b->rgb, b->alpha, b->w, b->h, px, py);
}

bool hd_toast_draw(const HdToast* t) {
    return toast_draw_slot(0, t);
}

/* ---- posted card (shown over every screen until it expires) ---- */

typedef struct {
    HdToast toast;
    char title[48];
    char text[96];
    uint32_t until; /* tick */
    bool active;
} PostedToast;

static PostedToast posted;
static FuriTimer* posted_timer = NULL;

static void toast_refresh(void) {
    if(!furi_record_exists(RECORD_GUI)) return;
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_update(gui);
    furi_record_close(RECORD_GUI);
}

static void toast_timer_cb(void* ctx) {
    UNUSED(ctx);
    if(posted.active && (int32_t)(furi_get_tick() - posted.until) >= 0) {
        FURI_CRITICAL_ENTER();
        posted.active = false;
        FURI_CRITICAL_EXIT();
        furi_timer_stop(posted_timer);
    }
    toast_refresh();
}

static void toast_copy(const HdToast* t) {
    posted.toast = *t;
    strlcpy(posted.title, t->title ? t->title : "", sizeof(posted.title));
    strlcpy(posted.text, t->text ? t->text : "", sizeof(posted.text));
    posted.toast.title = posted.title;
    posted.toast.text = posted.text;
}

void hd_toast_post(const HdToast* t, uint32_t duration_ms) {
    if(!posted_timer) posted_timer = furi_timer_alloc(toast_timer_cb, FuriTimerTypePeriodic, NULL);
    FURI_CRITICAL_ENTER();
    toast_copy(t);
    posted.until = furi_get_tick() + furi_ms_to_ticks(duration_ms);
    posted.active = true;
    FURI_CRITICAL_EXIT();
    furi_timer_start(posted_timer, furi_ms_to_ticks(250));
    toast_refresh();
}

void hd_toast_update(const HdToast* t) {
    if(!posted.active) return;
    FURI_CRITICAL_ENTER();
    toast_copy(t);
    FURI_CRITICAL_EXIT();
}

void hd_toast_dismiss(void) {
    if(!posted.active) return;
    posted.active = false;
    if(posted_timer) furi_timer_stop(posted_timer);
    toast_refresh();
}

void hd_toast_frame(void) {
    if(!posted.active) return;
    PostedToast copy;
    FURI_CRITICAL_ENTER();
    copy = posted;
    FURI_CRITICAL_EXIT();
    copy.toast.title = copy.title;
    copy.toast.text = copy.text;
    toast_draw_slot(1, &copy.toast);
}
