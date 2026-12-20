/**
 * @file hdc.c
 * HD canvas, see hdc.h.
 */
#include "hdc.h"
#include "hdc_fonts.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#define HDC_ALLOC(n) heap_caps_malloc((n), MALLOC_CAP_SPIRAM)
#else
#define HDC_ALLOC(n) malloc(n)
#endif

static volatile bool hdc_enabled = true;
static uint8_t* cov = NULL;
/* Accent mask (app look): 1 where the ink was last laid by a filled box, so
 * the display can colour selections, buttons and bars in the app's colour
 * while text and lines keep the plain ink. */
static uint8_t* acc = NULL;
static uint8_t acc_paint = 0;
/* Bit 1 of the accent mask: "opaque". A white (clear) box or rounded box
 * drawn by a view (popup, dialog, speech bubble) covers what lies under the
 * UI: on screens with a colour backdrop (native lists, Embo animations) the
 * display paints the field colour there instead of letting the backdrop show
 * through. Bitmaps erasing their own background do not count. */
#define ACC_OPAQUE 2
static bool opq_paint = false;
static bool in_mono_region = false;
static bool frame_valid = false;
static bool suspended = false;
static float g_ox = 4.0f, g_oy = 7.0f, g_sx = 2.4375f, g_sy = 2.4375f;
/* Stroke width of diagonal lines, circles and rounded frames on the panel. */
static float g_t = 2.0f;

static HdcSpriteHook sprite_hook = NULL;

void hdc_set_sprite_hook(HdcSpriteHook hook) {
    sprite_hook = hook;
}

bool hdc_sprite(const void* icon, int x, int y) {
    return frame_valid && cov && sprite_hook && sprite_hook(icon, x, y);
}

static HdcSprite placed[HDC_SPRITES_MAX];
static size_t placed_n = 0;

bool hdc_place_sprite(const uint16_t* rgb, const uint8_t* alpha, int w, int h, int x, int y) {
    if(placed_n >= HDC_SPRITES_MAX) return false;
    HdcSprite* s = &placed[placed_n++];
    s->rgb = rgb;
    s->alpha = alpha;
    s->x = (int16_t)lroundf(g_ox + x * g_sx);
    s->y = (int16_t)lroundf(g_oy + y * g_sy);
    s->w = (uint16_t)w;
    s->h = (uint16_t)h;
    return true;
}

bool hdc_place_sprite_px(const uint16_t* rgb, const uint8_t* alpha, int w, int h, int px, int py) {
    if(placed_n >= HDC_SPRITES_MAX) return false;
    HdcSprite* s = &placed[placed_n++];
    s->rgb = rgb;
    s->alpha = alpha;
    s->x = (int16_t)px;
    s->y = (int16_t)py;
    s->w = (uint16_t)w;
    s->h = (uint16_t)h;
    return true;
}

const HdcSprite* hdc_placed_sprites(size_t* n) {
    *n = frame_valid ? placed_n : 0;
    return placed;
}

void hdc_set_enabled(bool enabled) {
    hdc_enabled = enabled;
}

bool hdc_is_enabled(void) {
    return hdc_enabled;
}

void hdc_get_geometry(float* ox, float* oy, float* sx, float* sy) {
    *ox = g_ox;
    *oy = g_oy;
    *sx = g_sx;
    *sy = g_sy;
}

void hdc_set_geometry(float ox, float oy, float sx, float sy) {
    g_ox = ox;
    g_oy = oy;
    g_sx = sx;
    g_sy = sy;
    const float s = sx < sy ? sx : sy;
    g_t = s * 0.9f;
    if(g_t < 1.0f) g_t = 1.0f;
}

void hdc_frame_begin(void) {
    suspended = false;
    placed_n = 0;
    if(!hdc_enabled) {
        frame_valid = false;
        return;
    }
    if(!cov) cov = HDC_ALLOC(HDC_W * HDC_H);
    if(!cov) {
        frame_valid = false;
        return;
    }
    memset(cov, 0, HDC_W * HDC_H);
    if(!acc) acc = HDC_ALLOC(HDC_W * HDC_H);
    if(acc) memset(acc, 0, HDC_W * HDC_H);
    frame_valid = hdc_enabled;
    suspended = false;
}

