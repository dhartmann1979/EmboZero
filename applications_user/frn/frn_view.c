/* FRN for Embo Zero: native HD screens in the look of the N8-Client mini view (MiniPoC, 160x128), laid out for the
 * T-Embed's 320x170 panel below the Embo Zero status bar.
 *
 *   header   RX/TX pill, channel, page n/5                 (panel, 20 px)
 *   radio    big call sign, name · city, chips, state + timer, last heard, level meter
 *   lists    heard, stations, messages: one row each, selected row lit
 *   footer   key hints, volume                             (panel, 18 px) */
#include "frn_view.h"

#include <gui/hd_canvas/hdc_app.h>
#include <stdio.h>
#include <string.h>

#define HEAD_H 20
#define FOOT_H 18
#define PAD    8
#define ROW_H  19

#define C_RX   0x34C77Bu
#define C_TX   0xFF5A4Fu
#define C_WAIT 0xF2B33Du
#define C_IDLE 0x5AB4F0u
#define C_TXM  0x5AB4F0u

static const char* page_title[FrnPageCount] = {"FUNK", "ZULETZT GEHÖRT", "IM RAUM", "NACHRICHTEN", "INFO"};

static void text_right(HdcAppSurface* s, HdcAppFont f, int xr, int y, const char* t, uint16_t c) {
    hdc_app_text(s, f, xr - hdc_app_text_width(f, t), y, t, c, 0);
}

static void text_center(HdcAppSurface* s, HdcAppFont f, int cx, int y, const char* t, uint16_t c) {
    hdc_app_text(s, f, cx - hdc_app_text_width(f, t) / 2, y, t, c, 0);
}

static uint16_t kind_color(uint8_t kind) {
    switch(kind) {
    case 1:
        return hdc_app_rgb(C_RX);
    case 2:
        return hdc_app_rgb(C_TX);
    case 3:
        return hdc_app_rgb(C_WAIT);
    case 4:
        return hdc_app_rgb(C_TX);
    default:
        return hdc_app_rgb(C_IDLE);
    }
}

static int pill(HdcAppSurface* s, int x, int y, const char* t, uint16_t bg, uint16_t fg) {
    const int w = hdc_app_text_width(HdcAppFontTiny, t) + 10;
    hdc_app_fill_round(s, x, y, w, 13, 4, bg);
    hdc_app_text(s, HdcAppFontTiny, x + 5, y + 1, t, fg, 0);
    return w;
}

static void draw_header(HdcAppSurface* s, const FrnView* v, uint8_t kind, const char* title, const char* right) {
    hdc_app_fill(s, 0, 0, s->w, HEAD_H, s->panel);
    hdc_app_fill(s, 0, 0, 3, HEAD_H, s->accent);
    int x = 8;
    if(v->page == FrnPageRadio) {
        const uint16_t c = kind_color(kind);
        const int w = hdc_app_text_width(HdcAppFontSmall, v->badge) + 12;
        hdc_app_fill_round(s, x, 3, w, 14, 4, c);
        hdc_app_text(s, HdcAppFontSmall, x + 6, 3, v->badge, hdc_app_rgb(0x101418), 0);
        x += w + 7;
    }
    const int rw = right && right[0] ? hdc_app_text_width(HdcAppFontTiny, right) + 4 : 0;
    hdc_app_text(
        s, v->page == FrnPageRadio ? HdcAppFontSmall : HdcAppFontTiny, x, v->page == FrnPageRadio ? 3 : 5, title,
        v->page == FrnPageRadio ? s->accent : s->text_dim, s->w - PAD - rw - x - 4);
    if(rw) text_right(s, HdcAppFontTiny, s->w - PAD, 5, right, s->text_dim);
}

static void draw_footer(HdcAppSurface* s, const char* left, const char* right) {
    const int fy = s->h - FOOT_H;
    hdc_app_fill(s, 0, fy, s->w, FOOT_H, s->panel);
    const int rw = right && right[0] ? hdc_app_text_width(HdcAppFontSmall, right) : 0;
    if(left && left[0]) hdc_app_text(s, HdcAppFontTiny, 6, fy + 4, left, s->text_dim, s->w - 18 - rw);
    if(rw) hdc_app_text(s, HdcAppFontSmall, s->w - 6 - rw, fy + 2, right, s->accent, 0);
}

