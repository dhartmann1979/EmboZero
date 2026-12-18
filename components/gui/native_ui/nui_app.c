/**
 * @file nui_app.c
 * Native HD app-screen building blocks (see nui_app.h).
 */
#include "nui_app.h"
#include "nui_list.h"
#include <math.h>

static inline void blend(NuiSurface* s, int x, int y, uint16_t c, int a) {
    if(x < 0 || y < 0 || x >= s->w || y >= s->h || a <= 0) return;
    uint16_t* p = &s->px[y * s->stride + x];
    *p = a >= 255 ? c : nui_mix(*p, c, (uint8_t)a);
}

void nui_ring(NuiSurface* s, int cx, int cy, float r, float th, uint16_t c) {
    const int R = (int)(r + th / 2 + 2);
    for(int dy = -R; dy <= R; dy++) {
        for(int dx = -R; dx <= R; dx++) {
            const float d = fabsf(sqrtf((float)(dx * dx + dy * dy)) - r) - th / 2;
            if(d >= 1.0f) continue;
            blend(s, cx + dx, cy + dy, c, d <= 0 ? 255 : (int)((1.0f - d) * 255));
        }
    }
}

void nui_disc(NuiSurface* s, int cx, int cy, float r, uint16_t c) {
    const int R = (int)(r + 2);
    for(int dy = -R; dy <= R; dy++) {
        for(int dx = -R; dx <= R; dx++) {
            const float d = sqrtf((float)(dx * dx + dy * dy)) - r;
            if(d >= 1.0f) continue;
            blend(s, cx + dx, cy + dy, c, d <= 0 ? 255 : (int)((1.0f - d) * 255));
        }
    }
}

int nui_chip(NuiSurface* s, const NuiFont* f, int x, int y, const char* label, uint16_t bg, uint16_t fg) {
    const int w = nui_text_width(f, label) + 14;
    const int h = f->line_height + 2;
    nui_fill_round_rect(s, x, y, w, h, h / 2, bg);
    nui_text(s, f, x + 7, y + 1, label, fg, 0);
    return w;
}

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
    bool selected) {
    if(selected) {
        nui_fill_round_rect(s, x, y, w, h, 9, t->accent);
        nui_fill_round_rect(s, x + 2, y + 2, w - 4, h - 4, 7, nui_mix(t->bg, t->accent, 60));
    }
    int tx = x + 10;
    if(badge) {
        const int bs = h - 10;
        const int by = y + 5;
        nui_fill_round_rect(s, x + 6, by, bs, bs, 6, nui_mix(t->bg, badge_color, selected ? 90 : 60));
        const NuiFont* bf = &nui_font_small;
        const int bw = nui_text_width(bf, badge);
        nui_text(s, bf, x + 6 + (bs - bw) / 2, by + (bs - bf->line_height) / 2, badge, badge_color == t->accent && selected ? t->text : nui_mix(badge_color, t->text, 120), 0);
        tx = x + 6 + bs + 9;
    }
    const int tw = x + w - 8 - tx;
    const NuiFont* tf = &nui_font_body;
    const NuiFont* sf = &nui_font_small;
    if(sub && *sub) {
        const int total = tf->line_height + sf->line_height - 3;
        const int ty = y + (h - total) / 2;
        nui_text(s, tf, tx, ty, title, t->text, tw);
        nui_text(s, sf, tx, ty + tf->line_height - 3, sub, selected ? t->text : t->text_dim, tw);
    } else {
        nui_text(s, tf, tx, y + (h - tf->line_height) / 2, title, t->text, tw);
    }
}

int nui_footer(
    NuiSurface* s,
    const NuiTheme* t,
    const char* left,
    const char* center,
    const char* right) {
    const int y = s->h - NUI_FOOTER_H;
    nui_fill_rect(s, 0, y, s->w, NUI_FOOTER_H, nui_mix(t->bg, t->panel, 160));
    nui_fill_rect(s, 0, y, s->w, 1, nui_mix(t->bg, t->text_dim, 50));
    int lx = 4, rx = s->w - 4;
    if(left && *left) lx += nui_pill(s, t, 4, y + 3, left, -1, false) + 6;
    if(right && *right) rx -= nui_pill(s, t, s->w - 4, y + 3, right, 1, false) + 6;
    if(center && *center) {
        const NuiFont* f = &nui_font_small;
        int cw = nui_text_width(f, center);
        int cx = (s->w - cw) / 2;
        if(cx < lx) cx = lx;
        if(cx + cw > rx) cw = rx - cx;
        if(cw > 0) nui_text(s, f, cx, y + 4, center, t->text_dim, cw);
    }
    return y;
}

void nui_scrollbar(
    NuiSurface* s,
    const NuiTheme* t,
    int x,
    int y,
    int h,
    size_t first,
    size_t visible,
    size_t count) {
    if(count <= visible || h <= 8) return;
    nui_fill_round_rect(s, x, y, 4, h, 2, nui_mix(t->bg, t->panel, 200));
    int th = (int)((long)h * (long)visible / (long)count);
    if(th < 10) th = 10;
    const int ty = y + (int)((long)(h - th) * (long)first / (long)(count - visible));
    nui_fill_round_rect(s, x, ty, 4, th, 2, t->accent);
}

void nui_meter(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, uint8_t level, uint16_t c) {
    nui_fill_round_rect(s, x, y, w, h, h / 2, nui_mix(t->bg, t->panel, 200));
    const int fw = (int)((long)w * level / 255);
    if(fw >= h) nui_fill_round_rect(s, x, y, fw, h, h / 2, c);
    else if(fw > 0) nui_fill_rect(s, x + 1, y + 1, fw, h - 2, c);
}