void hdc_frame_invalidate(void) {
    frame_valid = false;
}

bool hdc_frame_valid(void) {
    return frame_valid && cov;
}

const uint8_t* hdc_coverage(void) {
    return cov;
}

const uint8_t* hdc_accent_mask(void) {
    return (frame_valid && cov) ? acc : NULL;
}

/* ------------------------------------------------------------------ */

/* Drawing calls work while mirroring is suspended: that is when widgets
 * draw their own HD version. */
static inline bool active(void) {
    return frame_valid && cov;
}

void hdc_suspend(bool suspend) {
    suspended = suspend;
}

bool hdc_mirroring(void) {
    return frame_valid && cov && !suspended;
}

static inline void put(HdcMode m, int x, int y, int a) {
    if(a <= 0 || x < 0 || y < 0 || x >= HDC_W || y >= HDC_H) return;
    if(a > 255) a = 255;
    const size_t i = (size_t)y * HDC_W + x;
    uint8_t* p = &cov[i];
    const int d = *p;
    if(acc) {
        if(m == HdcClear) {
            if(opq_paint && a >= 128) acc[i] |= ACC_OPAQUE;
        } else if(m == HdcSet || acc_paint || d < 128) {
            acc[i] = (uint8_t)((acc[i] & ACC_OPAQUE) | acc_paint);
        }
    }
    switch(m) {
    case HdcSet:
        *p = (uint8_t)(d + (((255 - d) * a + 127) / 255));
        break;
    case HdcClear:
        *p = (uint8_t)((d * (255 - a) + 127) / 255);
        break;
    default:
        *p = (uint8_t)(d + a - ((2 * d * a + 127) / 255));
        break;
    }
}

static inline float px_x(float mx) {
    return g_ox + mx * g_sx;
}
static inline float px_y(float my) {
    return g_oy + my * g_sy;
}

/* Integer-snapped filled rectangle in panel pixels [x0,x1) x [y0,y1). */
static void fill_px(HdcMode m, int x0, int y0, int x1, int y1) {
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > HDC_W) x1 = HDC_W;
    if(y1 > HDC_H) y1 = HDC_H;
    for(int y = y0; y < y1; y++) {
        uint8_t* row = &cov[y * HDC_W];
        if(acc && x1 > x0) {
            uint8_t* ar = &acc[y * HDC_W];
            if(m == HdcClear) {
                if(opq_paint)
                    for(int x = x0; x < x1; x++) ar[x] |= ACC_OPAQUE;
            } else if(m == HdcSet || acc_paint) {
                for(int x = x0; x < x1; x++) ar[x] = (uint8_t)((ar[x] & ACC_OPAQUE) | acc_paint);
            } else if(m == HdcXor) {
                for(int x = x0; x < x1; x++)
                    if(row[x] < 128) ar[x] &= ACC_OPAQUE;
            }
        }
        if(m == HdcSet) {
            memset(row + x0, 255, (x1 > x0) ? (size_t)(x1 - x0) : 0);
        } else if(m == HdcClear) {
            if(x1 > x0) memset(row + x0, 0, (size_t)(x1 - x0));
        } else {
            for(int x = x0; x < x1; x++) row[x] = (uint8_t)(255 - row[x]);
        }
    }
}

static inline int snap_x(float mx) {
    return (int)lroundf(px_x(mx));
}
static inline int snap_y(float my) {
    return (int)lroundf(px_y(my));
}

void hdc_box(HdcMode m, int x, int y, int w, int h) {
    if(!active() || w <= 0 || h <= 0) return;
    acc_paint = m != HdcClear;
    opq_paint = m == HdcClear && !in_mono_region;
    fill_px(m, snap_x(x), snap_y(y), snap_x(x + w), snap_y(y + h));
    acc_paint = 0;
    opq_paint = false;
}

