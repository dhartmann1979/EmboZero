/* SDR app: native HD drawing of the decoder screen (POCSAG, DMR/dPMR, Meshtastic, MeshCore, BLE, nRF24).
 *
 *   header   decoder + frequency, state pill                  (panel, 0..22)
 *   strip    received level over time                          (23..33)
 *   cards    live call per DMR time slot / dPMR (optional)     (36..)
 *   list     decoded messages, newest on top, selected row lit
 *   footer   receiver statistics, key hint                     (panel, last 18 px)
 *
 * Drawn straight into the display backdrop via hdc_app; colours from the app look (accent = Sub-GHz orange). */
#include "decoder_view.h"

#include <gui/hd_canvas/hdc_app.h>
#include <stdio.h>
#include <string.h>

#define HEAD_H 22
#define STRIP_Y 24
#define STRIP_H 10
#define FOOT_H 18
#define PAD 8

/* ------------------------------------------------------------- text helpers */

/* Length of the UTF-8 character starting at p. */
static size_t u8len(const char* p) {
    const unsigned char c = (unsigned char)*p;
    if(c < 0x80) return 1;
    if((c & 0xE0) == 0xC0) return 2;
    if((c & 0xF0) == 0xE0) return 3;
    return 4;
}

/* Next line of `text` that fits `width` with font f; returns bytes consumed (0 at the end). */
static size_t wrap_hd(HdcAppFont f, const char* text, int width, char* line, size_t cap) {
    size_t skip = 0;
    while(text[skip] == ' ' || text[skip] == '\n') {
        if(text[skip] == '\n' && skip > 0) break;
        skip++;
    }
    const char* start = text + skip;
    if(!*start) return 0;
    size_t n = 0, last_space = 0;
    while(start[n] && start[n] != '\n') {
        const size_t cl = u8len(start + n);
        if(n + cl + 1 >= cap) break;
        memcpy(line + n, start + n, cl);
        line[n + cl] = '\0';
        if(hdc_app_text_width(f, line) > width) {
            line[n] = '\0';
            break;
        }
        if(start[n] == ' ') last_space = n;
        n += cl;
    }
    line[n] = '\0';
    size_t used = n;
    if(start[n] && start[n] != '\n' && last_space > 0) {
        line[last_space] = '\0';
        used = last_space + 1;
    }
    if(used == 0) {
        const size_t cl = u8len(start);
        memcpy(line, start, cl);
        line[cl] = '\0';
        used = cl;
    }
    if(start[used] == '\n') used++;
    return skip + used;
}

static const DecMessage* msg_at(const DecModel* m, uint8_t i) {
    return &m->msg[(m->msg_head + DEC_MSGS - i) % DEC_MSGS];
}

static void text_center(HdcAppSurface* s, HdcAppFont f, int cx, int y, const char* t, uint16_t c) {
    hdc_app_text(s, f, cx - hdc_app_text_width(f, t) / 2, y, t, c, 0);
}

/* ---------------------------------------------------------------- pieces */

static void draw_header(HdcAppSurface* s, const char* title, const char* info) {
    hdc_app_fill(s, 0, 0, s->w, HEAD_H, s->panel);
    hdc_app_fill(s, 0, 0, 3, HEAD_H, s->accent);
    int iw = 0;
    if(info && info[0]) {
        iw = hdc_app_text_width(HdcAppFontTiny, info) + 14;
        const int x = s->w - PAD - iw;
        hdc_app_fill_round(s, x, 4, iw, 14, 7, hdc_app_mix(s->panel, s->accent, 90));
        hdc_app_text(s, HdcAppFontTiny, x + 7, 4, info, s->text, 0);
    }
    hdc_app_text(s, HdcAppFontSmall, 9, 3, title, s->text, s->w - 9 - PAD - iw - 8);
}

