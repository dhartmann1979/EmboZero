/**
 * @file nui_glyph.c
 * Vector glyphs for native HD screens, see nui_glyph.h.
 */
#include "nui_glyph.h"
#include <math.h>

static inline void blend(NuiSurface* s, int x, int y, uint16_t c, int a) {
    if(x < 0 || y < 0 || x >= s->w || y >= s->h || a <= 0) return;
    uint16_t* p = &s->px[y * s->stride + x];
    *p = a >= 255 ? c : nui_mix(*p, c, (uint8_t)a);
}

static inline int cov(float edge, uint8_t a) {
    /* edge: half width minus distance (px); 1 px soft edge */
    if(edge <= -0.5f) return 0;
    if(edge >= 0.5f) return a;
    return (int)((edge + 0.5f) * a);
}

void nui_line(NuiSurface* s, float x0, float y0, float x1, float y1, float w, uint16_t c, uint8_t a) {
    const float hw = w / 2;
    const int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    const int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    const float dx = x1 - x0, dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    for(int y = by0 < 0 ? 0 : by0; y <= by1 && y < s->h; y++) {
        for(int x = bx0 < 0 ? 0 : bx0; x <= bx1 && x < s->w; x++) {
            const float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = len2 > 0 ? (px * dx + py * dy) / len2 : 0;
            if(t < 0) t = 0;
            if(t > 1) t = 1;
            const float ex = px - t * dx, ey = py - t * dy;
            blend(s, x, y, c, cov(hw - sqrtf(ex * ex + ey * ey), a));
        }
    }
}

/* Ring arc around (cx, cy), radius r, width w, from angle a0 to a1 in
 * degrees (0 = right, 90 = up), with round caps. */
static void arc(NuiSurface* s, float cx, float cy, float r, float a0, float a1, float w, uint16_t c) {
    const float hw = w / 2;
    const int R = (int)(r + hw + 2);
    const float rad = 3.14159265f / 180.0f;
    const float c0x = cx + r * cosf(a0 * rad), c0y = cy - r * sinf(a0 * rad);
    const float c1x = cx + r * cosf(a1 * rad), c1y = cy - r * sinf(a1 * rad);
    for(int dy = -R; dy <= R; dy++) {
        for(int dx = -R; dx <= R; dx++) {
            const float px = dx + 0.5f, py = dy + 0.5f;
            float ang = atan2f(-py, px) / rad;
            if(ang < 0) ang += 360;
            float d;
            bool in = a0 <= a1 ? (ang >= a0 && ang <= a1) : (ang >= a0 || ang <= a1);
            if(in) {
                d = fabsf(sqrtf(px * px + py * py) - r);
            } else {
                const float e0x = cx + px - c0x, e0y = cy + py - c0y;
                const float e1x = cx + px - c1x, e1y = cy + py - c1y;
                d = fminf(sqrtf(e0x * e0x + e0y * e0y), sqrtf(e1x * e1x + e1y * e1y));
            }
            blend(s, (int)cx + dx, (int)cy + dy, c, cov(hw - d, 255));
        }
    }
}

void nui_arc(NuiSurface* s, float cx, float cy, float r, float a0, float a1, float w, uint16_t c) {
    while(a0 < 0) a0 += 360;
    while(a1 < 0) a1 += 360;
    while(a0 >= 360) a0 -= 360;
    while(a1 >= 360) a1 -= 360;
    arc(s, cx, cy, r, a0, a1, w, c);
}

static void ellipse_ring(NuiSurface* s, float cx, float cy, float rx, float ry, float w, uint16_t c) {
    const float hw = w / 2, m = fminf(rx, ry);
    const int RX = (int)(rx + hw + 2), RY = (int)(ry + hw + 2);
    for(int dy = -RY; dy <= RY; dy++) {
        for(int dx = -RX; dx <= RX; dx++) {
            const float px = dx + 0.5f, py = dy + 0.5f;
            const float n = sqrtf((px / rx) * (px / rx) + (py / ry) * (py / ry));
            blend(s, (int)cx + dx, (int)cy + dy, c, cov(hw - fabsf(n - 1) * m, 255));
        }
    }
}