void hdc_box_alpha(HdcMode m, int x, int y, int w, int h, uint8_t alpha) {
    if(!active() || w <= 0 || h <= 0) return;
    for(int py = snap_y(y); py < snap_y(y + h); py++)
        for(int px = snap_x(x); px < snap_x(x + w); px++) put(m, px, py, alpha);
}

void hdc_vline_thin(HdcMode m, int x, int y0, int y1, float width, uint8_t alpha) {
    if(!active()) return;
    const float c = px_x(x + 0.5f);
    const float l = c - width / 2, r = c + width / 2;
    for(int px = (int)floorf(l); px <= (int)ceilf(r); px++) {
        const float a0 = fmaxf(l, (float)px), a1 = fminf(r, (float)px + 1);
        if(a1 <= a0) continue;
        const int a = (int)((a1 - a0) * alpha + 0.5f);
        for(int py = snap_y(y0); py < snap_y(y1 + 1); py++) put(m, px, py, a);
    }
}

/* Axis-aligned mono pixels map to exactly the panel pixels they cover, so
 * neighbouring lines, frames and boxes join without seams. */
static void hline(HdcMode m, int x0, int x1, int y) {
    fill_px(m, snap_x(x0), snap_y(y), snap_x(x1 + 1), snap_y(y + 1));
}

static void vline(HdcMode m, int x, int y0, int y1) {
    fill_px(m, snap_x(x), snap_y(y0), snap_x(x + 1), snap_y(y1 + 1));
}

void hdc_frame(HdcMode m, int x, int y, int w, int h) {
    if(!active() || w <= 0 || h <= 0) return;
    if(w <= 2 || h <= 2) {
        hdc_box(m, x, y, w, h);
        return;
    }
    acc_paint = m != HdcClear;
    hline(m, x, x + w - 1, y);
    hline(m, x, x + w - 1, y + h - 1);
    vline(m, x, y + 1, y + h - 2);
    vline(m, x + w - 1, y + 1, y + h - 2);
    acc_paint = 0;
}

void hdc_dot(HdcMode m, int x, int y) {
    if(!active()) return;
    fill_px(m, snap_x(x), snap_y(y), snap_x(x + 1), snap_y(y + 1));
}

static inline float clampf(float v, float a, float b) {
    return v < a ? a : (v > b ? b : v);
}

/* Signed distance to a rounded box (centre cx,cy, half size hx,hy, radius r). */
static float sd_rbox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(px - cx) - (hx - r);
    float qy = fabsf(py - cy) - (hy - r);
    const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    const float outside = sqrtf(ox * ox + oy * oy);
    const float inside = (qx > qy ? qx : qy);
    return outside + (inside < 0 ? inside : 0) - r;
}

static void rshape_c(HdcMode m, int x, int y, int w, int h, int r, bool ring, uint8_t corners);
static void rshape(HdcMode m, int x, int y, int w, int h, int r, bool ring) {
    rshape_c(m, x, y, w, h, r, ring, HDC_CORNERS_ALL);
}

static void rshape_c(HdcMode m, int x, int y, int w, int h, int r, bool ring, uint8_t corners) {
    const float x0 = (float)snap_x(x), x1 = (float)snap_x(x + w);
    const float y0 = (float)snap_y(y), y1 = (float)snap_y(y + h);
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2, hy = (y1 - y0) / 2;
    float rr = r * (g_sx < g_sy ? g_sx : g_sy);
    if(rr > hx) rr = hx;
    if(rr > hy) rr = hy;
    for(int py = (int)y0 - 1; py <= (int)y1; py++) {
        for(int px = (int)x0 - 1; px <= (int)x1; px++) {
            const float fx = px + 0.5f, fy = py + 0.5f;
            const int q = (fy < cy) ? ((fx < cx) ? 0 : 1) : ((fx < cx) ? 3 : 2);
            const float d = sd_rbox(fx, fy, cx, cy, hx, hy, (corners & (1 << q)) ? rr : 0.0f);
            float a = clampf(0.5f - d, 0, 1);
            if(ring) {
                const float ai = clampf(0.5f - (d + g_t), 0, 1);
                a -= ai;
            }
            if(a > 0) put(m, px, py, (int)(a * 255.0f + 0.5f));
        }
    }
}