static void draw_strip(HdcAppSurface* s, const DecModel* m) {
    const int x0 = PAD, x1 = s->w - PAD;
    const uint16_t base = hdc_app_mix(s->bg, s->text, 18);
    hdc_app_fill(s, x0, STRIP_Y + STRIP_H, x1 - x0, 1, base);
    if(!m->hist_valid) return;
    const int n = x1 - x0;
    for(int px = 0; px < n; px++) {
        /* oldest at the left, newest at the right */
        const int i = px * DEC_HIST / n;
        const uint8_t v = m->hist[(m->hist_head + 1 + i) % DEC_HIST];
        const int h = (v * STRIP_H + 50) / 100;
        if(h <= 0) continue;
        const uint8_t a = (uint8_t)(70 + v * 185 / 100);
        hdc_app_fill(s, x0 + px, STRIP_Y + STRIP_H - h, 1, h, hdc_app_mix(s->bg, s->accent, a));
    }
}

static void draw_footer(HdcAppSurface* s, const char* left, const char* right) {
    const int fy = s->h - FOOT_H;
    hdc_app_fill(s, 0, fy, s->w, FOOT_H, s->panel);
    const int rw = right && right[0] ? hdc_app_text_width(HdcAppFontSmall, right) : 0;
    if(left && left[0]) hdc_app_text(s, HdcAppFontTiny, 6, fy + 3, left, s->text_dim, s->w - 18 - rw);
    if(rw) hdc_app_text(s, HdcAppFontSmall, s->w - 6 - rw, fy + 1, right, s->accent, 0);
}

static int card_count(const DecModel* m) {
    int n = 0;
    for(int i = 0; i < DEC_CARDS; i++)
        if(m->card[i].used) n++;
    return n;
}

static void draw_card(HdcAppSurface* s, const DecCard* c, int x, int y, int w, int h) {
    const uint16_t face = c->live ? hdc_app_mix(s->bg, s->accent, 46) : hdc_app_mix(s->bg, s->text, 14);
    hdc_app_fill_round(s, x, y, w, h, 6, face);
    if(c->live) hdc_app_fill_round(s, x, y, 4, h, 2, s->accent);
    /* label pill + state */
    const int lw = hdc_app_text_width(HdcAppFontTiny, c->label) + 12;
    hdc_app_fill_round(s, x + 8, y + 5, lw, 13, 6, c->live ? s->accent : hdc_app_mix(s->bg, s->text, 40));
    hdc_app_text(s, HdcAppFontTiny, x + 14, y + 5, c->label, c->live ? s->on_accent : s->text, 0);
    const int fw = c->flag[0] ? hdc_app_text_width(HdcAppFontTiny, c->flag) + 12 : 0;
    /* who is talking, next to the slot label */
    hdc_app_text(
        s, HdcAppFontMono, x + 8 + lw + 6, y + 5, c->line1, c->live ? s->text : s->text_dim, w - lw - 30 - (fw ? fw + 4 : 0));
    if(c->flag[0]) {
        const uint16_t fc = c->flag[0] == 'N' ? hdc_app_rgb(0xE8604C) : hdc_app_rgb(0xE0B640);
        hdc_app_fill_round(s, x + w - 8 - fw, y + 5, fw, 13, 6, fc);
        hdc_app_text(s, HdcAppFontTiny, x + w - 8 - fw + 6, y + 5, c->flag, hdc_app_rgb(0x14110F), 0);
    }
    const int tx = x + 10, tw = w - 18;
    int ty = y + 20;
    hdc_app_text(s, HdcAppFontTitle, tx, ty, c->head[0] ? c->head : "-", c->live ? s->text : s->text_dim, tw);
    ty += hdc_app_font_height(HdcAppFontTitle) + 1;
    if(ty + hdc_app_font_height(HdcAppFontTiny) <= y + h) {
        hdc_app_text(s, HdcAppFontTiny, tx, ty, c->line2, s->text_dim, tw);
    }
}

