/* SDR app: native HD (320x170) drawing of the spectrum view.
 *
 *   header   source + window, info          (panel bar, 0..18)
 *   graph    dB grid, filled live trace, peak hold, marker
 *   axis     frequency labels
 *   wf       colour waterfall, newest row on top
 *   footer   marker frequency + level, view  (panel bar, 152..170)
 *
 * Drawn straight into the display backdrop via hdc_app (the app look gives
 * the colours: accent = Sub-GHz orange). */
#include "spectrum_hd.h"

#include <string.h>
#include <stdio.h>

#define GX0 30 /* graph left (after the dB labels) */
#define GX1 316 /* graph right (exclusive) */
#define HEAD_H 19
#define FOOT_Y 152

static const char* const hd_mode_names[DisplayCount] = {"Live", "Peak", "Wasserfall", "Split"};

void hd_put(HdcAppSurface* s, int x, int y, uint16_t c, uint8_t a) {
    if(x < 0 || y < 0 || x >= s->w || y >= s->h || !a) return;
    uint16_t* p = &s->px[y * s->stride + x];
    *p = a == 255 ? c : hdc_app_mix(*p, c, a);
}

void hd_line(HdcAppSurface* s, float x0, float y0, float x1, float y1, uint16_t c) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = hd_sqrtf(dx * dx + dy * dy);
    const int n = (int)(len * 2.0f) + 1;
    for(int i = 0; i <= n; i++) {
        const float t = (float)i / (float)n;
        const float x = x0 + dx * t, y = y0 + dy * t;
        const int ix = (int)hd_floorf(x), iy = (int)hd_floorf(y);
        const float fx = x - ix, fy = y - iy;
        /* bilinear splat, slightly heavier than one pixel */
        hd_put(s, ix, iy, c, (uint8_t)hd_fminf(255.0f, (1 - fx) * (1 - fy) * 330.0f));
        hd_put(s, ix + 1, iy, c, (uint8_t)hd_fminf(255.0f, fx * (1 - fy) * 330.0f));
        hd_put(s, ix, iy + 1, c, (uint8_t)hd_fminf(255.0f, (1 - fx) * fy * 330.0f));
        hd_put(s, ix + 1, iy + 1, c, (uint8_t)hd_fminf(255.0f, fx * fy * 330.0f));
    }
}

/* Heat scale: night blue -> teal -> rust -> Embo orange -> warm white. */
static uint16_t heat_lut[256];
static bool heat_ready = false;

uint16_t hd_heat(uint8_t v) {
    if(!heat_ready) {
        static const struct {
            uint8_t at;
            uint32_t rgb;
        } stops[] = {
            {0, 0x0E0E16},
            {64, 0x183C4E},
            {128, 0x96461E},
            {192, 0xF28C28},
            {255, 0xFFECC8},
        };
        for(int i = 0; i < 256; i++) {
            int k = 0;
            while(k < 3 && i > stops[k + 1].at) k++;
            const int a = stops[k].at, b = stops[k + 1].at;
            const uint8_t t = (uint8_t)((i - a) * 255 / (b - a));
            heat_lut[i] = hdc_app_mix(hdc_app_rgb(stops[k].rgb), hdc_app_rgb(stops[k + 1].rgb), t);
        }
        heat_ready = true;
    }
    return heat_lut[v];
}

static float level_y(const SpecWindow* w, float lv, int y0, int y1) {
    float t = (lv - w->db_min) / (w->db_max - w->db_min);
    if(t < 0) t = 0;
    if(t > 1) t = 1;
    return (float)y1 - t * (float)(y1 - y0);
}

/* Value of the model at panel column px (linear between bins). */
static float sample(const float* v, int px) {
    const float pos = (float)(px - GX0) * (float)SPEC_W / (float)(GX1 - GX0) - 0.5f;
    int i = (int)hd_floorf(pos);
    float f = pos - (float)i;
    if(i < 0) i = 0, f = 0;
    if(i >= SPEC_W - 1) i = SPEC_W - 2, f = 1;
    const float a = v[i], b = v[i + 1];
    if(a <= SPEC_NONE) return b;
    if(b <= SPEC_NONE) return a;
    return a + (b - a) * f;
}