void hdc_rbox(HdcMode m, int x, int y, int w, int h, int r) {
    if(!active() || w <= 0 || h <= 0) return;
    if(r <= 0) {
        hdc_box(m, x, y, w, h);
        return;
    }
    acc_paint = m != HdcClear;
    opq_paint = m == HdcClear && !in_mono_region;
    rshape(m, x, y, w, h, r, false);
    acc_paint = 0;
    opq_paint = false;
}

void hdc_rbox_corners(HdcMode m, int x, int y, int w, int h, int r, uint8_t corners) {
    if(!active() || w <= 0 || h <= 0) return;
    acc_paint = m != HdcClear;
    opq_paint = m == HdcClear && !in_mono_region;
    rshape_c(m, x, y, w, h, r, false, corners);
    acc_paint = 0;
    opq_paint = false;
}

void hdc_triangle(HdcMode m, float x0, float y0, float x1, float y1, float x2, float y2) {
    if(!active()) return;
    const float ax = px_x(x0 + 0.5f), ay = px_y(y0 + 0.5f);
    const float bx = px_x(x1 + 0.5f), by = px_y(y1 + 0.5f);
    const float cx = px_x(x2 + 0.5f), cy = px_y(y2 + 0.5f);
    const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if(area == 0) return;
    const float sgn = area > 0 ? 1.0f : -1.0f;
    const int X0 = (int)floorf(fminf(ax, fminf(bx, cx))) - 1, X1 = (int)ceilf(fmaxf(ax, fmaxf(bx, cx))) + 1;
    const int Y0 = (int)floorf(fminf(ay, fminf(by, cy))) - 1, Y1 = (int)ceilf(fmaxf(ay, fmaxf(by, cy))) + 1;
    const float ex[3][4] = {{ax, ay, bx, by}, {bx, by, cx, cy}, {cx, cy, ax, ay}};
    for(int py = Y0; py <= Y1; py++) {
        for(int px = X0; px <= X1; px++) {
            float dmin = 1e9f;
            for(int k = 0; k < 3; k++) {
                const float dx = ex[k][2] - ex[k][0], dy = ex[k][3] - ex[k][1];
                const float len = sqrtf(dx * dx + dy * dy);
                /* signed distance to the edge line, positive inside */
                const float d = sgn * (dx * (py + 0.5f - ex[k][1]) - dy * (px + 0.5f - ex[k][0])) / len;
                if(d < dmin) dmin = d;
            }
            const float a = clampf(dmin + 0.5f, 0, 1);
            if(a > 0) put(m, px, py, (int)(a * 255.0f + 0.5f));
        }
    }
}

/* ---- vector primitives ------------------------------------------------- */

/* Scan the panel pixels of a mono box and put coverage from a signed
 * distance function (panel pixels, negative inside). */
typedef float (*VSdf)(float px, float py, const void* ctx);
static void v_scan(HdcMode m, float x0, float y0, float x1, float y1, VSdf f, const void* ctx, uint8_t alpha) {
    if(!active()) return;
    int X0 = (int)floorf(px_x(x0)) - 1, X1 = (int)ceilf(px_x(x1)) + 1;
    int Y0 = (int)floorf(px_y(y0)) - 1, Y1 = (int)ceilf(px_y(y1)) + 1;
    if(X0 < 0) X0 = 0;
    if(Y0 < 0) Y0 = 0;
    if(X1 > HDC_W) X1 = HDC_W;
    if(Y1 > HDC_H) Y1 = HDC_H;
    for(int py = Y0; py < Y1; py++)
        for(int px = X0; px < X1; px++) {
            const float a = clampf(0.5f - f(px + 0.5f, py + 0.5f, ctx), 0, 1);
            if(a > 0) put(m, px, py, (int)(a * alpha + 0.5f));
        }
}

typedef struct {
    float cx, cy, hx, hy, r, s;
} VRRect;
static float v_rrect_sdf(float px, float py, const void* c) {
    const VRRect* q = c;
    const float d = sd_rbox(px, py, q->cx, q->cy, q->hx, q->hy, q->r);
    return q->s > 0 ? fabsf(d + q->s / 2) - q->s / 2 : d;
}