/* List rows from y0 to y1. Compact = one line per message. */
static void draw_list(HdcAppSurface* s, const DecModel* m, int y0, int y1, bool compact) {
    const int x = PAD, w = s->w - 2 * PAD - 6;
    const int meta_h = hdc_app_font_height(HdcAppFontSmall);
    const int text_h = hdc_app_font_height(HdcAppFontSmall);
    int y = y0;
    for(uint8_t i = m->scroll; i < m->msg_count && y < y1; i++) {
        const DecMessage* msg = msg_at(m, i);
        const bool sel = i == m->scroll;
        /* rows: meta, then up to two text lines (compact: meta and text on one line) */
        int lines = 0;
        const char* p = msg->text;
        char tl[2][DEC_TEXT_LEN];
        if(!compact) {
            for(int k = 0; k < 2; k++) {
                const size_t u = wrap_hd(HdcAppFontSmall, p, w - 12, tl[k], sizeof(tl[k]));
                if(!u) break;
                p += u;
                lines++;
            }
            if(lines == 2 && *p) {
                size_t l = strlen(tl[1]);
                while(l > 0 && hdc_app_text_width(HdcAppFontSmall, tl[1]) + hdc_app_text_width(HdcAppFontSmall, " ...") > w - 12) {
                    do {
                        l--;
                    } while(l > 0 && ((unsigned char)tl[1][l] & 0xC0) == 0x80);
                    tl[1][l] = '\0';
                }
                strcat(tl[1], " ...");
            }
        }
        const int row_h = compact ? meta_h + 4 : meta_h + lines * text_h + 6;
        const int bottom = y + row_h > y1 ? y1 : y + row_h;
        if(sel) {
            hdc_app_fill_round(s, x - 2, y, w + 4, bottom - y, 5, hdc_app_mix(s->bg, s->accent, 40));
            hdc_app_fill_round(s, x - 2, y, 3, bottom - y, 1, s->accent);
        }
        if(compact) {
            const int mw = hdc_app_text(s, HdcAppFontSmall, x + 6, y + 2, msg->meta, sel ? s->text : s->accent, w / 2);
            hdc_app_text(s, HdcAppFontSmall, x + 6 + mw + 8, y + 2, msg->text, s->text_dim, w - mw - 20);
        } else {
            hdc_app_text(s, HdcAppFontSmall, x + 6, y + 2, msg->meta, sel ? s->accent : hdc_app_mix(s->accent, s->text, 90), w - 12);
            for(int k = 0; k < lines && y + 2 + meta_h + k * text_h + text_h <= y1 + 2; k++) {
                hdc_app_text(s, HdcAppFontSmall, x + 12, y + 2 + meta_h + k * text_h, tl[k], sel ? s->text : s->text_dim, w - 12);
            }
        }
        y += row_h + 2;
    }
    /* scroll position */
    if(m->msg_count > 1) {
        const int sx = s->w - PAD + 2, sh = y1 - y0;
        hdc_app_fill_round(s, sx, y0, 3, sh, 1, hdc_app_mix(s->bg, s->text, 24));
        const int kh = sh / m->msg_count > 8 ? sh / m->msg_count : 8;
        const int ky = y0 + (sh - kh) * m->scroll / (m->msg_count - 1);
        hdc_app_fill_round(s, sx, ky, 3, kh, 1, s->accent);
    }
}

static void draw_empty(HdcAppSurface* s, const DecModel* m, int y0, int y1) {
    const char* hint = m->status[0] ? m->status : (m->hint[0] ? m->hint : "Warte auf Daten ...");
    /* first line big, the rest small */
    char first[48];
    size_t n = 0;
    while(hint[n] && hint[n] != '\n' && n + 1 < sizeof(first)) {
        first[n] = hint[n];
        n++;
    }
    first[n] = '\0';
    const char* rest = hint[n] == '\n' ? hint + n + 1 : "";
    const int cy = (y0 + y1) / 2;
    /* listening rings around a dot */
    const int rx = s->w / 2, ry = cy - 24;
    static const uint8_t ring_a[3] = {26, 46, 70};
    for(int r = 0; r < 3; r++) {
        const int d = 34 - r * 10;
        hdc_app_fill_round(s, rx - d / 2, ry - d / 2, d, d, d / 2, hdc_app_mix(s->bg, s->accent, ring_a[r]));
    }
    hdc_app_fill_round(s, rx - 4, ry - 4, 8, 8, 4, s->accent);
    text_center(s, HdcAppFontBody, s->w / 2, cy - 8, first, s->text);
    char line[64];
    int y = cy + 10;
    const char* p = rest;
    while(*p && y < y1 - 10) {
        const size_t u = wrap_hd(HdcAppFontSmall, p, s->w - 40, line, sizeof(line));
        if(!u) break;
        p += u;
        text_center(s, HdcAppFontSmall, s->w / 2, y, line, s->text_dim);
        y += hdc_app_font_height(HdcAppFontSmall);
    }
}

