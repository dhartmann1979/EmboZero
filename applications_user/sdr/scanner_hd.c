/* SDR app: drawing of the protocol scanner (HD 320x170 and 128x64). */
#include "scanner.h"
#include "spectrum_hd.h"
#include <gui/elements.h>
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------- drawing */

static uint32_t kind_color(uint8_t kind) {
    switch(kind) {
    case KindStatic:
        return 0xF28C28;
    case KindDynamic:
        return 0xE8604C;
    case KindOther:
        return 0x68BE6E;
    default:
        return 0x968C80;
    }
}

static void age_text(char* out, size_t len, uint32_t last) {
    const uint32_t s = (furi_get_tick() - last) / furi_kernel_get_tick_frequency();
    if(s < 600)
        snprintf(out, len, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    else
        snprintf(out, len, "%lum", (unsigned long)(s / 60));
}

static void hz_text(char* out, size_t len, uint32_t hz) {
    snprintf(out, len, "%lu.%02lu", (unsigned long)(hz / 1000000), (unsigned long)(hz / 10000 % 100));
}

static void hd_header(HdcAppSurface* s, const ScanModel* m) {
    hdc_app_fill(s, 0, 0, s->w, 22, s->panel);
    hdc_app_fill(s, 0, 0, 3, 22, s->accent);
    hdc_app_text(s, HdcAppFontSmall, 9, 3, "Protokoll-Scanner", s->text, 0);
    const uint8_t band = scan_hops[m->hop].band;
    for(int i = 0; i < 4; i++) {
        const int x = 160 + i * 39;
        const bool on = i == band;
        hdc_app_fill_round(s, x, 4, 35, 14, 7, on ? s->accent : hdc_app_mix(s->panel, s->text, 30));
        const int tw = hdc_app_text_width(HdcAppFontTiny, scan_band_names[i]);
        hdc_app_text(
            s, HdcAppFontTiny, x + (35 - tw) / 2, 4, scan_band_names[i], on ? s->on_accent : s->text_dim, 0);
    }
}

static void hd_footer(HdcAppSurface* s, const char* left, const char* right) {
    const int fy = s->h - 18;
    hdc_app_fill(s, 0, fy, s->w, 18, s->panel);
    hdc_app_text(s, HdcAppFontSmall, 6, fy + 1, left, s->text_dim, 200);
    const int rw = hdc_app_text_width(HdcAppFontSmall, right);
    hdc_app_text(s, HdcAppFontSmall, s->w - 6 - rw, fy + 1, right, s->accent, 0);
}

static void hd_list(HdcAppSurface* s, const ScanModel* m) {
    const uint16_t bg = hdc_app_mix(s->bg, hdc_app_rgb(0x000000), 50);
    hdc_app_fill(s, 0, 0, s->w, s->h, bg);
    hd_header(s, m);
    if(m->n == 0) {
        const char* t = "Lausche ...";
        hdc_app_text(
            s, HdcAppFontTitle, (s->w - hdc_app_text_width(HdcAppFontTitle, t)) / 2, s->h / 2 - 27, t, s->text, 0);
        char line[40];
        snprintf(
            line,
            sizeof(line),
            "%s MHz %s  %d dBm",
            scan_band_names[scan_hops[m->hop].band],
            scan_hops[m->hop].mod,
            m->rssi);
        hdc_app_text(
            s, HdcAppFontMono, (s->w - hdc_app_text_width(HdcAppFontMono, line)) / 2, s->h / 2 + 1, line, s->text_dim, 0);
        hd_footer(s, m->fixed < 0 ? "Auto-Suche" : "Band fest", "Drehen+Druck: Band");
        return;
    }
    /* five rows; below the status bar (156 px) they are 3 px tighter */
    const int pitch = s->h >= 170 ? 25 : 22, bh = pitch - 2;
    for(int r = 0; r < 5 && m->top + r < m->n; r++) {
        const ScanEntry* e = &m->e[m->top + r];
        const bool sel = m->top + r == m->sel;
        const int y = 25 + r * pitch;
        const uint16_t c = hdc_app_rgb(kind_color(e->kind));
        hdc_app_fill_round(s, 4, y, 312, bh, 6, hdc_app_mix(bg, c, sel ? 60 : 22));
        if(sel) {
            hdc_app_fill(s, 4, y, 312, 1, c);
            hdc_app_fill(s, 4, y + bh - 1, 312, 1, c);
        }
        hdc_app_fill_round(s, 4, y, 4, bh, 2, c);
        hdc_app_text(s, HdcAppFontSmall, 13, y - 1 - (25 - pitch) / 2, e->name, s->text, 140);
        hdc_app_text(s, HdcAppFontTiny, 13, y + bh - 11, e->info, s->text_dim, 172);
        char t[16];
        hz_text(t, sizeof(t), e->hz);
        const int fw = hdc_app_text_width(HdcAppFontMono, t);
        hdc_app_text(s, HdcAppFontMono, 206 - fw, y, t, s->text, 0);
        const char* mod = scan_hops[e->hop].mod;
        hdc_app_text(s, HdcAppFontTiny, 206 - hdc_app_text_width(HdcAppFontTiny, mod), y + bh - 11, mod, s->text_dim, 0);
        const int lv = (e->rssi + 100) / 12;
        for(int k = 0; k < 5; k++)
            hdc_app_fill(
                s, 212 + k * 5, y + bh - 6 - k * 2 - 2, 3, 4 + k * 2, k < lv ? c : hdc_app_mix(bg, s->text, 40));
        const uint8_t conf = scan_confidence(e);
        if(conf)
            snprintf(t, sizeof(t), "%u%%", conf);
        else
            snprintf(t, sizeof(t), "?");
        hdc_app_text(s, HdcAppFontMono, 276 - hdc_app_text_width(HdcAppFontMono, t), y + 4, t, c, 0);
        age_text(t, sizeof(t), e->last);
        hdc_app_text(s, HdcAppFontTiny, 312 - hdc_app_text_width(HdcAppFontTiny, t), y + 6, t, s->text_dim, 0);
    }
    char left[40];
    uint8_t known = 0;
    for(uint8_t i = 0; i < m->n; i++)
        if(m->e[i].kind != KindUnknown) known++;
    snprintf(left, sizeof(left), "Gefunden %u, bekannt %u", m->n, known);
    hd_footer(s, left, "OK: Menü · Lang: Details");
}

static void hd_pulses(HdcAppSurface* s, const ScanEntry* e, int x0, int y0, int w, int h, uint16_t c) {
    hdc_app_fill_round(s, x0, y0, w, h, 6, hdc_app_mix(s->bg, s->text, 18));
    hdc_app_text(s, HdcAppFontTiny, x0 + 6, y0 + 3, "Pulse", s->text_dim, 0);
    if(e->pulse_n < 2) return;
    const int n = e->pulse_n > 24 ? 24 : e->pulse_n;
    uint32_t total = 0;
    for(int i = 0; i < n; i++) total += e->pulses[i];
    const int px0 = x0 + 6, pw = w - 12, hi = y0 + 22, lo = y0 + h - 14;
    float x = (float)px0;
    bool level = e->pulse_level;
    for(int i = 0; i < n; i++) {
        const float nx = x + (float)e->pulses[i] * (float)pw / (float)total;
        const float y = level ? hi : lo;
        hd_line(s, x, y, nx, y, c);
        if(i + 1 < n) hd_line(s, nx, (float)hi, nx, (float)lo, c);
        x = nx;
        level = !level;
    }
}

static void hd_detail(HdcAppSurface* s, const ScanModel* m) {
    const ScanEntry* e = &m->e[m->sel];
    const uint16_t bg = hdc_app_mix(s->bg, hdc_app_rgb(0x000000), 50);
    const uint16_t c = hdc_app_rgb(kind_color(e->kind));
    hdc_app_fill(s, 0, 0, s->w, s->h, bg);
    hdc_app_vgrad(s, 0, 0, s->w, 32, hdc_app_mix(bg, c, 110), bg);
    hdc_app_text(s, HdcAppFontTitle, 10, 5, e->name, s->text, 210);
    char t[24];
    const uint8_t conf = scan_confidence(e);
    if(conf)
        snprintf(t, sizeof(t), "sicher %u %%", conf);
    else
        snprintf(t, sizeof(t), "unbekannt");
    const int tw = hdc_app_text_width(HdcAppFontSmall, t) + 16;
    hdc_app_fill_round(s, s->w - tw - 8, 8, tw, 17, 8, c);
    hdc_app_text(s, HdcAppFontSmall, s->w - tw, 8, t, hdc_app_rgb(0x19120C), 0);

    /* frequency, modulation, level, then the decoder's own lines */
    int y = 38;
    char v[32];
    hz_text(v, sizeof(v), e->hz);
    const size_t vl = strlen(v);
    snprintf(v + vl, sizeof(v) - vl, " MHz");
    hdc_app_text(s, HdcAppFontTiny, 10, y, "Frequenz", s->text_dim, 0);
    hdc_app_text(s, HdcAppFontTiny, 72, y, v, s->text, 0);
    y += 13;
    snprintf(v, sizeof(v), "%s  %d dBm  %ux", scan_hops[e->hop].mod, e->rssi, e->count);
    hdc_app_text(s, HdcAppFontTiny, 10, y, "Empfang", s->text_dim, 0);
    hdc_app_text(s, HdcAppFontTiny, 72, y, v, s->text, 0);
    y += 15;
    const char* p = e->detail;
    if(e->kind != KindUnknown) { /* first line repeats the name */
        const char* nl = strchr(p, '\n');
        p = nl ? nl + 1 : p + strlen(p);
    }
    while(*p && y < s->h - 30) {
        size_t len = strcspn(p, "\n");
        char line[40];
        if(len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        hdc_app_text(s, HdcAppFontTiny, 10, y, line, s->text, 178);
        y += 12;
        p += strcspn(p, "\n");
        if(*p) p++;
    }
    hd_pulses(s, e, 196, 38, 116, s->h - 62, c);

    const bool now = m->toast[0] && furi_get_tick() < m->toast_until;
    hd_footer(s, now ? m->toast : "Zurück: Liste", e->sub ? "Lang OK: Speichern" : "");
}

static void mono_draw(Canvas* canvas, const ScanModel* m) {
    canvas_set_font(canvas, FontSecondary);
    char t[40];
    snprintf(t, sizeof(t), "Scanner %s %s", scan_band_names[scan_hops[m->hop].band], scan_hops[m->hop].mod);
    canvas_draw_str(canvas, 0, 7, t);
    snprintf(t, sizeof(t), "%d", m->rssi);
    canvas_draw_str_aligned(canvas, 127, 0, AlignRight, AlignTop, t);
    if(m->detail && m->n) {
        const ScanEntry* e = &m->e[m->sel];
        elements_multiline_text(canvas, 0, 18, e->detail);
        return;
    }
    if(!m->n) {
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignCenter, "Lausche ...");
        return;
    }
    for(int r = 0; r < 5 && m->top + r < m->n; r++) {
        const ScanEntry* e = &m->e[m->top + r];
        const int y = 18 + r * 10;
        if(m->top + r == m->sel) {
            canvas_draw_box(canvas, 0, y - 8, 128, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        const uint8_t conf = scan_confidence(e);
        snprintf(t, sizeof(t), conf ? "%s %u%%" : "%s ?", e->name, conf);
        canvas_draw_str(canvas, 1, y, t);
        canvas_set_color(canvas, ColorBlack);
    }
}

void scanner_draw(Canvas* canvas, void* model) {
    ScanModel* m = model;
    canvas_clear(canvas);
    HdcAppSurface s;
    if(hdc_app_surface_begin(&s)) {
        if(m->detail && m->n)
            hd_detail(&s, m);
        else
            hd_list(&s, m);
        hdc_app_surface_end();
        return;
    }
    mono_draw(canvas, m);
}

