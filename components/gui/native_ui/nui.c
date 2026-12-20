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
    /* Profiles are "ink on field". Native screens keep that pairing in the
     * N8schicht look (N8 Theme 2): the field becomes a night-sky gradient
     * (tinted by the ink at the top, violet at the bottom), the ink is the
     * accent, panels are glass and text is derived so it reads on both dark
     * and light profiles. */
    const uint16_t f = sw(field);
    const int lum = ((f >> 11) * 2 * 299 + ((f >> 5) & 0x3F) * 587 + (f & 0x1F) * 2 * 114) / 1000; /* 0..63 */
    const bool light = lum > 34;
    const uint16_t white = nui_rgb(255, 255, 255), black = nui_rgb(0, 0, 0);
    const uint16_t violet = nui_rgb(0x6D, 0x3B, 0xD7);
    t->light = light;
    t->bg = light ? field : nui_mix(field, ink, 22);
    t->bg2 = light ? nui_mix(field, violet, 26) : nui_mix(field, violet, 46);
    t->panel = nui_mix(field, light ? black : white, light ? 16 : 18);
    const uint16_t i = sw(ink);
    const int ilum = ((i >> 11) * 2 * 299 + ((i >> 5) & 0x3F) * 587 + (i & 0x1F) * 2 * 114) / 1000;
    /* A light ink on a light field (custom colours) would vanish: darken it
     * so accent and text keep their contrast; dark inks are kept as they are
     * (Daylight, Retro LCD). Same for a dark ink on a dark field. */
    const bool ink_light = ilum > 34;
    if(light && ink_light) ink = nui_mix(ink, black, 150);
    if(!light && !ink_light && ilum < 14) ink = nui_mix(ink, white, 150);
    t->accent = ink;
    t->on_accent = ilum > 34 && !light ? nui_mix(black, field, 60) : white;
    t->accent2 = light ? nui_mix(ink, violet, 120) : nui_mix(ink, white, 100);
    t->text = light ? nui_mix(ink, black, ink_light ? 170 : 40) : nui_mix(white, ink, 22);
    t->text_dim = nui_mix(t->text, field, 105);
    t->glass = white;
    t->glass_a = light ? 150 : 16;
    t->border_a = light ? 40 : 34;
}

/* Coverage of local pixel (px,py) of a w x h rounded rectangle with radius r. */
static uint8_t rr_cov(int px, int py, int w, int h, int r) {
    if(px < 0 || py < 0 || px >= w || py >= h) return 0;
    const int cx = px < r ? r - 1 - px : (px >= w - r ? px - (w - r) : -1);
    const int cy = py < r ? r - 1 - py : (py >= h - r ? py - (h - r) : -1);
    if(cx < 0 || cy < 0) return 255;
    return corner_cov(cx, cy, r);
}

static int clamp_r(int r, int w, int h) {
    if(r * 2 > h) r = h / 2;
    if(r * 2 > w) r = w / 2;
    return r < 0 ? 0 : r;
}

void nui_fill_round_rect_hgrad(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c0, uint16_t c1) {
    if(w <= 0 || h <= 0) return;
    r = clamp_r(r, w, h);
    for(int px = 0; px < w; px++) {
        const uint16_t c = nui_mix(c0, c1, (uint8_t)(w > 1 ? px * 255 / (w - 1) : 0));
        for(int py = 0; py < h; py++) put(s, x + px, y + py, c, rr_cov(px, py, w, h, r));
    }
}

void nui_blend_round_rect(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c, uint8_t a) {
    if(w <= 0 || h <= 0 || !a) return;
    r = clamp_r(r, w, h);
    for(int py = 0; py < h; py++) {
        for(int px = 0; px < w; px++) {
            const uint8_t cv = rr_cov(px, py, w, h, r);
            if(cv) put(s, x + px, y + py, c, (uint8_t)((cv * a + 127) / 255));
        }
    }
}