static int col_to_px(int col) {
    return GX0 + (col * (GX1 - GX0) + (GX1 - GX0) / 2) / SPEC_W;
}

static void draw_graph(HdcAppSurface* s, const SpecModel* m, int y0, int y1, bool peak) {
    const uint16_t grid = hdc_app_mix(s->bg, s->text, 28);
    const uint16_t acc = s->accent;
    const uint16_t deep = hdc_app_mix(s->bg, acc, 70);
    const uint16_t line = hdc_app_mix(acc, hdc_app_rgb(0xFFF0DC), 150);
    const uint16_t peak_c = hdc_app_rgb(0x34B8A8);
    const SpecWindow* w = &m->win;
    const bool db = w->db_min < 0.0f;

    /* horizontal grid + labels */
    const float span = w->db_max - w->db_min;
    const int step = span > 60 ? 20 : 10;
    for(int v = (int)hd_ceilf(w->db_min / step) * step; v <= (int)w->db_max; v += step) {
        const int y = (int)(level_y(w, (float)v, y0, y1) + 0.5f);
        hdc_app_fill(s, GX0, y, GX1 - GX0, 1, grid);
        char t[8];
        snprintf(t, sizeof(t), db ? "%d" : "%d%%", v);
        const int tw = hdc_app_text_width(HdcAppFontTiny, t);
        int ty = y - hdc_app_font_ascent(HdcAppFontTiny) / 2 - 2;
        if(ty < y0 - 2) ty = y0 - 2;
        hdc_app_text(s, HdcAppFontTiny, GX0 - 3 - tw, ty, t, s->text_dim, 0);
    }
    for(int i = 0; i <= 4; i++) {
        const int x = GX0 + i * (GX1 - GX0 - 1) / 4;
        hdc_app_fill(s, x, y0, 1, y1 - y0, grid);
    }

    /* nRF24 occupancy (combined view): blue bars from the top */
    if(m->has_overlay) {
        const uint16_t blue = hdc_app_rgb(0x5492EC);
        for(int px = GX0; px < GX1; px++) {
            const int col = (px - GX0) * SPEC_W / (GX1 - GX0);
            const int h = m->overlay[col] * 18 / 100;
            for(int y = 0; y < h; y++) hd_put(s, px, y0 + y, blue, 200);
        }
    }

    /* filled live trace */
    float prev_y = -1;
    for(int px = GX0; px < GX1; px++) {
        const float lv = sample(m->level, px);
        if(lv <= SPEC_NONE) {
            prev_y = -1;
            continue;
        }
        const float fy = level_y(w, lv, y0, y1);
        const int top = (int)hd_ceilf(fy);
        for(int y = top; y < y1; y++) {
            const uint8_t t = (uint8_t)((y - top) * 255 / (y1 - top + 1));
            hd_put(s, px, y, hdc_app_mix(acc, deep, t), (uint8_t)(210 - t / 2));
        }
        if(prev_y >= 0) hd_line(s, (float)px - 1, prev_y, (float)px, fy, line);
        prev_y = fy;
    }

    if(peak) {
        float py = -1;
        for(int px = GX0; px < GX1; px++) {
            const float lv = sample(m->peak, px);
            if(lv <= SPEC_NONE) {
                py = -1;
                continue;
            }
            const float fy = level_y(w, lv, y0, y1);
            if(py >= 0) hd_line(s, (float)px - 1, py, (float)px, fy, peak_c);
            py = fy;
        }
    }
}

