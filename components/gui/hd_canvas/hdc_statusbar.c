/**
 * @file hdc_statusbar.c
 * Renderer of the HD status bar (see hdc_statusbar.h). No Furi dependencies:
 * the PC preview links this file as it is.
 */
#include "hdc_statusbar.h"
#include "nui.h"
#include "nui_assets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

extern const NuiFont hdc_app_font_tiny;
extern const NuiFont hdc_app_font_mono;

#define W HDC_STATUSBAR_W
#define H HDC_STATUSBAR_H

/* N8schicht header colours (N8 Theme 2: headerBg / stripBg, text, dim);
 * state colours from docs/APP_LOOK.md. */
#define C_BG_TOP   0x18203A
#define C_BG_BOT   0x0C1122
#define C_TEXT     0xF5F7FB
#define C_DIM      0x9FB7E8
#define C_OFF      0x3A4566
#define C_VIOLET   0xBF5AF2
#define C_MOON0    0xFFF3B0
#define C_MOON1    0xFF9F0A
#define C_GREEN    0x68BE6E
#define C_AMBER    0xE0B640
#define C_RED      0xE8604C
#define C_BLUE     0x5492EC
#define C_BRAND    0x5AC8FA

typedef struct {
    uint16_t* px;
    int stride;
} Strip;

