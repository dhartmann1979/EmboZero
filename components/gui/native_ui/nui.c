/**
 * @file nui.c
 * Native UI renderer, see nui.h.
 */
#include "nui.h"
#include <string.h>

static inline uint16_t sw(uint16_t c) {
    return (uint16_t)((c << 8) | (c >> 8));
}

uint16_t nui_mix(uint16_t bg, uint16_t fg, uint8_t a) {
    if(a == 0) return bg;
    if(a == 255) return fg;
    const uint16_t b = sw(bg), f = sw(fg);
    const int br = b >> 11, bgc = (b >> 5) & 0x3F, bb = b & 0x1F;
    const int fr = f >> 11, fgc = (f >> 5) & 0x3F, fb = f & 0x1F;
    const int r = br + (((fr - br) * a + 127) / 255);
    const int g = bgc + (((fgc - bgc) * a + 127) / 255);
    const int bl = bb + (((fb - bb) * a + 127) / 255);
    return sw((uint16_t)((r << 11) | (g << 5) | bl));
}

static inline void put(NuiSurface* s, int x, int y, uint16_t c, uint8_t a) {
    if(x < 0 || y < 0 || x >= s->w || y >= s->h || a == 0) return;
    uint16_t* p = &s->px[y * s->stride + x];
    *p = nui_mix(*p, c, a);
}

void nui_fill_rect(NuiSurface* s, int x, int y, int w, int h, uint16_t c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > s->w ? s->w : x + w, y1 = y + h > s->h ? s->h : y + h;
    for(int yy = y0; yy < y1; yy++) {
        uint16_t* p = &s->px[yy * s->stride];
        for(int xx = x0; xx < x1; xx++) p[xx] = c;
    }
}

void nui_fill_rect_vgrad(NuiSurface* s, int x, int y, int w, int h, uint16_t c0, uint16_t c1) {
    for(int i = 0; i < h; i++) {
        const uint8_t a = (uint8_t)(h > 1 ? (i * 255) / (h - 1) : 0);
        nui_fill_rect(s, x, y + i, w, 1, nui_mix(c0, c1, a));
    }
}

/* Coverage of pixel [px,px+1]x[py,py+1] (offsets from the corner circle's
 * centre, pointing outward) by a circle of radius r, 4x4 supersampled. */
static uint8_t corner_cov(int px, int py, int r) {
    int hits = 0;
    const int lim = 64 * r * r;
    for(int sy = 0; sy < 4; sy++) {
        const int qy = 8 * py + 2 * sy + 1;
        for(int sx = 0; sx < 4; sx++) {
            const int qx = 8 * px + 2 * sx + 1;
            if(qx * qx + qy * qy <= lim) hits++;
        }
    }
    return (uint8_t)(hits * 255 / 16);
}

void nui_fill_round_rect(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c) {
    if(r * 2 > h) r = h / 2;
    if(r * 2 > w) r = w / 2;
    if(r <= 0) {
        nui_fill_rect(s, x, y, w, h, c);
        return;
    }
    nui_fill_rect(s, x + r, y, w - 2 * r, h, c);
    nui_fill_rect(s, x, y + r, r, h - 2 * r, c);
    nui_fill_rect(s, x + w - r, y + r, r, h - 2 * r, c);
    for(int py = 0; py < r; py++) {
        for(int px = 0; px < r; px++) {
            const uint8_t a = corner_cov(px, py, r);
            /* (px,py) measured outward from the inner corner point */
            put(s, x + r - 1 - px, y + r - 1 - py, c, a);
            put(s, x + w - r + px, y + r - 1 - py, c, a);
            put(s, x + r - 1 - px, y + h - r + py, c, a);
            put(s, x + w - r + px, y + h - r + py, c, a);
        }
    }
}

static uint32_t utf8_next(const char** p) {
    const uint8_t* s = (const uint8_t*)*p;
    uint32_t c = s[0];
    int n = 1;
    if(c >= 0xF0 && s[1] && s[2] && s[3]) {
        c = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        n = 4;
    } else if(c >= 0xE0 && s[1] && s[2]) {
        c = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        n = 3;
    } else if(c >= 0xC0 && s[1]) {
        c = ((c & 0x1F) << 6) | (s[1] & 0x3F);
        n = 2;
    }
    *p += n;
    return c;
}

