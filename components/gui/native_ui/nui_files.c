/**
 * @file nui_files.c
 * Native HD file list in the Embo Zero / N8 look (see nui_files.h).
 */
#include <nui_files.h>
#include <nui_app.h>
#include <nui_list.h>
#include <string.h>

#define NUI_FILES_TOP     3
#define NUI_FILES_BOTTOM  16 /* page dots, clipboard and move hints */
#define NUI_FILES_BOTTOM0 3 /* nothing to show at the bottom */
#define NUI_FILES_MARQUEE 2 /* steps the name rests before it starts to slide */

static uint16_t hd_color(const NuiTheme* t, uint32_t rgb) {
    return rgb ? nui_rgb((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb) : t->accent;
}

static const char* utf8_skip(const char* p, size_t n) {
    while(*p && n--) {
        p++;
        while((*p & 0xC0) == 0x80) p++;
    }
    return p;
}

/* Marquee like elements_scrollable_text_line: the selected name slides one
 * character per step until its end is visible, then rests and starts over. */
static const char* hd_marquee(const NuiFont* f, const char* name, int max_w, size_t scroll) {
    if(scroll <= NUI_FILES_MARQUEE || nui_text_width(f, name) <= max_w) return name;
    size_t fit_from = 0; /* first start at which the rest fits */
    for(const char* q = name; *q; q = utf8_skip(q, 1), fit_from++) {
        if(nui_text_width(f, q) <= max_w) break;
    }
    const size_t cycle = fit_from + 2 * NUI_FILES_MARQUEE + 1;
    size_t step = (scroll - NUI_FILES_MARQUEE - 1) % cycle;
    if(step > fit_from) step = fit_from;
    return utf8_skip(name, step);
}

static void hd_chevron(NuiSurface* s, int cx, int cy, uint16_t c) {
    for(int k = 0; k < 4; k++) nui_fill_rect(s, cx + k, cy - 4 + k, 2, 1, c);
    for(int k = 0; k < 4; k++) nui_fill_rect(s, cx + 3 - k, cy + k, 2, 1, c);
}

static void hd_star(NuiSurface* s, int cx, int cy, uint16_t c) {
    nui_sparkle(s, cx, cy, 6, c, 255);
    nui_disc(s, cx, cy, 2.2f, c);
}

static void hd_pill(NuiSurface* s, const NuiTheme* t, int x, int y, const char* label, uint16_t fg) {
    const NuiFont* f = &nui_font_small;
    const int w = nui_text_width(f, label) + 14;
    nui_blend_round_rect(s, x, y, w, 15, 7, t->glass, (uint8_t)(t->glass_a + 20));
    nui_round_rect_outline(s, x, y, w, 15, 7, fg, 150);
    nui_text(s, f, x + 7, y - 1, label, fg, 0);
}

static void hd_row(
    NuiSurface* s,
    const NuiTheme* t,
    const NuiFilesRow* r,
    int y,
    int rh,
    int rw,
    bool sel,
    bool moving,
    size_t scroll) {
    const int dx = moving ? 10 : 0;
    if(sel) nui_select(s, t, 6 + dx, y, rw - dx, rh - 2, 10);
    const int ix = 19 + dx, iy = y + (rh - 2 - 22) / 2;
    const uint16_t tc = hd_color(t, r->color);
    switch(r->kind) {
    case NuiFilesRowFolder:
        nui_icon_folder(
            s, ix, iy + 1, nui_mix(t->bg, sel ? t->accent2 : t->accent, 235), nui_mix(t->bg, t->accent, 120));
        break;
    case NuiFilesRowBack:
        nui_icon_back(s, ix, iy, t->text_dim);
        break;
    case NuiFilesRowLoading:
        nui_ring(s, ix + 11, iy + 11, 6.0f, 2.0f, nui_mix(t->bg, t->text_dim, 160));
        break;
    default:
        if(r->icon) {
            nui_fill_round_rect(s, ix - 1, iy - 1, 24, 24, 6, nui_mix(t->bg, tc, sel ? 90 : 60));
            nui_bitmap_2x(s, ix, iy + 1, r->icon, r->icon_w ? r->icon_w : 11, 10, sel ? t->text : tc);
        } else {
            nui_icon_doc(s, t, ix, iy, r->badge, nui_mix(t->bg, tc, sel ? 245 : 210));
        }
        break;
    }

    const NuiFont* f = &nui_font_body;
    const int tx = ix + 36;
    int right = 6 + rw - 10; /* end of the row content */
    if(r->kind == NuiFilesRowFolder || moving) right -= 14;
    if(r->fav) right -= 18;
    const int maxw = right - tx;
    const char* name = r->name ? r->name : "";
    if(sel) name = hd_marquee(f, name, maxw, scroll);
    const uint16_t fg = r->kind == NuiFilesRowLoading || r->kind == NuiFilesRowBack ? t->text_dim : t->text;
    nui_text(s, f, tx, y + (rh - 2 - f->line_height) / 2, name, fg, maxw);

    const int cy = y + (rh - 2) / 2;
    int ex = 6 + rw - 14;
    if(moving) {
        /* up/down arrows while a favourite is moved */
        for(int k = 0; k < 4; k++) {
            nui_fill_rect(s, ex - k, cy - 6 + k, 2 * k + 1, 1, t->accent2);
            nui_fill_rect(s, ex - k, cy + 6 - k, 2 * k + 1, 1, t->accent2);
        }
        ex -= 16;
    } else if(r->kind == NuiFilesRowFolder) {
        hd_chevron(s, ex - 2, cy, sel ? t->accent2 : t->text_dim);
        ex -= 16;
    }
    if(r->fav) hd_star(s, ex - 2, cy, nui_rgb(250, 200, 70));
}

static void hd_menu(NuiSurface* s, const NuiTheme* t, const NuiFilesScreen* scr) {
    /* dim the list, then a glass card on the right */
    nui_blend_round_rect(s, 0, 0, s->w, s->h, 0, t->bg, 200);
    const NuiFont* f = &nui_font_body;
    const int n = scr->menu_count;
    const int rh = 22, w = 150;
    const int h = 26 + n * rh + 6;
    const int x = s->w - w - 8, y = (s->h - h) / 2 > 4 ? (s->h - h) / 2 : 4;
    nui_fill_round_rect(s, x, y, w, h, 12, nui_mix(t->bg, t->panel, 200));
    nui_glass(s, t, x, y, w, h, 12);
    const char* head = scr->menu_head ? scr->menu_head : "";
    nui_fill_round_rect_hgrad(s, x + 12, y + 8, 3, 10, 1, t->accent2, t->accent);
    nui_text(s, &nui_font_small, x + 20, y + 4, head, t->accent2, 0);
    if(scr->menu_can_switch) {
        /* ‹ › : Left/Right switches between Actions and Manage */
        const char* sw = "\xE2\x80\xB9 \xE2\x80\xBA";
        nui_text(s, &nui_font_small, x + w - 14 - nui_text_width(&nui_font_small, sw), y + 4, sw,
            t->text_dim, 0);
    }
    nui_fill_round_rect_hgrad(s, x + 12, y + 23, w - 24, 1, 0, t->accent, t->bg);
    for(int i = 0; i < n; i++) {
        const int ry = y + 27 + i * rh;
        const bool sel = i == scr->menu_idx;
        if(sel) nui_select(s, t, x + 6, ry, w - 12, rh - 2, 8);
        nui_text(s, f, x + 16, ry + (rh - 2 - f->line_height) / 2, scr->menu_items[i] ? scr->menu_items[i] : "",
            sel ? t->text : nui_mix(t->bg, t->text, 215), w - 30);
    }
}

void nui_files_draw(NuiSurface* s, const NuiTheme* t, const NuiFilesScreen* scr) {
    nui_draw_background(s, t);
    const int rows_max = scr->rows_max ? scr->rows_max : NUI_FILES_MAX_ROWS;
    const bool footer = scr->tab_count > 1 || scr->clip || scr->move_fav;
    const int list_h = s->h - NUI_FILES_TOP - (footer ? NUI_FILES_BOTTOM : NUI_FILES_BOTTOM0);
    int rh = list_h / rows_max;
    if(rh > 34) rh = 34;
    const int top = NUI_FILES_TOP + (list_h - rh * rows_max) / 2;

    if(scr->loading) {
        const int cx = s->w / 2, cy = list_h / 2;
        const uint32_t ph = (scr->tick / 30) % 40;
        nui_ring(s, cx, cy, 18.0f, 3.0f, nui_mix(t->bg, t->accent, 60));
        nui_ring(s, cx, cy, 6.0f + ph * 0.5f, 2.0f, nui_mix(t->bg, t->accent, (uint8_t)(240 - ph * 5)));
        nui_disc(s, cx, cy, 5.0f, t->accent);
    } else if(scr->empty) {
        const int cy = list_h / 2 - 6;
        nui_moon(s, s->w / 2, cy - 8, 13, t->accent2, t->accent);
        const char* e = scr->empty_text ? scr->empty_text : "No files here";
        nui_text(s, &nui_font_body, (s->w - nui_text_width(&nui_font_body, e)) / 2, cy + 14, e, t->text_dim, 0);
    } else {
        const bool scroll = scr->item_cnt > (uint32_t)rows_max;
        const int rw = s->w - 12 - (scroll ? 8 : 0);
        for(int i = 0; i < scr->row_count && i < NUI_FILES_MAX_ROWS; i++) {
            const bool sel = i == scr->sel_row;
            hd_row(s, t, &scr->rows[i], top + i * rh, rh, rw, sel, sel && scr->move_fav, scr->scroll);
        }
        if(scroll) {
            nui_scrollbar(s, t, s->w - 9, top + 1, rows_max * rh - 4, scr->list_offset, (size_t)rows_max,
                scr->item_cnt);
        }
    }

    /* bottom: tab position as page dots, hints left and right */
    if(!footer) {
        if(scr->menu) hd_menu(s, t, scr);
        return;
    }
    const int by = s->h - NUI_FILES_BOTTOM + 4;
    if(scr->tab_count > 1 && !scr->move_fav) nui_page_dots(s, t, s->w / 2, by + 5, scr->tab_count, scr->tab_pos, 1);
    if(scr->move_fav) {
        hd_pill(s, t, 8, by - 1, "\xE2\x86\x91\xE2\x86\x93 Move \xC2\xB7 OK = done", t->accent2);
    } else if(scr->tab_count > 1) {
        nui_text(s, &nui_font_small, 10, by - 2, "\xE2\x80\xB9", t->text_dim, 0);
    }
    if(scr->clip) {
        const int w = nui_text_width(&nui_font_small, scr->clip) + 14;
        hd_pill(s, t, s->w - 8 - w, by - 1, scr->clip, t->accent2);
    } else if(scr->tab_count > 1 && !scr->move_fav) {
        nui_text(s, &nui_font_small, s->w - 16, by - 2, "\xE2\x80\xBA", t->text_dim, 0);
    }

    if(scr->menu) hd_menu(s, t, scr);
}

void nui_files_title(char* out, size_t out_len, const char* tab, const char* folder) {
    if(!out || !out_len) return;
    out[0] = 0;
    size_t n = 0;
    const char* parts[3] = {tab, folder && folder[0] ? " \xE2\x80\xBA " : NULL, folder && folder[0] ? folder : NULL};
    for(int p = 0; p < 3; p++) {
        const char* q = parts[p];
        while(q && *q) {
            /* copy whole UTF-8 characters only */
            size_t cl = 1;
            while((q[cl] & 0xC0) == 0x80) cl++;
            if(n + cl + 1 > out_len) {
                out[n] = 0;
                return;
            }
            memcpy(out + n, q, cl);
            n += cl;
            q += cl;
        }
    }
    out[n] = 0;
}
