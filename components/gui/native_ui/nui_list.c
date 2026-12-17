#include "nui_list.h"

/* Below the HD status bar the surface is 156 px high: rows get a little
 * tighter so a titled list still shows four entries. */
static int nui_list_row_h(int surface_h) {
    return surface_h >= 170 ? NUI_LIST_ROW_H : NUI_LIST_ROW_H_COMPACT;
}

size_t nui_list_visible_rows(int surface_h, bool has_title) {
    const int h = surface_h - (has_title ? NUI_LIST_HEADER_H : 6);
    const int rows = h / nui_list_row_h(surface_h);
    return rows < 1 ? 1 : (size_t)rows;
}

size_t nui_list_scroll(size_t first, size_t selected, size_t count, size_t visible) {
    if(count <= visible) return 0;
    if(selected < first) first = selected;
    if(selected >= first + visible) first = selected - visible + 1;
    if(first + visible > count) first = count - visible;
    return first;
}

void nui_draw_background(NuiSurface* s, const NuiTheme* t) {
    nui_fill_rect_vgrad(s, 0, 0, s->w, s->h, t->bg, t->bg2);
}

void nui_list_draw(NuiSurface* s, const NuiTheme* t, const NuiList* list) {
    nui_draw_background(s, t);
    int y = 6;
    if(list->title) {
        nui_text(s, &nui_font_small, 12, 5, list->title, t->accent, s->w - 90);
        char pos[16];
        unsigned a = (unsigned)(list->count ? list->selected + 1 : 0), b = (unsigned)list->count;
        /* tiny itoa, no printf on the draw path */
        char* p = pos + sizeof(pos) - 1;
        *p = 0;
        do { *--p = (char)('0' + b % 10); b /= 10; } while(b);
        *--p = '/';
        do { *--p = (char)('0' + a % 10); a /= 10; } while(a);
        const int w = nui_text_width(&nui_font_small, p);
        nui_text(s, &nui_font_small, s->w - 14 - w, 5, p, t->text_dim, 0);
        y = NUI_LIST_HEADER_H;
    }
    const size_t visible = nui_list_visible_rows(s->h, list->title != NULL);
    const int row_h = nui_list_row_h(s->h);
    const int d = row_h < NUI_LIST_ROW_H ? 1 : 0; /* compact rows: content 1-2 px up */
    const int right = s->w - 14; /* room for the scrollbar */
    for(size_t r = 0; r < visible && list->first + r < list->count; r++) {
        const size_t idx = list->first + r;
        const NuiListItem* it = &list->items[idx - list->items_offset];
        const bool sel = idx == list->selected;
        const int ry = y + (int)r * row_h;
        if(it->separator) {
            nui_fill_rect(s, 18, ry + row_h / 2 - 2, right - 30, 1, t->panel);
            continue;
        }
        if(sel) nui_fill_round_rect(s, 6, ry, right - 6, row_h - 4, 12, t->accent);
        const uint16_t fg = sel ? t->on_accent : (it->locked ? t->text_dim : t->text);
        int tx = 18;
        if(it->icon) {
            const NuiIconEntry* e = nui_icon_find(it->icon, 26);
            if(e) {
                nui_icon_draw(s, e, 14, ry + 3 - d, sel, sel ? t->on_accent : t->accent);
                tx = 50;
            }
        }
        int value_w = 0;
        if(it->value && it->value[0]) {
            const bool arrows = sel && list->value_arrows;
            value_w = nui_text_width(&nui_font_body, it->value) + (arrows ? 26 : 0);
            if(value_w > (right - tx) / 2) value_w = (right - tx) / 2;
            int vx = right - 10 - value_w;
            if(arrows) {
                nui_text(s, &nui_font_body, vx, ry + 8 - 2 * d, "\xE2\x80\xB9", fg, 0); /* ‹ */
                nui_text(s, &nui_font_body, vx + 12, ry + 8 - 2 * d, it->value, fg, value_w - 26);
                nui_text(s, &nui_font_body, right - 18, ry + 8 - 2 * d, "\xE2\x80\xBA", fg, 0); /* › */
            } else {
                nui_text(s, &nui_font_body, vx, ry + 8 - 2 * d, it->value, sel ? fg : t->text_dim, value_w);
            }
            value_w += 14;
        } else if(sel) {
            nui_text(s, &nui_font_title, right - 22, ry + 5 - 2 * d, "\xE2\x80\xBA", fg, 0);
            value_w = 24;
        }
        nui_text(s, &nui_font_title, tx, ry + 5 - 2 * d, it->label, fg, right - 10 - tx - value_w);
    }
    /* scrollbar */
    if(list->count > visible) {
        const int track_y = y + 2, track_h = (int)visible * row_h - 8;
        nui_fill_round_rect(s, s->w - 8, track_y, 3, track_h, 1, t->panel);
        int th = track_h * (int)visible / (int)list->count;
        if(th < 10) th = 10;
        const int ty = track_y + (track_h - th) * (int)list->first / (int)(list->count - visible);
        nui_fill_round_rect(s, s->w - 8, ty, 3, th, 1, t->accent);
    }
}