static void dot(NuiSurface* s, float cx, float cy, float r, uint16_t c) {
    const int R = (int)(r + 2);
    for(int dy = -R; dy <= R; dy++)
        for(int dx = -R; dx <= R; dx++) {
            const float px = dx + 0.5f, py = dy + 0.5f;
            blend(s, (int)cx + dx, (int)cy + dy, c, cov(r - sqrtf(px * px + py * py), 255));
        }
}

void nui_vglyph(NuiSurface* s, NuiVGlyph g, int x, int y, int size, uint16_t c) {
    const float z = (float)size;
    const float w = z > 24 ? 2.4f : 2.0f;
#define P(px, py) (x + (px) * z), (y + (py) * z)
    switch(g) {
    case NuiVGlyphBluetooth:
        nui_line(s, P(0.30f, 0.30f), P(0.70f, 0.68f), w, c, 255);
        nui_line(s, P(0.70f, 0.68f), P(0.50f, 0.88f), w, c, 255);
        nui_line(s, P(0.50f, 0.88f), P(0.50f, 0.12f), w, c, 255);
        nui_line(s, P(0.50f, 0.12f), P(0.70f, 0.32f), w, c, 255);
        nui_line(s, P(0.70f, 0.32f), P(0.30f, 0.70f), w, c, 255);
        break;
    case NuiVGlyphWifi: {
        const float cx = x + 0.5f * z, cy = y + 0.80f * z;
        dot(s, cx, cy, z * 0.07f, c);
        arc(s, cx, cy, z * 0.24f, 45, 135, w, c);
        arc(s, cx, cy, z * 0.44f, 45, 135, w, c);
        arc(s, cx, cy, z * 0.64f, 50, 130, w, c);
        break;
    }
    case NuiVGlyphLink: {
        /* two circular arrows: sync with the PC */
        const float cx = x + 0.5f * z, cy = y + 0.5f * z, r = z * 0.32f;
        arc(s, cx, cy, r, 20, 160, w, c);
        arc(s, cx, cy, r, 200, 340, w, c);
        /* arrow heads at 160 deg (left, pointing down) and 340 deg (right, up) */
        const float lx = cx - r * 0.94f, ly = cy - r * 0.34f;
        nui_line(s, lx, ly, lx - z * 0.11f, ly - z * 0.10f, w, c, 255);
        nui_line(s, lx, ly, lx + z * 0.10f, ly - z * 0.11f, w, c, 255);
        const float rx = cx + r * 0.94f, ry = cy + r * 0.34f;
        nui_line(s, rx, ry, rx + z * 0.11f, ry + z * 0.10f, w, c, 255);
        nui_line(s, rx, ry, rx - z * 0.10f, ry + z * 0.11f, w, c, 255);
        break;
    }
    case NuiVGlyphUsb:
        nui_line(s, P(0.50f, 0.84f), P(0.50f, 0.14f), w, c, 255);
        nui_line(s, P(0.50f, 0.12f), P(0.40f, 0.26f), w, c, 255);
        nui_line(s, P(0.50f, 0.12f), P(0.60f, 0.26f), w, c, 255);
        nui_line(s, P(0.50f, 0.66f), P(0.28f, 0.52f), w, c, 255);
        nui_line(s, P(0.28f, 0.52f), P(0.28f, 0.40f), w, c, 255);
        nui_fill_round_rect(s, (int)(x + 0.22f * z), (int)(y + 0.30f * z), (int)(0.13f * z) + 1, (int)(0.12f * z) + 1, 1, c);
        nui_line(s, P(0.50f, 0.56f), P(0.72f, 0.44f), w, c, 255);
        nui_line(s, P(0.72f, 0.44f), P(0.72f, 0.36f), w, c, 255);
        dot(s, P(0.72f, 0.32f), z * 0.07f, c);
        dot(s, P(0.50f, 0.86f), z * 0.09f, c);
        break;
    case NuiVGlyphGlobe: {
        const float cx = x + 0.5f * z, cy = y + 0.5f * z;
        ellipse_ring(s, cx, cy, z * 0.40f, z * 0.40f, w, c);
        ellipse_ring(s, cx, cy, z * 0.17f, z * 0.40f, w * 0.85f, c);
        nui_line(s, P(0.12f, 0.50f), P(0.88f, 0.50f), w * 0.85f, c, 255);
        nui_line(s, P(0.18f, 0.32f), P(0.82f, 0.32f), w * 0.7f, c, 200);
        nui_line(s, P(0.18f, 0.68f), P(0.82f, 0.68f), w * 0.7f, c, 200);
        break;
    }
    case NuiVGlyphMesh:
        nui_line(s, P(0.50f, 0.20f), P(0.20f, 0.75f), w * 0.8f, c, 200);
        nui_line(s, P(0.50f, 0.20f), P(0.80f, 0.75f), w * 0.8f, c, 200);
        nui_line(s, P(0.20f, 0.75f), P(0.80f, 0.75f), w * 0.8f, c, 200);
        nui_line(s, P(0.50f, 0.20f), P(0.50f, 0.56f), w * 0.8f, c, 200);
        nui_line(s, P(0.20f, 0.75f), P(0.50f, 0.56f), w * 0.8f, c, 200);
        nui_line(s, P(0.80f, 0.75f), P(0.50f, 0.56f), w * 0.8f, c, 200);
        dot(s, P(0.50f, 0.20f), z * 0.10f, c);
        dot(s, P(0.20f, 0.75f), z * 0.10f, c);
        dot(s, P(0.80f, 0.75f), z * 0.10f, c);
        dot(s, P(0.50f, 0.56f), z * 0.08f, c);
        break;
    case NuiVGlyphPalette:
        arc(s, x + 0.5f * z, y + 0.5f * z, z * 0.38f, 300, 250, w, c);
        dot(s, P(0.36f, 0.36f), z * 0.07f, c);
        dot(s, P(0.58f, 0.30f), z * 0.07f, c);
        dot(s, P(0.32f, 0.58f), z * 0.07f, c);
        dot(s, P(0.62f, 0.64f), z * 0.10f, c);
        break;
    case NuiVGlyphLock:
    case NuiVGlyphUnlock: {
        /* shackle (open: lifted and shifted right), then the body */
        const float cx = x + 0.5f * z, sy = y + 0.40f * z, r = z * 0.20f;
        if(g == NuiVGlyphLock) {
            arc(s, cx, sy, r, 0, 180, w, c);
            nui_line(s, cx - r, sy, cx - r, y + 0.50f * z, w, c, 255);
            nui_line(s, cx + r, sy, cx + r, y + 0.50f * z, w, c, 255);
        } else {
            const float ox = z * 0.30f, oy = -z * 0.08f;
            arc(s, cx + ox, sy + oy, r, 0, 180, w, c);
            nui_line(s, cx + ox + r, sy + oy, cx + ox + r, y + 0.50f * z, w, c, 255);
        }
        nui_fill_round_rect(
            s, (int)(x + 0.18f * z), (int)(y + 0.46f * z), (int)(0.64f * z), (int)(0.44f * z), (int)(0.08f * z) + 1, c);
        break;
    }
    case NuiVGlyphBack: {
        /* U-turn arrow pointing left, like the Back key */
        const float cy = y + 0.46f * z, r = z * 0.22f;
        const float cx = x + 0.56f * z;
        arc(s, cx, cy, r, 270, 90, w, c);
        nui_line(s, cx, cy - r, x + 0.24f * z, cy - r, w, c, 255);
        nui_line(s, cx, cy + r, x + 0.30f * z, cy + r, w, c, 255);
        nui_line(s, x + 0.22f * z, cy - r, x + 0.36f * z, cy - r - 0.13f * z, w, c, 255);
        nui_line(s, x + 0.22f * z, cy - r, x + 0.36f * z, cy - r + 0.13f * z, w, c, 255);
        break;
    }
    case NuiVGlyphBolt: {
        const float xy[] = {0.58f, 0.06f, 0.22f, 0.56f, 0.48f, 0.56f, 0.40f, 0.94f, 0.80f, 0.40f, 0.53f, 0.40f};
        for(int i = 0; i < 6; i++) {
            const int j = (i + 1) % 6;
            nui_line(s, P(xy[2 * i], xy[2 * i + 1]), P(xy[2 * j], xy[2 * j + 1]), w * 0.9f, c, 255);
        }
        /* fill: scanline through the polygon */
        for(int py = (int)(y + 0.06f * z); py <= (int)(y + 0.94f * z); py++) {
            float xs[6];
            int n = 0;
            const float fy = py + 0.5f;
            for(int i = 0; i < 6 && n < 6; i++) {
                const int j = (i + 1) % 6;
                const float ax = x + xy[2 * i] * z, ay = y + xy[2 * i + 1] * z;
                const float bx = x + xy[2 * j] * z, by = y + xy[2 * j + 1] * z;
                if((ay <= fy && by > fy) || (by <= fy && ay > fy)) xs[n++] = ax + (fy - ay) * (bx - ax) / (by - ay);
            }
            for(int i = 0; i + 1 < n; i += 2) {
                const float a = fminf(xs[i], xs[i + 1]), b = fmaxf(xs[i], xs[i + 1]);
                nui_fill_rect(s, (int)ceilf(a), py, (int)(b - ceilf(a)) + 1, 1, c);
            }
        }
        break;
    }
    case NuiVGlyphCheck:
        nui_line(s, P(0.20f, 0.52f), P(0.42f, 0.74f), w * 1.2f, c, 255);
        nui_line(s, P(0.42f, 0.74f), P(0.82f, 0.28f), w * 1.2f, c, 255);
        break;
    default:
        break;
    }
#undef P
}