void hdc_v_rrect(HdcMode m, float x, float y, float w, float h, float r, float stroke, uint8_t alpha) {
    if(w <= 0 || h <= 0) return;
    VRRect q = {
        .cx = px_x(x + w / 2),
        .cy = px_y(y + h / 2),
        .hx = w * g_sx / 2,
        .hy = h * g_sy / 2,
        .r = r * g_sx,
        .s = stroke,
    };
    if(q.r > q.hx) q.r = q.hx;
    if(q.r > q.hy) q.r = q.hy;
    v_scan(m, x, y, x + w, y + h, v_rrect_sdf, &q, alpha);
}

typedef struct {
    float ax, ay, bx, by, w;
} VSeg;
static float v_seg_sdf(float px, float py, const void* c) {
    const VSeg* q = c;
    const float dx = q->bx - q->ax, dy = q->by - q->ay;
    const float l2 = dx * dx + dy * dy;
    float t = l2 > 0 ? ((px - q->ax) * dx + (py - q->ay) * dy) / l2 : 0;
    t = clampf(t, 0, 1);
    const float ex = px - (q->ax + t * dx), ey = py - (q->ay + t * dy);
    return sqrtf(ex * ex + ey * ey) - q->w / 2;
}

void hdc_v_capsule(HdcMode m, float x0, float y0, float x1, float y1, float width, uint8_t alpha) {
    VSeg q = {px_x(x0), px_y(y0), px_x(x1), px_y(y1), width};
    const float e = width / g_sx;
    v_scan(m, fminf(x0, x1) - e, fminf(y0, y1) - e, fmaxf(x0, x1) + e, fmaxf(y0, y1) + e, v_seg_sdf, &q, alpha);
}

void hdc_v_disc(HdcMode m, float cx, float cy, float r, uint8_t alpha) {
    VSeg q = {px_x(cx), px_y(cy), px_x(cx), px_y(cy), 2 * r * g_sx};
    v_scan(m, cx - r, cy - r, cx + r, cy + r, v_seg_sdf, &q, alpha);
}

typedef struct {
    float cx, cy, r, w, a0, a1;
} VArc;
static float v_arc_sdf(float px, float py, const void* c) {
    const VArc* q = c;
    const float dx = px - q->cx, dy = py - q->cy;
    float a = atan2f(dy, dx);
    /* bring the angle into [a0, a0 + 2pi) */
    while(a < q->a0) a += 6.2831853f;
    while(a >= q->a0 + 6.2831853f) a -= 6.2831853f;
    if(a <= q->a1) return fabsf(sqrtf(dx * dx + dy * dy) - q->r) - q->w / 2;
    float best = 1e9f;
    const float ends[2] = {q->a0, q->a1};
    for(int k = 0; k < 2; k++) {
        const float ex = px - (q->cx + q->r * cosf(ends[k])), ey = py - (q->cy + q->r * sinf(ends[k]));
        const float d = sqrtf(ex * ex + ey * ey);
        if(d < best) best = d;
    }
    return best - q->w / 2;
}

void hdc_v_arc(HdcMode m, float cx, float cy, float r, float a0, float a1, float width, uint8_t alpha) {
    VArc q = {px_x(cx), px_y(cy), r * g_sx, width, a0, a1};
    const float e = r + width / g_sx;
    v_scan(m, cx - e, cy - e, cx + e, cy + e, v_arc_sdf, &q, alpha);
}

typedef struct {
    float p[32];
    int n;
} VPoly;
static float v_poly_sdf(float px, float py, const void* c) {
    const VPoly* q = c;
    float d = 1e9f;
    bool in = false;
    for(int i = 0, j = q->n - 1; i < q->n; j = i++) {
        const float ax = q->p[2 * j], ay = q->p[2 * j + 1], bx = q->p[2 * i], by = q->p[2 * i + 1];
        const float dx = bx - ax, dy = by - ay;
        const float l2 = dx * dx + dy * dy;
        float t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
        t = clampf(t, 0, 1);
        const float ex = px - (ax + t * dx), ey = py - (ay + t * dy);
        const float e = ex * ex + ey * ey;
        if(e < d) d = e;
        if(((ay > py) != (by > py)) && (px < (bx - ax) * (py - ay) / (by - ay) + ax)) in = !in;
    }
    d = sqrtf(d);
    return in ? -d : d;
}