static void draw_waterfall(HdcAppSurface* s, const SpecModel* m, int y0, int rows, int row_h) {
    if(rows > (int)m->wf_count) rows = m->wf_count;
    for(int r = 0; r < rows * row_h; r++) {
        const uint8_t* row = m->wf[(m->wf_head + WF_ROWS - r / row_h) % WF_ROWS];
        uint16_t* dst = &s->px[(y0 + r) * s->stride];
        for(int px = GX0; px < GX1; px++) {
            const float pos = (float)(px - GX0) * (float)SPEC_W / (float)(GX1 - GX0) - 0.5f;
            int i = (int)hd_floorf(pos);
            int f = (int)((pos - (float)i) * 256.0f);
            if(i < 0) i = 0, f = 0;
            if(i >= SPEC_W - 1) i = SPEC_W - 2, f = 255;
            dst[px] = hd_heat((uint8_t)((row[i] * (256 - f) + row[i + 1] * f) >> 8));
        }
    }
}

static void draw_freq_axis(HdcAppSurface* s, const SpecModel* m, int y) {
    for(int i = 0; i <= 4; i++) {
        const int col = i * (SPEC_W - 1) / 4;
        char t[16];
        const uint64_t hz = (uint64_t)m->win.f_start_khz * 1000u + (uint64_t)m->win.f_step_hz * col;
        const uint64_t span = (uint64_t)m->win.f_step_hz * SPEC_W;
        if(span >= 20000000u)
            snprintf(t, sizeof(t), "%lu", (unsigned long)((hz + 500000u) / 1000000u));
        else if(span >= 1000000u) {
            const uint32_t c10 = (uint32_t)((hz + 5000u) / 10000u);
            snprintf(t, sizeof(t), "%lu.%02lu", (unsigned long)(c10 / 100), (unsigned long)(c10 % 100));
        } else {
            const uint32_t k = (uint32_t)((hz + 500u) / 1000u);
            snprintf(t, sizeof(t), "%lu.%03lu", (unsigned long)(k / 1000), (unsigned long)(k % 1000));
        }
        const int tw = hdc_app_text_width(HdcAppFontTiny, t);
        int x = GX0 + i * (GX1 - GX0 - 1) / 4 - tw / 2;
        if(x < GX0) x = GX0;
        if(x + tw > GX1) x = GX1 - tw;
        hdc_app_text(s, HdcAppFontTiny, x, y, t, s->text_dim, 0);
    }
}

static void draw_marker(HdcAppSurface* s, const SpecModel* m, int y0, int y1, bool label) {
    const int x = col_to_px(m->marker);
    const uint16_t white = hdc_app_rgb(0xFFFFFF);
    for(int y = y0; y < y1; y += 3) {
        hd_put(s, x, y, white, 230);
        hd_put(s, x, y + 1, white, 230);
    }
    const float lv = m->level[m->marker];
    if(!label || lv <= SPEC_NONE) return;
    const int ty = (int)level_y(&m->win, lv, y0, y1);
    for(int k = 0; k < 4; k++) /* small triangle on the trace */
        hdc_app_fill(s, x - k, ty - 4 - k, 2 * k + 1, 1, white);
    char t[24];
    if(m->win.db_min < 0)
        snprintf(t, sizeof(t), "%d %s", (int)hd_lroundf(lv), m->win.unit);
    else
        snprintf(t, sizeof(t), "%d%s", (int)hd_lroundf(lv), m->win.unit);
    const int tw = hdc_app_text_width(HdcAppFontTiny, t) + 8;
    int bx = x + 6;
    if(bx + tw > GX1) bx = x - 6 - tw;
    int by = ty - 8;
    if(by < y0) by = y0;
    hdc_app_fill_round(s, bx, by, tw, 13, 4, hdc_app_mix(s->panel, s->bg, 60));
    hdc_app_text(s, HdcAppFontTiny, bx + 4, by + 1, t, s->text, 0);
}