static void draw_detail(HdcAppSurface* s, DecModel* m) {
    const DecMessage* msg = msg_at(m, m->scroll);
    draw_header(s, msg->meta, "Details");
    const int y0 = HEAD_H + 6, y1 = s->h - FOOT_H - 4;
    const int lh = hdc_app_font_height(HdcAppFontBody);
    const int visible = (y1 - y0) / lh;
    char line[DEC_TEXT_LEN];
    /* count lines first to clamp the scroll position */
    int total = 0;
    const char* p = msg->text;
    while(*p) {
        const size_t u = wrap_hd(HdcAppFontBody, p, s->w - 2 * PAD - 10, line, sizeof(line));
        if(!u) break;
        p += u;
        total++;
    }
    if(m->detail_line > 0 && m->detail_line + visible > total) {
        m->detail_line = (uint8_t)(total > visible ? total - visible : 0);
    }
    p = msg->text;
    int idx = 0, y = y0;
    while(*p && y + lh <= y1 + 2) {
        const size_t u = wrap_hd(HdcAppFontBody, p, s->w - 2 * PAD - 10, line, sizeof(line));
        if(!u) break;
        p += u;
        if(idx++ < m->detail_line) continue;
        hdc_app_text(s, HdcAppFontBody, PAD + 2, y, line, s->text, 0);
        y += lh;
    }
    if(total > visible) {
        const int sx = s->w - PAD + 2, sh = y1 - y0;
        hdc_app_fill_round(s, sx, y0, 3, sh, 1, hdc_app_mix(s->bg, s->text, 24));
        const int kh = sh * visible / total;
        const int ky = y0 + (sh - kh) * m->detail_line / (total - visible);
        hdc_app_fill_round(s, sx, ky, 3, kh, 1, s->accent);
    }
    draw_footer(s, "Drehen: scrollen", "Zurück: Liste");
}

bool decoder_draw_hd(DecModel* m) {
    HdcAppSurface s;
    if(!hdc_app_surface_begin(&s)) return false;
    hdc_app_vgrad(&s, 0, 0, s.w, s.h, s.bg, s.bg2);

    if(m->detail && m->msg_count > 0) {
        draw_detail(&s, m);
        hdc_app_surface_end();
        return true;
    }

    draw_header(&s, m->title, m->info);
    draw_strip(&s, m);
    int y = STRIP_Y + STRIP_H + 4;
    const int y1 = s.h - FOOT_H - 3;

    const int cards = card_count(m);
    if(cards) {
        const int ch = 58;
        const int gap = 6;
        const int cw = cards == 1 ? s.w - 2 * PAD : (s.w - 2 * PAD - gap) / 2;
        int k = 0;
        for(int i = 0; i < DEC_CARDS; i++) {
            if(!m->card[i].used) continue;
            draw_card(&s, &m->card[i], PAD + k * (cw + gap), y, cw, ch);
            k++;
        }
        y += ch + 5;
    }

    if(m->status[0] || m->msg_count == 0) {
        if(cards) {
            const char* t = m->status[0] ? m->status : "Noch keine Rufe";
            text_center(&s, HdcAppFontSmall, s.w / 2, y + (y1 - y) / 2 - 7, t, s.text_dim);
        } else {
            draw_empty(&s, m, y, y1);
        }
    } else {
        draw_list(&s, m, y, y1, cards > 0);
    }

    draw_footer(&s, m->stats, m->keys[0] ? m->keys : "OK: Menü");
    hdc_app_surface_end();
    return true;
}