void hdc_v_poly(HdcMode m, const float* xy, int n, uint8_t alpha) {
    if(n < 3 || n > 16) return;
    VPoly q = {.n = n};
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for(int i = 0; i < n; i++) {
        q.p[2 * i] = px_x(xy[2 * i]);
        q.p[2 * i + 1] = px_y(xy[2 * i + 1]);
        x0 = fminf(x0, xy[2 * i]);
        x1 = fmaxf(x1, xy[2 * i]);
        y0 = fminf(y0, xy[2 * i + 1]);
        y1 = fmaxf(y1, xy[2 * i + 1]);
    }
    v_scan(m, x0, y0, x1, y1, v_poly_sdf, &q, alpha);
}

void hdc_rframe(HdcMode m, int x, int y, int w, int h, int r) {
    if(!active() || w <= 0 || h <= 0) return;
    if(r <= 0) {
        hdc_frame(m, x, y, w, h);
        return;
    }
    /* The mono frame's outer edge sits on the box edge; keep the stroke inside. */
    acc_paint = m != HdcClear;
    rshape(m, x, y, w, h, r, true);
    acc_paint = 0;
}

void hdc_line(HdcMode m, int x1, int y1, int x2, int y2) {
    if(!active()) return;
    if(y1 == y2) {
        hline(m, x1 < x2 ? x1 : x2, x1 < x2 ? x2 : x1, y1);
        return;
    }
    if(x1 == x2) {
        vline(m, x1, y1 < y2 ? y1 : y2, y1 < y2 ? y2 : y1);
        return;
    }
    const float ax = px_x(x1 + 0.5f), ay = px_y(y1 + 0.5f);
    const float bx = px_x(x2 + 0.5f), by = px_y(y2 + 0.5f);
    const float hw = g_t / 2.0f;
    const int minx = (int)floorf(fminf(ax, bx) - hw - 1), maxx = (int)ceilf(fmaxf(ax, bx) + hw + 1);
    const int miny = (int)floorf(fminf(ay, by) - hw - 1), maxy = (int)ceilf(fmaxf(ay, by) + hw + 1);
    const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    for(int py = miny; py <= maxy; py++) {
        for(int px = minx; px <= maxx; px++) {
            const float qx = px + 0.5f - ax, qy = py + 0.5f - ay;
            const float t = clampf((qx * dx + qy * dy) / len2, 0, 1);
            const float ex = qx - t * dx, ey = qy - t * dy;
            const float d = sqrtf(ex * ex + ey * ey) - hw;
            const float a = clampf(0.5f - d, 0, 1);
            if(a > 0) put(m, px, py, (int)(a * 255.0f + 0.5f));
        }
    }
}

static void round_shape(HdcMode m, int x, int y, int r, bool ring) {
    const float cx = px_x(x + 0.5f), cy = px_y(y + 0.5f);
    const float s = (g_sx + g_sy) / 2;
    const float R = (r + 0.5f) * s; /* outer edge of the mono shape */
    for(int py = (int)floorf(cy - R - 1); py <= (int)ceilf(cy + R + 1); py++) {
        for(int px = (int)floorf(cx - R - 1); px <= (int)ceilf(cx + R + 1); px++) {
            const float ddx = px + 0.5f - cx, ddy = py + 0.5f - cy;
            const float d = sqrtf(ddx * ddx + ddy * ddy) - R;
            float a = clampf(0.5f - d, 0, 1);
            if(ring) a -= clampf(0.5f - (d + g_t), 0, 1);
            if(a > 0) put(m, px, py, (int)(a * 255.0f + 0.5f));
        }
    }
}