bool spectrum_draw_hd(const SpecModel* m, const char* source_name, const char* mode_name) {
    UNUSED(mode_name);
    HdcAppSurface s;
    if(!hdc_app_surface_begin(&s)) return false;
    const uint16_t bg = hdc_app_mix(s.bg, hdc_app_rgb(0x000000), 60);
    hdc_app_fill(&s, 0, 0, s.w, s.h, bg);
    /* Below the firmware's HD status bar the surface is shorter than 170:
     * the graph and waterfall give up the difference, header/footer stay. */
    int dy = 170 - s.h;
    if(dy < 0) dy = 0;
    if(dy > 40) dy = 40;
    const int foot_y = FOOT_Y - dy;

    /* header */
    hdc_app_fill(&s, 0, 0, s.w, HEAD_H, s.panel);
    hdc_app_fill(&s, 0, 0, 3, HEAD_H, s.accent);
    const char* title = m->win.title[0] ? m->win.title : source_name;
    char info[20];
    if(m->source == SourceCombined24 && !m->status[0] && m->sweeps)
        snprintf(info, sizeof(info), "nRF %u%%", m->overlay[m->marker]);
    else
        snprintf(info, sizeof(info), "%s", m->info);
    const int iw = info[0] ? hdc_app_text_width(HdcAppFontMono, info) : 0;
    hdc_app_text(&s, HdcAppFontSmall, 8, 1, title, s.text, s.w - 24 - iw);
    if(info[0]) hdc_app_text(&s, HdcAppFontMono, s.w - 6 - iw, 3, info, s.accent, 0);

    /* footer */
    hdc_app_fill(&s, 0, foot_y, s.w, s.h - foot_y, s.panel);

    if(m->status[0] || m->sweeps == 0) {
        const char* text = m->status[0] ? m->status : "Messe ...";
        const int tw = hdc_app_text_width(HdcAppFontBody, text);
        hdc_app_text(&s, HdcAppFontBody, (s.w - tw) / 2, 70 - dy / 2, text, s.text, s.w - 20);
        if(m->status[0]) {
            hdc_app_text(&s, HdcAppFontSmall, 8, foot_y + 1, "Zurück: Menü", s.text_dim, 0);
        }
        hdc_app_surface_end();
        return true;
    }

    switch(m->mode) {
    case DisplaySpectrum:
    case DisplayPeak:
        draw_graph(&s, m, 25, 136 - dy, m->mode == DisplayPeak);
        draw_freq_axis(&s, m, 138 - dy);
        draw_marker(&s, m, 25, 136 - dy, true);
        break;
    case DisplayWaterfall: {
        const int rows = WF_ROWS - (dy + 1) / 2;
        draw_waterfall(&s, m, 24, rows, 2);
        draw_freq_axis(&s, m, 24 + rows * 2);
        draw_marker(&s, m, 24, 24 + rows * 2, false);
        hdc_app_text(&s, HdcAppFontTiny, 2, 22, "neu", s.text_dim, 0);
        break;
    }
    case DisplaySplit:
    default:
        draw_graph(&s, m, 24, 92 - dy / 2, false);
        draw_freq_axis(&s, m, 94 - dy / 2);
        draw_waterfall(&s, m, 107 - dy / 2, 44 - (dy + 1) / 2, 1);
        draw_marker(&s, m, 24, 151 - dy, true);
        hdc_app_text(&s, HdcAppFontTiny, 4, 105 - dy / 2, "0s", s.text_dim, 0);
        break;
    }

    /* footer: marker frequency + level, view name */
    char freq[16], line[40];
    spectrum_format_freq(freq, sizeof(freq), &m->win, m->marker);
    const float lv = m->level[m->marker];
    if(lv <= SPEC_NONE)
        snprintf(line, sizeof(line), "%s  --", freq);
    else if(m->win.db_min >= 0.0f)
        snprintf(line, sizeof(line), "%s  %d%s", freq, (int)lv, m->win.unit);
    else
        snprintf(line, sizeof(line), "%s  %d %s", freq, (int)hd_lroundf(lv), m->win.unit);
    hdc_app_text(&s, HdcAppFontMono, 8, foot_y + 3, line, s.text, 0);
    const char* mn = hd_mode_names[m->mode];
    const int mw = hdc_app_text_width(HdcAppFontSmall, mn) + 14;
    hdc_app_fill_round(&s, s.w - mw - 4, foot_y + 2, mw, 15, 5, s.accent);
    hdc_app_text(&s, HdcAppFontSmall, s.w - mw + 3, foot_y + 1, mn, s.on_accent, 0);

    hdc_app_surface_end();
    return true;
}