static const NuiGlyph* glyph(const NuiFont* f, uint32_t cp) {
    size_t lo = 0, hi = f->glyph_count;
    while(lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if(f->glyphs[mid].codepoint < cp)
            lo = mid + 1;
        else
            hi = mid;
    }
    if(lo < f->glyph_count && f->glyphs[lo].codepoint == cp) return &f->glyphs[lo];
    return cp == '?' ? NULL : glyph(f, '?');
}

int nui_text_width(const NuiFont* f, const char* utf8) {
    int w = 0;
    while(utf8 && *utf8) {
        const NuiGlyph* g = glyph(f, utf8_next(&utf8));
        if(g) w += g->advance;
    }
    return w;
}

static void draw_glyph(NuiSurface* s, const NuiFont* f, const NuiGlyph* g, int x, int y, uint16_t c) {
    const uint8_t* bits = f->bits + g->offset;
    for(int gy = 0; gy < g->h; gy++) {
        for(int gx = 0; gx < g->w; gx++) {
            const int i = gy * g->w + gx;
            const uint8_t v = (i & 1) ? (bits[i >> 1] >> 4) : (bits[i >> 1] & 0x0F);
            if(v) put(s, x + g->x_off + gx, y + g->y_off + gy, c, (uint8_t)(v * 17));
        }
    }
}

int nui_text(NuiSurface* s, const NuiFont* f, int x, int y, const char* utf8, uint16_t c, int max_w) {
    const NuiGlyph* dot = glyph(f, 0x2026); /* … */
    const int dot_w = dot ? dot->advance : 0;
    const bool clip = max_w > 0 && nui_text_width(f, utf8) > max_w;
    int pen = x;
    while(utf8 && *utf8) {
        const NuiGlyph* g = glyph(f, utf8_next(&utf8));
        if(!g) continue;
        if(clip && pen - x + g->advance > max_w - dot_w) {
            if(dot) draw_glyph(s, f, dot, pen, y, c);
            pen += dot_w;
            break;
        }
        draw_glyph(s, f, g, pen, y, c);
        pen += g->advance;
    }
    return pen - x;
}

const NuiIconEntry* nui_icon_find(const Icon* icon, uint8_t size) {
    for(size_t i = 0; i < nui_icon_table_count; i++) {
        if(nui_icon_table[i].icon == icon && nui_icon_table[i].size == size) return &nui_icon_table[i];
    }
    return NULL;
}

void nui_icon_draw(NuiSurface* s, const NuiIconEntry* e, int x, int y, bool tint, uint16_t c) {
    if(!e) return;
    for(int iy = 0; iy < e->size; iy++) {
        /* Profile-coloured body: lighter accent at the top to accent at the
         * bottom, like the logo's display gradient. */
        const uint16_t body = tint ? c : nui_mix(nui_mix(c, nui_rgb(255, 255, 255), 90), c, (uint8_t)(iy * 255 / (e->size - 1)));
        const uint16_t mark = tint ? c : nui_rgb(224, 68, 27);
        for(int ix = 0; ix < e->size; ix++) {
            const int i = iy * e->size + ix;
            if(e->body[i]) put(s, x + ix, y + iy, body, e->body[i]);
            if(e->mark[i]) put(s, x + ix, y + iy, mark, e->mark[i]);
        }
    }
}

void nui_theme_from_colors(NuiTheme* t, uint16_t field, uint16_t ink) {
    /* Profiles are "ink on field". Native screens keep that pairing: the field
     * stays the background, the ink becomes the accent, and text is derived so
     * it reads on both dark and light profiles. */
    const uint16_t f = sw(field);
    const int lum = ((f >> 11) * 2 * 299 + ((f >> 5) & 0x3F) * 587 + (f & 0x1F) * 2 * 114) / 1000; /* 0..63 */
    const bool light = lum > 34;
    const uint16_t white = nui_rgb(255, 255, 255), black = nui_rgb(0, 0, 0);
    t->bg = field;
    t->bg2 = nui_mix(field, light ? black : ink, light ? 18 : 22);
    t->panel = nui_mix(field, light ? black : white, light ? 16 : 14);
    t->accent = ink;
    const uint16_t i = sw(ink);
    const int ilum = ((i >> 11) * 2 * 299 + ((i >> 5) & 0x3F) * 587 + (i & 0x1F) * 2 * 114) / 1000;
    t->on_accent = ilum > 34 ? nui_mix(black, field, 40) : white;
    t->text = light ? nui_mix(ink, black, 40) : nui_mix(white, ink, 30);
    t->text_dim = nui_mix(t->text, field, 110);
}