void nui_round_rect_outline(NuiSurface* s, int x, int y, int w, int h, int r, uint16_t c, uint8_t a) {
    if(w <= 2 || h <= 2 || !a) return;
    r = clamp_r(r, w, h);
    const int ri = r > 1 ? r - 1 : 0;
    for(int py = 0; py < h; py++) {
        for(int px = 0; px < w; px++) {
            /* only the rim: skip the inner area quickly */
            if(px > r && px < w - 1 - r && py > 0 && py < h - 1) continue;
            if(py > r && py < h - 1 - r && px > 0 && px < w - 1) continue;
            const int o = rr_cov(px, py, w, h, r);
            const int in = rr_cov(px - 1, py - 1, w - 2, h - 2, ri);
            const int cv = o - in;
            if(cv > 0) put(s, x + px, y + py, c, (uint8_t)((cv * a + 127) / 255));
        }
    }
}

void nui_glass(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, int r) {
    nui_blend_round_rect(s, x, y, w, h, r, t->glass, t->glass_a);
    nui_round_rect_outline(s, x, y, w, h, r, t->glass, t->border_a);
    /* top highlight like the glass cards of the N8 portals */
    if(!t->light && w > 2 * r + 4) {
        for(int px = x + r; px < x + w - r; px++) put(s, px, y + 1, t->glass, 22);
    }
}

void nui_select(NuiSurface* s, const NuiTheme* t, int x, int y, int w, int h, int r) {
    nui_blend_round_rect(s, x, y, w, h, r, t->accent, t->light ? 60 : 58);
    nui_round_rect_outline(s, x, y, w, h, r, t->accent, 230);
    /* accent gradient bar on the left edge */
    nui_fill_round_rect_hgrad(s, x + 4, y + h / 2 - 7, 4, 14, 2, t->accent2, t->accent);
}

void nui_moon(NuiSurface* s, int cx, int cy, int r, uint16_t c0, uint16_t c1) {
    /* disc of radius r minus a disc shifted up-right (like the N8 logo) */
    const int ox = r * 55 / 100, oy = -r * 45 / 100, rr = r * 90 / 100;
    for(int y = -r - 1; y <= r + 1; y++) {
        const uint16_t c = nui_mix(c0, c1, (uint8_t)((y + r + 1) * 255 / (2 * r + 2)));
        for(int x = -r - 1; x <= r + 1; x++) {
            int hits = 0;
            for(int sy = 0; sy < 4; sy++) {
                const int qy = 8 * y + 2 * sy - 3;
                for(int sx = 0; sx < 4; sx++) {
                    const int qx = 8 * x + 2 * sx - 3;
                    const bool in = qx * qx + qy * qy <= 64 * r * r;
                    const int dx = qx - 8 * ox, dy = qy - 8 * oy;
                    const bool cut = dx * dx + dy * dy <= 64 * rr * rr;
                    if(in && !cut) hits++;
                }
            }
            if(hits) put(s, cx + x, cy + y, c, (uint8_t)(hits * 255 / 16));
        }
    }
}

void nui_sparkle(NuiSurface* s, int cx, int cy, int r, uint16_t c, uint8_t a) {
    put(s, cx, cy, c, a);
    for(int i = 1; i <= r; i++) {
        const uint8_t ai = (uint8_t)(a * (r + 1 - i) / (r + 1));
        put(s, cx + i, cy, c, ai);
        put(s, cx - i, cy, c, ai);
        put(s, cx, cy + i, c, ai);
        put(s, cx, cy - i, c, ai);
    }
}

void nui_theme_set_app_accent(NuiTheme* t, uint16_t accent) {
    /* The N8 night sky (from the profile) stays; only the accent changes. */
    const uint16_t white = nui_rgb(255, 255, 255), black = nui_rgb(0, 0, 0);
    t->accent = accent;
    t->accent2 = t->light ? nui_mix(accent, black, 60) : nui_mix(accent, white, 100);
    const uint16_t a = sw(accent);
    const int alum = ((a >> 11) * 2 * 299 + ((a >> 5) & 0x3F) * 587 + (a & 0x1F) * 2 * 114) / 1000;
    t->on_accent = alum > 34 ? nui_rgb(0x0C, 0x12, 0x30) : white;
}