/* Segment meter -60..0 dB like the MiniPoC: green, amber from -20, red from -6 (TX: blue). */
static void draw_meter(HdcAppSurface* s, int x, int y, int w, int h, float db, bool tx) {
    static const char* marks[] = {"-60", "-40", "-20", "0"};
    static const int mark_db[] = {-60, -40, -20, 0};
    const int seg = 24, gap = 2;
    const int sw = (w - (seg - 1) * gap) / seg;
    const int lit = db <= -60 ? 0 : (int)((db + 60.f) / 60.f * seg + 0.5f);
    for(int i = 0; i < 4; i++) {
        const int mx = x + (int)((mark_db[i] + 60) / 60.f * (seg * (sw + gap) - gap));
        hdc_app_text(s, HdcAppFontTiny, mx - hdc_app_text_width(HdcAppFontTiny, marks[i]) / 2, y - 11, marks[i],
                     i == 3 ? hdc_app_rgb(C_WAIT) : s->text_dim, 0);
    }
    for(int i = 0; i < seg; i++) {
        const float sdb = -60.f + 60.f * (i + 1) / seg;
        uint32_t rgb = tx ? C_TXM : (sdb > -6 ? C_TX : (sdb > -20 ? C_WAIT : C_RX));
        uint16_t c = hdc_app_rgb(rgb);
        if(i >= lit) c = hdc_app_mix(s->bg, c, 45);
        hdc_app_fill(s, x + i * (sw + gap), y, sw, h, c);
    }
}

static void draw_volume(HdcAppSurface* s, int x, int y, int w, float vol) {
    char t[24];
    snprintf(t, sizeof(t), "Lautstärke %d %%", (int)(vol * 100 + 0.5f));
    hdc_app_text(s, HdcAppFontSmall, x, y - 14, t, s->text, 0);
    hdc_app_fill_round(s, x, y, w, 10, 5, hdc_app_mix(s->bg, s->text, 40));
    const int fw = (int)(w * vol + 0.5f);
    if(fw > 0) hdc_app_fill_round(s, x, y, fw < 10 ? 10 : fw, 10, 5, s->accent);
}

static void draw_radio(HdcAppSurface* s, const FrnView* v) {
    char pg[8];
    snprintf(pg, sizeof(pg), "1/%d", FrnPageCount);
    draw_header(s, v, v->state_kind, v->channel, pg);
    const uint16_t kc = kind_color(v->state_kind);
    int y = HEAD_H + 2;
    hdc_app_text(s, HdcAppFontTitle, PAD, y, v->big, s->text, s->w - 2 * PAD);
    y += 19;
    hdc_app_text(s, HdcAppFontBody, PAD, y, v->sub, s->text_dim, s->w - 2 * PAD);
    y += 16;
    int x = PAD;
    for(int i = 0; i < v->chip_n; i++) {
        const bool hl = i == 1;
        const uint16_t bg = hl ? hdc_app_mix(s->bg, hdc_app_rgb(C_RX), 70) : hdc_app_mix(s->bg, s->accent, 60);
        x += pill(s, x, y, v->chips[i], bg, s->text) + 4;
        if(x > s->w - 40) break;
    }
    y += 16;
    hdc_app_text(s, HdcAppFontSmall, PAD, y, v->state, kc, 160);
    if(v->timer[0]) text_right(s, HdcAppFontMono, s->w - PAD, y, v->timer, s->text);
    y += 12;
    if(v->line2[0]) {
        hdc_app_text(s, HdcAppFontTiny, PAD, y, v->line2, s->text_dim, s->w - 2 * PAD);
    }
    y += 11;
    if(v->last[0]) {
        const int aw = v->last_ago[0] ? hdc_app_text_width(HdcAppFontTiny, v->last_ago) + 6 : 0;
        hdc_app_text(s, HdcAppFontSmall, PAD, y, v->last, s->text, s->w - 2 * PAD - aw);
        if(aw) text_right(s, HdcAppFontTiny, s->w - PAD, y + 2, v->last_ago, s->text_dim);
    }
    const int my = s->h - FOOT_H - 14;
    if(v->show_volume) {
        draw_volume(s, PAD, my, s->w - 2 * PAD, v->volume);
    } else {
        draw_meter(s, PAD + 26, my, s->w - 2 * PAD - 26 - 58, 10, v->level_db, v->level_tx);
        pill(s, PAD, my - 2, v->level_tx ? "MIC" : "dB",
             v->level_tx ? hdc_app_rgb(C_TX) : hdc_app_mix(s->bg, s->accent, 120), s->text);
        char db[12];
        if(v->level_db <= -60)
            snprintf(db, sizeof(db), "--");
        else
            snprintf(db, sizeof(db), "%d dB", (int)(v->level_db - 0.5f));
        text_right(s, HdcAppFontMono, s->w - PAD, my - 1, db, v->level_db > -6 ? hdc_app_rgb(C_TX) : hdc_app_rgb(C_WAIT));
    }
    draw_footer(s, v->hint_left, v->hint_right);
}

int frn_view_rows(const FrnView* v) {
    if(!v->m) return 0;
    switch(v->page) {
    case FrnPageHeard:
        return v->m->heard_count;
    case FrnPageStations:
        return v->m->station_count;
    case FrnPageTexts:
        return v->m->text_count;
    case FrnPageInfo:
        return v->info_n;
    default:
        return 0;
    }
}

