/**
 * @file nui_app.c
 * Native HD app-screen building blocks (see nui_app.h).
 */
#include "nui_app.h"
#include "nui_glyph.h"
#include <stdio.h>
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
    if(selected) nui_select(s, t, x, y, w, h, 10);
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
    nui_blend_round_rect(s, 0, y, s->w, NUI_FOOTER_H, 0, t->glass, (uint8_t)(t->glass_a + 8));
    nui_fill_round_rect_hgrad(s, 0, y, s->w, 1, 0, nui_mix(t->bg, t->accent, 120), nui_mix(t->bg2, t->glass, 30));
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
    nui_fill_round_rect(s, x, ty, 4, th, 2, t->accent2);
}

void nui_meter(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, uint8_t level, uint16_t c) {
    nui_fill_round_rect(s, x, y, w, h, h / 2, nui_mix(t->bg, t->panel, 200));
    const int fw = (int)((long)w * level / 255);
    if(fw >= h) nui_fill_round_rect_hgrad(s, x, y, fw, h, h / 2, c, nui_mix(c, nui_rgb(255, 255, 255), 80));
    else if(fw > 0) nui_fill_rect(s, x + 1, y + 1, fw, h - 2, c);
}

/* ---- small vector file icons (22x22) ---- */

#include <string.h>
void nui_icon_folder(NuiSurface* s, int x, int y, uint16_t c, uint16_t c2) {
    nui_fill_round_rect(s, x + 1, y + 3, 9, 5, 2, c);
    nui_fill_round_rect(s, x, y + 5, 22, 15, 3, c);
    nui_fill_rect(s, x + 2, y + 9, 18, 1, c2);
}

void nui_icon_doc(NuiSurface* s, const NuiTheme* t, int x, int y, const char* ext, uint16_t c) {
    nui_fill_round_rect(s, x - 2, y - 1, 27, 24, 4, c);
    nui_fill_rect(s, x + 19, y - 1, 6, 6, nui_mix(c, t->bg, 120)); /* folded corner */
    if(ext && *ext) {
        const NuiFont* f = &nui_font_small;
        const int w = nui_text_width(f, ext);
        if(w <= 25) nui_text(s, f, x + 11 - w / 2, y + 6, ext, t->bg, 0);
    }
}

void nui_icon_back(NuiSurface* s, int x, int y, uint16_t c) {
    /* arrow pointing up-left: "parent folder" */
    for(int i = 0; i < 6; i++) nui_fill_rect(s, x + 6 - i, y + 5 + i, 2 * i + 1, 1, c);
    nui_fill_rect(s, x + 5, y + 11, 3, 6, c);
    nui_fill_rect(s, x + 5, y + 15, 12, 3, c);
}

void nui_bitmap_2x(NuiSurface* s, int x, int y, const uint8_t* data, int w, int h, uint16_t c) {
    const int stride = (w + 7) / 8;
    for(int yy = 0; yy < h; yy++) {
        for(int xx = 0; xx < w; xx++) {
            if(data[yy * stride + xx / 8] & (1 << (xx % 8))) nui_fill_rect(s, x + xx * 2, y + yy * 2, 2, 2, c);
        }
    }
}


void nui_progress_draw(NuiSurface* s, const NuiTheme* t, const NuiProgress* p) {
    nui_draw_background(s, t);
    const bool pills = (p->left && *p->left) || (p->right && *p->right);
    const int bottom = pills ? s->h - NUI_FOOTER_H - 4 : s->h - 4;
    const int r = 44, cx = 14 + r + 4, cy = 6 + (bottom - 6) / 2;
    const uint16_t acc = p->error ? nui_rgb(0xE8, 0x60, 0x4C) : t->accent;
    /* track, then the filled part from 12 o'clock clockwise */
    nui_ring(s, cx, cy, r, 9, nui_mix(t->bg, t->text, 30));
    if(p->percent <= 100) {
        if(p->percent > 0) {
            const float span = p->percent * 3.6f;
            nui_arc(s, cx, cy, r, 90 - span, 90, 9, acc);
        }
        char num[8];
        snprintf(num, sizeof(num), "%u", (unsigned)p->percent);
        const int nw = nui_text_width(&nui_font_big, num), pw = nui_text_width(&nui_font_small, "%");
        const int x = cx - (nw + pw + 2) / 2;
        nui_text(s, &nui_font_big, x, cy - nui_font_big.ascent / 2 - 6, num, t->text, 0);
        nui_text(s, &nui_font_small, x + nw + 2, cy - 2, "%", t->text_dim, 0);
    } else {
        const float a = p->phase * 360.0f / 256.0f;
        nui_arc(s, cx, cy, r, 90 - a - 80, 90 - a, 9, acc);
        nui_disc(s, cx, cy, 6, nui_mix(t->bg, acc, 160));
    }

    const int x0 = cx + r + 20, w = s->w - x0 - 12;
    int y = cy - 34;
    if(p->title) {
        nui_text_wrap(s, &nui_font_title, x0, y, w, p->title, t->text, 1, false, true);
        y += nui_font_title.line_height + 2;
    }
    if(p->status && *p->status) {
        nui_text_wrap(s, &nui_font_body, x0, y, w, p->status, p->error ? acc : t->text_dim, 2, false, true);
        y += nui_font_body.line_height * (nui_text_wrap(s, &nui_font_body, 0, 0, w, p->status, 0, 2, false, false)) + 4;
    }
    if(p->detail && *p->detail) {
        nui_text_wrap(s, &nui_font_small, x0, y, w, p->detail, t->text_dim, 2, false, true);
    }
    if(pills) {
        nui_footer(s, t, p->left, p->note, p->right);
    } else if(p->note && *p->note) {
        const int nw = nui_text_width(&nui_font_small, p->note);
        nui_text(s, &nui_font_small, (s->w - nw) / 2, s->h - nui_font_small.line_height - 2, p->note,
                 nui_mix(t->bg, t->text, 150), 0);
    }
}