void hdc_circle(HdcMode m, int x, int y, int r) {
    if(!active()) return;
    if(r <= 0) {
        hdc_dot(m, x, y);
        return;
    }
    round_shape(m, x, y, r, true);
}

void hdc_disc(HdcMode m, int x, int y, int r) {
    if(!active()) return;
    round_shape(m, x, y, r, false);
}

/* ------------------------------------------------------------------ */

static inline int tile_bit(const uint8_t* tiles, int x, int y) {
    if(x < 0 || y < 0 || x >= 128 || y >= 64) return 0;
    return (tiles[(y >> 3) * 128 + x] >> (y & 7)) & 1;
}

typedef struct {
    const uint8_t* tiles;
    int x0, y0, x1, y1; /* region, end-exclusive (mono pixels) */
} MonoRegion;

static inline int region_bit(const MonoRegion* r, int x, int y) {
    if(x < r->x0 || y < r->y0 || x >= r->x1 || y >= r->y1) return 0;
    return tile_bit(r->tiles, x, y);
}

/* Pixel (X, Y) of the region doubled with EPX/Scale2x. */
static int epx_bit(const MonoRegion* r, int X, int Y) {
    const int x = X >> 1, y = Y >> 1;
    const int p = region_bit(r, x, y);
    const int a = region_bit(r, x, y - 1), b = region_bit(r, x + 1, y);
    const int c = region_bit(r, x - 1, y), d = region_bit(r, x, y + 1);
    const int right = X & 1, low = Y & 1;
    if(!low && !right) return (c == a && c != d && a != b) ? a : p;
    if(!low && right) return (a == b && a != c && b != d) ? b : p;
    if(low && !right) return (d == c && d != b && c != a) ? c : p;
    return (b == d && b != a && d != c) ? d : p;
}

void hdc_mono_region(
    HdcMode m,
    const uint8_t* tiles,
    int x,
    int y,
    int w,
    int h,
    bool opaque) {
    if(!active() || w <= 0 || h <= 0) return;
    if(x < 0) {
        w += x;
        x = 0;
    }
    if(y < 0) {
        h += y;
        y = 0;
    }
    if(x + w > 128) w = 128 - x;
    if(y + h > 64) h = 64 - y;
    if(w <= 0 || h <= 0) return;
    if(opaque) {
        in_mono_region = true;
        hdc_box(m == HdcClear ? HdcSet : HdcClear, x, y, w, h);
        in_mono_region = false;
    }
    /* Pixel art is first doubled with EPX/Scale2x (rounds diagonal steps but
     * keeps straight edges and 1-px lines), then sampled bilinearly at
     * half the scale with a sharpened ramp: anti-aliased curves instead of
     * staircases, crisp straight edges. */
    const int X0 = snap_x(x) - 1, X1 = snap_x(x + w) + 1;
    const int Y0 = snap_y(y) - 1, Y1 = snap_y(y + h) + 1;
    const MonoRegion r = {tiles, x, y, x + w, y + h};
    const float sx2 = g_sx * 0.5f, sy2 = g_sy * 0.5f;
    for(int py = Y0; py < Y1; py++) {
        const float v = (py + 0.5f - g_oy) / sy2 - 0.5f;
        const int vy = (int)floorf(v);
        const float fy = v - vy;
        for(int px = X0; px < X1; px++) {
            const float u = (px + 0.5f - g_ox) / sx2 - 0.5f;
            const int ux = (int)floorf(u);
            const float fx = u - ux;
            const float p00 = epx_bit(&r, ux, vy);
            const float p10 = epx_bit(&r, ux + 1, vy);
            const float p01 = epx_bit(&r, ux, vy + 1);
            const float p11 = epx_bit(&r, ux + 1, vy + 1);
            if(p00 + p10 + p01 + p11 == 0) continue;
            const float val = (p00 * (1 - fx) + p10 * fx) * (1 - fy) + (p01 * (1 - fx) + p11 * fx) * fy;
            float a = clampf((val - 0.5f) * 1.8f + 0.5f, 0, 1);
            if(a > 0) put(m, px, py, (int)(a * 255.0f + 0.5f));
        }
    }
}