static inline uint16_t rgb(uint32_t c) {
    return nui_rgb((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c);
}

static inline void put(Strip* s, int x, int y, uint16_t c, int a) {
    if(x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
    if(a > 255) a = 255;
    uint16_t* p = &s->px[y * s->stride + x];
    *p = nui_mix(*p, c, (uint8_t)a);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Anti-aliased capsule (thick line with round ends) from (x0,y0) to (x1,y1),
 * pixel centres at +0.5. */
static void capsule(Strip* s, float x0, float y0, float x1, float y1, float width, uint16_t c, int alpha) {
    const float r = width * 0.5f;
    const int bx0 = (int)floorf(fminf(x0, x1) - r - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + r + 1);
    const int by0 = (int)floorf(fminf(y0, y1) - r - 1), by1 = (int)ceilf(fmaxf(y0, y1) + r + 1);
    const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    for(int y = by0; y <= by1; y++) {
        for(int x = bx0; x <= bx1; x++) {
            const float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = len2 > 0 ? (px * dx + py * dy) / len2 : 0;
            t = clampf(t, 0, 1);
            const float ex = px - t * dx, ey = py - t * dy;
            const float d = sqrtf(ex * ex + ey * ey);
            const float cov = clampf(r + 0.5f - d, 0, 1);
            if(cov > 0) put(s, x, y, c, (int)(cov * alpha));
        }
    }
}

static void disc(Strip* s, float cx, float cy, float r, uint16_t c, int alpha) {
    capsule(s, cx, cy, cx, cy, r * 2, c, alpha);
}

/* Arc around cx,cy, angles in radians (0 = right, y down), round-ish ends. */
static void arc(Strip* s, float cx, float cy, float r, float a0, float a1, float width, uint16_t c, int alpha) {
    const int bx0 = (int)floorf(cx - r - width), bx1 = (int)ceilf(cx + r + width);
    const int by0 = (int)floorf(cy - r - width), by1 = (int)ceilf(cy + r + width);
    for(int y = by0; y <= by1; y++) {
        for(int x = bx0; x <= bx1; x++) {
            const float px = x + 0.5f - cx, py = y + 0.5f - cy;
            float a = atan2f(py, px);
            if(a < a0 || a > a1) continue;
            const float d = fabsf(sqrtf(px * px + py * py) - r);
            const float cov = clampf(width * 0.5f + 0.5f - d, 0, 1);
            if(cov > 0) put(s, x, y, c, (int)(cov * alpha));
        }
    }
}

static void rect(Strip* s, int x, int y, int w, int h, uint16_t c) {
    NuiSurface n = {.px = s->px, .w = W, .h = H, .stride = (int16_t)s->stride};
    nui_fill_rect(&n, x, y, w, h, c);
}

static void rrect(Strip* s, int x, int y, int w, int h, int r, uint16_t c) {
    NuiSurface n = {.px = s->px, .w = W, .h = H, .stride = (int16_t)s->stride};
    nui_fill_round_rect(&n, x, y, w, h, r, c);
}

static int text(Strip* s, const NuiFont* f, int x, int y, const char* t, uint16_t c, int max_w) {
    NuiSurface n = {.px = s->px, .w = W, .h = H, .stride = (int16_t)s->stride};
    return nui_text(&n, f, x, y, t, c, max_w);
}

/* ---- icons: each draws into a box starting at x, 10 px high (y 2..11),
 * returns its width. --------------------------------------------------- */

static int icon_sd(Strip* s, int x, bool ok, bool err) {
    const uint16_t c = rgb(err ? C_RED : (ok ? C_TEXT : C_OFF));
    /* card body with the cut corner top right */
    rect(s, x, 4, 8, 8, c);
    rect(s, x, 2, 5, 2, c);
    capsule(s, x + 5.2f, 2.6f, x + 7.4f, 4.6f, 1.3f, c, 255);
    put(s, x + 5, 3, c, 255);
    /* contacts */
    const uint16_t bg = rgb(C_BG_BOT);
    for(int i = 0; i < 3; i++) rect(s, x + 1 + i * 2, 3, 1, 3, bg);
    return 8;
}

static int icon_bt(Strip* s, int x, bool connected) {
    const uint16_t c = rgb(connected ? C_BLUE : C_TEXT);
    const float cx = x + 3.5f;
    capsule(s, cx, 2.3f, cx, 11.7f, 1.3f, c, 255);
    capsule(s, cx, 2.3f, cx + 3.0f, 4.9f, 1.3f, c, 255);
    capsule(s, cx + 3.0f, 4.9f, cx - 2.8f, 9.4f, 1.3f, c, 255);
    capsule(s, cx, 11.7f, cx + 3.0f, 9.1f, 1.3f, c, 255);
    capsule(s, cx + 3.0f, 9.1f, cx - 2.8f, 4.6f, 1.3f, c, 255);
    return 8;
}

static int icon_wifi(Strip* s, int x) {
    const uint16_t c = rgb(C_TEXT);
    const float cx = x + 5.5f, cy = 11.0f;
    const float a0 = -3.14159265f * 0.77f, a1 = -3.14159265f * 0.23f;
    disc(s, cx, cy - 0.6f, 1.1f, c, 255);
    arc(s, cx, cy, 3.6f, a0, a1, 1.4f, c, 255);
    arc(s, cx, cy, 6.4f, a0, a1, 1.4f, c, 255);
    arc(s, cx, cy, 9.2f, a0 + 0.08f, a1 - 0.08f, 1.4f, c, 255);
    return 11;
}

/* Two arrows: data link to the Studio app. */
static int icon_link(Strip* s, int x) {
    const uint16_t c = rgb(C_GREEN);
    capsule(s, x + 0.8f, 5.0f, x + 8.2f, 5.0f, 1.3f, c, 255);
    capsule(s, x + 8.2f, 5.0f, x + 6.0f, 2.8f, 1.3f, c, 255);
    capsule(s, x + 0.8f, 9.4f, x + 8.2f, 9.4f, 1.3f, c, 255);
    capsule(s, x + 0.8f, 9.4f, x + 3.0f, 11.6f, 1.3f, c, 255);
    return 9;
}

static int icon_lock(Strip* s, int x) {
    const uint16_t c = rgb(C_AMBER);
    arc(s, x + 4.0f, 6.0f, 2.4f, -3.14159265f, 0.0f, 1.3f, c, 255);
    capsule(s, x + 1.6f, 6.0f, x + 1.6f, 7.0f, 1.3f, c, 255);
    capsule(s, x + 6.4f, 6.0f, x + 6.4f, 7.0f, 1.3f, c, 255);
    rrect(s, x, 6, 8, 6, 1, c);
    put(s, x + 3, 8, rgb(C_BG_BOT), 255);
    put(s, x + 4, 8, rgb(C_BG_BOT), 255);
    put(s, x + 3, 9, rgb(C_BG_BOT), 200);
    put(s, x + 4, 9, rgb(C_BG_BOT), 200);
    return 8;
}

/* Speaker with a slash: silent mode. */
static int icon_mute(Strip* s, int x) {
    const uint16_t c = rgb(C_DIM);
    rect(s, x, 5, 3, 4, c);
    for(int i = 0; i < 4; i++) rect(s, x + 3 + i, 4 - i, 1, 6 + 2 * i, c);
    capsule(s, x + 0.5f, 11.5f, x + 8.5f, 2.5f, 1.2f, rgb(C_RED), 255);
    return 9;
}

static int battery(Strip* s, int x, const HdcStatusState* st) {
    /* 21 x 10 outline + nub, fill by level */
    const uint16_t frame = rgb(C_TEXT), bg = rgb(C_BG_BOT);
    const int bw = 20, bh = 10, y = 2;
    rrect(s, x, y, bw, bh, 2, frame);
    rrect(s, x + 1, y + 1, bw - 2, bh - 2, 1, bg);
    rect(s, x + bw, y + 3, 2, 4, frame);
    if(!st->battery_valid) {
        capsule(s, x + 7.0f, 7.0f, x + 13.0f, 7.0f, 1.3f, rgb(C_DIM), 255);
        return bw + 2;
    }
    const int pct = st->battery_pct > 100 ? 100 : st->battery_pct;
    uint32_t col = pct <= 15 ? C_RED : (pct <= 35 ? C_AMBER : C_GREEN);
    if(st->charging) col = C_GREEN;
    const int inner = bw - 4;
    int fw = (pct * inner + 50) / 100;
    if(pct > 0 && fw < 1) fw = 1;
    if(fw > 0) rect(s, x + 2, y + 2, fw, bh - 4, rgb(col));
    /* partial last column for a smooth level */
    const int rem = (pct * inner * 255 / 100) - fw * 255;
    if(rem > 0 && fw < inner) {
        for(int yy = y + 2; yy < y + bh - 2; yy++) put(s, x + 2 + fw, yy, rgb(col), rem);
    }
    if(st->charging) {
        /* bolt over the fill, with a dark outline so it reads on green */
        const float bx = x + bw / 2.0f;
        const float pts[6][2] = {
            {bx + 1.6f, 2.6f}, {bx - 2.2f, 7.4f}, {bx + 0.4f, 7.0f},
            {bx - 1.4f, 11.4f}, {bx + 2.4f, 6.4f}, {bx - 0.2f, 6.8f}};
        for(int i = 0; i < 5; i++)
            capsule(s, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 2.6f, bg, 255);
        for(int i = 0; i < 5; i++)
            capsule(s, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 1.2f, rgb(0xFFE070), 255);
    }
    return bw + 2;
}

/* Crescent moon of the N8schicht logo (disc minus a shifted disc), 4x4 AA. */
static void moon(Strip* s, float cx, float cy, float r) {
    const float ox = r * 0.55f, oy = -r * 0.45f, rr = r * 0.9f;
    for(int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) {
        const uint16_t c = nui_mix(rgb(C_MOON0), rgb(C_MOON1), (uint8_t)clampf((y - (cy - r)) * 255.0f / (2 * r), 0, 255));
        for(int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            int hits = 0;
            for(int sy = 0; sy < 4; sy++) {
                for(int sx = 0; sx < 4; sx++) {
                    const float qx = x + (sx + 0.5f) / 4 - cx, qy = y + (sy + 0.5f) / 4 - cy;
                    const float dx = qx - ox, dy = qy - oy;
                    if(qx * qx + qy * qy <= r * r && dx * dx + dy * dy > rr * rr) hits++;
                }
            }
            put(s, x, y, c, hits * 255 / 16);
        }
    }
}

void hdc_statusbar_render(uint16_t* px, int stride, const HdcStatusState* st) {
    Strip s = {.px = px, .stride = stride};
    /* background: N8 header glass on the night sky, accent line at the bottom */
    for(int y = 0; y < H; y++) {
        const uint16_t c = nui_mix(rgb(C_BG_TOP), rgb(C_BG_BOT), (uint8_t)(y * 255 / (H - 2)));
        uint16_t* row = &px[y * stride];
        for(int x = 0; x < W; x++) row[x] = c;
    }
    const uint32_t acc = st->accent ? st->accent : C_BRAND;
    const uint16_t accent = rgb(acc);
    for(int x = 0; x < W; x++) {
        /* accent -> violet gradient (N8 pill) that fades out to the right */
        const int a = x < 160 ? 230 : 230 - (x - 160) * 150 / 160;
        put(&s, x, H - 1, nui_mix(accent, rgb(C_VIOLET), (uint8_t)(x * 255 / W)), a);
    }
    for(int x = 0; x < W; x++) put(&s, x, 0, rgb(0xFFFFFF), 14); /* glass top highlight */

    /* ---- left: crescent moon (Die N8schicht) + title ---- */
    moon(&s, 6.5f, 6.5f, 4.6f);
    const char* title = st->title[0] ? st->title : "Embo";

    /* ---- right side, laid out from the right edge ---- */
    int x = W - 3;
    char buf[12];

    /* battery */
    x -= 22;
    battery(&s, x, st);
    if(st->battery_valid) {
        snprintf(buf, sizeof(buf), "%u%%", (unsigned)(st->battery_pct > 100 ? 100 : st->battery_pct));
        const int tw = nui_text_width(&hdc_app_font_tiny, buf);
        x -= tw + 3;
        const uint16_t pc = st->battery_pct <= 15 && !st->charging ? rgb(C_RED) : rgb(C_TEXT);
        text(&s, &hdc_app_font_tiny, x, 0, buf, pc, 0);
    }

    /* clock */
    if(st->time_valid) {
        snprintf(buf, sizeof(buf), "%02u:%02u", st->hour % 24, st->minute % 60);
        const int tw = nui_text_width(&hdc_app_font_mono, buf);
        x -= tw + 7;
        text(&s, &hdc_app_font_mono, x, -2, buf, rgb(C_TEXT), 0);
        /* no date (Daniel, 18.12.): the clock alone keeps the bar calm */
    }

    /* separator */
    x -= 6;
    capsule(&s, x + 0.5f, 3.5f, x + 0.5f, 10.5f, 1.0f, rgb(C_OFF), 255);
    x -= 3;

    /* state icons, right to left */
    int iw;
    iw = 8;
    x -= iw;
    icon_sd(&s, x, st->sd, st->sd_error);
    if(st->wifi) {
        x -= 11 + 5;
        icon_wifi(&s, x);
    }
    if(st->bt) {
        x -= 8 + 4;
        icon_bt(&s, x, st->bt_connected);
    }
    if(st->rpc) {
        x -= 9 + 5;
        icon_link(&s, x);
    }
    if(st->stealth) {
        x -= 9 + 5;
        icon_mute(&s, x);
    }
    if(st->locked) {
        x -= 8 + 5;
        icon_lock(&s, x);
    }

    /* title gets whatever is left */
    const int tx = 12;
    const int max_w = x - 8 - tx;
    if(max_w > 20) text(&s, &nui_font_small, tx, -2, title, rgb(C_TEXT), max_w);
}