void nui_sprite(NuiSurface* s, int x, int y, const uint16_t* rgb, const uint8_t* alpha, int w, int h) {
    if(!rgb || !alpha) return;
    for(int sy = 0; sy < h; sy++) {
        const int py = y + sy;
        if(py < 0 || py >= s->h) continue;
        uint16_t* row = &s->px[py * s->stride];
        for(int sx = 0; sx < w; sx++) {
            const int px = x + sx;
            if(px < 0 || px >= s->w) continue;
            const uint8_t a = alpha[sy * w + sx];
            if(!a) continue;
            row[px] = a == 255 ? rgb[sy * w + sx] : nui_mix(row[px], rgb[sy * w + sx], a);
        }
    }
}

static inline void rgb_unpack(uint16_t c, int* r, int* g, int* b) {
    const uint16_t v = (uint16_t)((c << 8) | (c >> 8));
    *r = (v >> 11) & 31;
    *g = (v >> 5) & 63;
    *b = v & 31;
}

void nui_sprite_scaled(
    NuiSurface* s,
    int x,
    int y,
    const uint16_t* rgb,
    const uint8_t* alpha,
    int w,
    int h,
    int dw,
    int dh) {
    if(!rgb || !alpha || w <= 0 || h <= 0 || dw <= 0 || dh <= 0) return;
    if(dw == w && dh == h) {
        nui_sprite(s, x, y, rgb, alpha, w, h);
        return;
    }
    /* box filter over the source pixels each target pixel covers
     * (alpha-weighted colour, so soft edges do not darken) */
    for(int ty = 0; ty < dh; ty++) {
        const int py = y + ty;
        if(py < 0 || py >= s->h) continue;
        const int sy0 = ty * h / dh;
        int sy1 = (ty + 1) * h / dh;
        if(sy1 <= sy0) sy1 = sy0 + 1;
        uint16_t* row = &s->px[py * s->stride];
        for(int tx = 0; tx < dw; tx++) {
            const int px = x + tx;
            if(px < 0 || px >= s->w) continue;
            const int sx0 = tx * w / dw;
            int sx1 = (tx + 1) * w / dw;
            if(sx1 <= sx0) sx1 = sx0 + 1;
            uint32_t ar = 0, ag = 0, ab = 0, aa = 0, n = 0;
            for(int sy = sy0; sy < sy1; sy++) {
                for(int sx = sx0; sx < sx1; sx++) {
                    const int i = sy * w + sx;
                    const uint8_t a = alpha[i];
                    n++;
                    if(!a) continue;
                    int r, g, b;
                    rgb_unpack(rgb[i], &r, &g, &b);
                    ar += (uint32_t)r * a;
                    ag += (uint32_t)g * a;
                    ab += (uint32_t)b * a;
                    aa += a;
                }
            }
            if(!aa) continue;
            const uint16_t v = (uint16_t)(((ar / aa) << 11) | ((ag / aa) << 5) | (ab / aa));
            const uint16_t c = (uint16_t)((v << 8) | (v >> 8));
            const uint8_t a = (uint8_t)(aa / n);
            row[px] = a >= 250 ? c : nui_mix(row[px], c, a);
        }
    }
}