/* ------------------------------------------------------------------ */

static uint32_t utf8_next(const char** s) {
    const uint8_t* p = (const uint8_t*)*s;
    uint32_t c = *p++;
    if(c >= 0xC0 && c < 0xE0 && (*p & 0xC0) == 0x80) {
        c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
    } else if(c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) {
        c = ((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F);
        p += 2;
    }
    *s = (const char*)p;
    return c;
}

static const HdcGlyph* glyph_find(const HdcFontData* f, uint32_t cp) {
    int lo = 0, hi = (int)f->glyph_count - 1;
    while(lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint32_t c = f->glyphs[mid].codepoint;
        if(c == cp) return &f->glyphs[mid];
        if(c < cp)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return NULL;
}

bool hdc_text_supported(HdcFont f, const char* utf8) {
    if(f >= HdcFontCount || !utf8) return false;
    const HdcFontData* fd = hdc_fonts[f];
    while(*utf8) {
        const uint32_t cp = utf8_next(&utf8);
        if(!glyph_find(fd, cp)) return false;
    }
    return true;
}

static inline int glyph_alpha(const HdcFontData* f, const HdcGlyph* g, int gx, int gy) {
    if(gx < 0 || gy < 0 || gx >= g->w || gy >= g->h) return 0;
    const uint32_t i = (uint32_t)gy * g->w + gx;
    const uint8_t b = f->bits[g->offset + (i >> 1)];
    return ((i & 1) ? (b >> 4) : (b & 0x0F)) * 17;
}

void hdc_text(HdcMode m, HdcFont f, int x, int baseline, int mono_w, HdcAlign align, const char* utf8) {
    if(!active() || f >= HdcFontCount || !utf8) return;
    const HdcFontData* fd = hdc_fonts[f];
    /* natural width (1/16 px advances) */
    int32_t nat16 = 0;
    for(const char* s = utf8; *s;) {
        const HdcGlyph* g = glyph_find(fd, utf8_next(&s));
        if(g) nat16 += g->advance16;
    }
    if(nat16 <= 0) return;
    const float natural = nat16 / 16.0f;
    const float box = mono_w * g_sx;
    float hs = 1.0f;
    if(mono_w > 0 && natural > box) {
        hs = box / natural;
        if(hs < 0.72f) hs = 0.72f;
    }
    const float width = natural * hs;
    float pen = px_x((float)x);
    if(mono_w > 0) {
        if(align == HdcAlignCenter)
            pen += (box - width) / 2;
        else if(align == HdcAlignRight)
            pen += box - width;
    }
    const int base = (int)lroundf(px_y((float)baseline)) + fd->baseline_shift;
    for(const char* s = utf8; *s;) {
        const HdcGlyph* g = glyph_find(fd, utf8_next(&s));
        if(!g) continue;
        if(g->w && g->h) {
            const float gx0 = pen + g->x_off * hs;
            const int top = base + g->y_off; /* y_off: from baseline, negative up */
            const int X0 = (int)floorf(gx0), X1 = (int)ceilf(gx0 + g->w * hs);
            for(int gy = 0; gy < g->h; gy++) {
                for(int px = X0; px <= X1; px++) {
                    int a;
                    if(hs == 1.0f) {
                        /* fractional pen: linear blend of two source columns */
                        const float u = px + 0.5f - gx0 - 0.5f;
                        const int ui = (int)floorf(u);
                        const float fu = u - ui;
                        a = (int)(glyph_alpha(fd, g, ui, gy) * (1 - fu) +
                                  glyph_alpha(fd, g, ui + 1, gy) * fu + 0.5f);
                    } else {
                        const float u = (px + 0.5f - gx0) / hs - 0.5f;
                        const int ui = (int)floorf(u);
                        const float fu = u - ui;
                        a = (int)(glyph_alpha(fd, g, ui, gy) * (1 - fu) +
                                  glyph_alpha(fd, g, ui + 1, gy) * fu + 0.5f);
                    }
                    if(a > 0) put(m, px, top + gy, a);
                }
            }
        }
        pen += g->advance16 / 16.0f * hs;
    }
}