static void fmt_dur(char* b, size_t n, uint32_t ms) {
    snprintf(b, n, "%lu:%02lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60));
}

static void fmt_ago(char* b, size_t n, uint32_t ms) {
    const uint32_t s = ms / 1000;
    if(s < 60)
        snprintf(b, n, "%lus", (unsigned long)s);
    else if(s < 3600)
        snprintf(b, n, "%lu min", (unsigned long)(s / 60));
    else
        snprintf(b, n, "%lu h", (unsigned long)(s / 3600));
}

static void draw_row(HdcAppSurface* s, const FrnView* v, int i, int y, bool sel) {
    const FrnModel* m = v->m;
    if(sel) {
        hdc_app_fill_round(s, 4, y, s->w - 14, ROW_H - 1, 4, hdc_app_mix(s->bg, s->accent, 80));
        hdc_app_fill(s, 4, y + 2, 3, ROW_H - 5, s->accent);
    }
    const int tx = 12, right = s->w - 14;
    char a[24], b[24];
    switch(v->page) {
    case FrnPageHeard: {
        const FrnHeard* h = &m->heard[i];
        const bool live = i == 0 && ((m->rx_active && !h->own) || (m->tx == FrnTxOn && h->own));
        const uint16_t mark = h->own ? hdc_app_rgb(C_TX) : hdc_app_rgb(C_RX);
        for(int r = 0; r < 5; r++) {
            const int ry = h->own ? y + 6 + r : y + 10 - r;
            hdc_app_fill(s, tx + 4 - r, ry, 2 * r + 1, 1, mark);
        }
        hdc_app_text(s, HdcAppFontSmall, tx + 14, y + 3, h->callsign, s->text, 92);
        hdc_app_text(s, HdcAppFontTiny, tx + 110, y + 5, h->name[0] ? h->name : h->city, s->text_dim, 80);
        fmt_dur(a, sizeof(a), live ? v->now - h->start : h->dur_ms);
        fmt_ago(b, sizeof(b), v->now - h->start);
        char t[40];
        snprintf(t, sizeof(t), "%s  %s", a, live ? "jetzt" : b);
        text_right(s, HdcAppFontMono, right, y + 3, t, live ? mark : s->text_dim);
        break;
    }
    case FrnPageStations: {
        const FrnStation* st = &m->stations[i];
        const bool talking = m->rx_active && m->rx_index == i + 1;
        static const uint32_t sc[] = {C_RX, C_WAIT, 0x8A8F98};
        hdc_app_fill_round(s, tx, y + 6, 6, 6, 3, talking ? hdc_app_rgb(C_TX) : hdc_app_rgb(sc[st->status % 3]));
        hdc_app_text(s, HdcAppFontSmall, tx + 12, y + 3, st->callsign, st->muted ? s->text_dim : s->text, 90);
        hdc_app_text(s, HdcAppFontTiny, tx + 108, y + 5, st->city[0] ? st->city : st->name, s->text_dim, right - tx - 108 - 30);
        if(st->muted) text_right(s, HdcAppFontTiny, right, y + 5, "stumm", hdc_app_rgb(C_TX));
        else if(strcmp(st->type, "PC Only") != 0) text_right(s, HdcAppFontTiny, right, y + 5, st->type, s->text_dim);
        break;
    }
    case FrnPageTexts: {
        const FrnText* t = &m->texts[i];
        hdc_app_text(s, HdcAppFontSmall, tx, y + 3, t->from, t->priv ? hdc_app_rgb(C_WAIT) : s->accent, 70);
        hdc_app_text(s, HdcAppFontTiny, tx + 76, y + 5, t->text, s->text, right - tx - 76);
        break;
    }
    case FrnPageInfo:
        hdc_app_text(s, HdcAppFontSmall, tx, y + 3, v->info[i][0], s->text_dim, 110);
        text_right(s, HdcAppFontSmall, right, y + 3, v->info[i][1], s->text);
        break;
    default:
        break;
    }
}

static void draw_list(HdcAppSurface* s, const FrnView* v) {
    const int n = frn_view_rows(v);
    char right[16];
    snprintf(right, sizeof(right), "%d/%d", v->page + 1, FrnPageCount);
    char title[40];
    snprintf(title, sizeof(title), "%s", page_title[v->page]);
    if(v->page == FrnPageStations && v->m) snprintf(title, sizeof(title), "IM RAUM · %d", v->m->station_count);
    draw_header(s, v, 0, title, right);
    const int top = HEAD_H + 3, bottom = s->h - FOOT_H - 2;
    const int vis = (bottom - top) / ROW_H;
    if(n == 0) {
        static const char* empty[FrnPageCount] = {"", "Noch niemand gehört", "Nicht verbunden", "Keine Nachrichten", ""};
        text_center(s, HdcAppFontBody, s->w / 2, top + (bottom - top) / 2 - 8, empty[v->page], s->text_dim);
    } else {
        int first = v->sel - vis / 2;
        if(first > n - vis) first = n - vis;
        if(first < 0) first = 0;
        for(int i = 0; i < vis && first + i < n; i++)
            draw_row(s, v, first + i, top + i * ROW_H, v->page != FrnPageInfo && first + i == v->sel);
        if(n > vis) {
            /* scrollbar */
            const int th = bottom - top;
            const int bh = th * vis / n < 10 ? 10 : th * vis / n;
            const int by = top + (th - bh) * first / (n - vis);
            hdc_app_fill(s, s->w - 5, top, 2, th, hdc_app_mix(s->bg, s->text, 30));
            hdc_app_fill(s, s->w - 6, by, 4, bh, s->accent);
        }
    }
    draw_footer(s, "2× OK Menü · Zurück: Seite", v->hint_right);
}

static void draw_pin(HdcAppSurface* s, const FrnView* v) {
    hdc_app_fill(s, 0, 0, s->w, s->h, hdc_app_rgb(0x05070A));
    text_center(s, HdcAppFontSmall, s->w / 2, 14, "PROGRAMMIEREN", s->accent);
    text_center(s, HdcAppFontBody, s->w / 2, 30, "PIN am Rechner eingeben", s->text);
    const int bw = 38, bh = 52, gap = 6, mid = 12;
    const int total = 6 * bw + 4 * gap + mid;
    int x = (s->w - total) / 2;
    for(int i = 0; i < 6 && v->pin[i]; i++) {
        hdc_app_fill_round(s, x, 56, bw, bh, 6, s->accent);
        hdc_app_fill_round(s, x + 2, 58, bw - 4, bh - 4, 5, hdc_app_rgb(0x15202B));
        char d[2] = {v->pin[i], 0};
        text_center(s, HdcAppFontTitle, x + bw / 2, 72, d, s->text);
        x += bw + (i == 2 ? mid + gap : gap);
    }
    text_center(s, HdcAppFontTiny, s->w / 2, 122, "gilt 3 Minuten · Zurück: ausblenden", s->text_dim);
}

static void draw_confirm(HdcAppSurface* s, const FrnView* v) {
    const int x = 16, y = 16, w = s->w - 32, h = s->h - 32;
    hdc_app_fill_round(s, x - 2, y - 2, w + 4, h + 4, 10, s->accent);
    hdc_app_fill_round(s, x, y, w, h, 9, s->panel);
    text_center(s, HdcAppFontTitle, s->w / 2, y + 10, "Gerät programmieren?", s->text);
    char t[96];
    snprintf(t, sizeof(t), "%s möchte die FRN-Daten", v->confirm_who);
    text_center(s, HdcAppFontBody, s->w / 2, y + 38, t, s->text_dim);
    text_center(s, HdcAppFontBody, s->w / 2, y + 54, "über WLAN lesen und schreiben.", s->text_dim);
    const int by = y + h - 30;
    hdc_app_fill_round(s, x + 14, by, 120, 20, 6, hdc_app_rgb(C_RX));
    text_center(s, HdcAppFontSmall, x + 74, by + 3, "OK: Erlauben", hdc_app_rgb(0x101418));
    hdc_app_fill_round(s, x + w - 134, by, 120, 20, 6, hdc_app_mix(s->panel, s->text, 50));
    text_center(s, HdcAppFontSmall, x + w - 74, by + 3, "Zurück: Ablehnen", s->text);
}

static void draw_toast(HdcAppSurface* s, const char* t) {
    const int w = hdc_app_text_width(HdcAppFontSmall, t) + 20;
    const int ww = w > s->w - 16 ? s->w - 16 : w;
    const int x = (s->w - ww) / 2, y = s->h - FOOT_H - 26;
    hdc_app_fill_round(s, x, y, ww, 20, 6, hdc_app_mix(s->panel, s->accent, 110));
    hdc_app_text(s, HdcAppFontSmall, x + 10, y + 3, t, s->text, ww - 20);
}

bool frn_view_draw_hd(const FrnView* v) {
    HdcAppSurface s;
    if(!hdc_app_surface_begin(&s)) return false;
    hdc_app_vgrad(&s, 0, 0, s.w, s.h, s.bg, s.bg2);
    if(v->pin[0]) {
        draw_pin(&s, v);
    } else {
        if(v->page == FrnPageRadio)
            draw_radio(&s, v);
        else
            draw_list(&s, v);
        if(v->confirm)
            draw_confirm(&s, v);
        else if(v->toast[0])
            draw_toast(&s, v->toast);
    }
    hdc_app_surface_end();
    return true;
}
