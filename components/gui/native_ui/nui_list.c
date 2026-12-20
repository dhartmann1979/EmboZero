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

/* Fixed star field (per mille of width/height, size, alpha), like the night
 * sky of the N8schicht logos. Faint enough to sit behind text. */
static const uint16_t nui_stars[][4] = {
    {640, 60, 1, 60}, {880, 40, 0, 45}, {955, 160, 0, 35}, {205, 945, 0, 35}, {760, 950, 0, 30},
};

void nui_draw_background(NuiSurface* s, const NuiTheme* t) {
    nui_fill_rect_vgrad(s, 0, 0, s->w, s->h, t->bg, t->bg2);
    if(t->light) return;
    const uint16_t star = nui_rgb(255, 255, 255);
    for(size_t i = 0; i < sizeof(nui_stars) / sizeof(nui_stars[0]); i++) {
        const int x = s->w * nui_stars[i][0] / 1000, y = s->h * nui_stars[i][1] / 1000;
        nui_sparkle(s, x, y, nui_stars[i][2], star, (uint8_t)nui_stars[i][3]);
    }
}

void nui_draw_header(NuiSurface* s, const NuiTheme* t, const char* title, const char* right) {
    /* accent gradient mark + title, like the N8 portal section headers */
    nui_fill_round_rect_hgrad(s, 10, 7, 4, 12, 2, t->accent2, t->accent);
    if(title) nui_text(s, &nui_font_small, 20, 5, title, t->accent2, s->w - (right ? 90 : 40));
    if(right) {
        const int w = nui_text_width(&nui_font_small, right);
        nui_text(s, &nui_font_small, s->w - 14 - w, 5, right, t->text_dim, 0);
    }
    /* hairline with the accent gradient fading out */
    nui_fill_round_rect_hgrad(s, 10, NUI_LIST_HEADER_H - 4, s->w / 3, 1, 0, t->accent, t->bg);
}

void nui_list_draw(NuiSurface* s, const NuiTheme* t, const NuiList* list) {
    nui_draw_background(s, t);
    int y = 6;
    if(list->title) {
        char pos[16];
        unsigned a = (unsigned)(list->count ? list->selected + 1 : 0), b = (unsigned)list->count;
        /* tiny itoa, no printf on the draw path */
        char* p = pos + sizeof(pos) - 1;
        *p = 0;
        do { *--p = (char)('0' + b % 10); b /= 10; } while(b);
        *--p = '/';
        do { *--p = (char)('0' + a % 10); a /= 10; } while(a);
        nui_draw_header(s, t, list->title, p);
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
            nui_fill_round_rect_hgrad(s, 18, ry + row_h / 2 - 2, right - 30, 1, 0, t->panel, t->bg2);
            continue;
        }
        if(sel) nui_select(s, t, 6, ry, right - 6, row_h - 4, 12);
        const uint16_t fg = it->locked ? t->text_dim : t->text;
        int tx = 18;
        if(it->icon) {
            const NuiIconEntry* e = nui_icon_find(it->icon, 26);
            if(e) {
                nui_icon_draw(s, e, 14, ry + 3 - d, false, sel ? t->accent2 : t->accent);
                tx = 50;
            }
        }
        int value_w = 0;
        if(it->value && it->value[0]) {
            const bool arrows = sel && list->value_arrows;
            value_w = nui_text_width(&nui_font_body, it->value) + (arrows ? 26 : 0);
            if(value_w > (right - tx) / 2) value_w = (right - tx) / 2;
            int vx = right - 10 - value_w;
            if(arrows && it->action) {
                nui_text(s, &nui_font_body, vx + 12, ry + 8 - 2 * d, it->value, t->accent2, value_w - 26);
                nui_text(s, &nui_font_body, right - 18, ry + 8 - 2 * d, "\xE2\x80\xBA", t->accent2, 0); /* › */
            } else if(arrows) {
                nui_text(s, &nui_font_body, vx, ry + 8 - 2 * d, "\xE2\x80\xB9", t->accent2, 0); /* ‹ */
                nui_text(s, &nui_font_body, vx + 12, ry + 8 - 2 * d, it->value, t->accent2, value_w - 26);
                nui_text(s, &nui_font_body, right - 18, ry + 8 - 2 * d, "\xE2\x80\xBA", t->accent2, 0); /* › */
            } else {
                nui_text(s, &nui_font_body, vx, ry + 8 - 2 * d, it->value, sel ? fg : t->text_dim, value_w);
            }
            value_w += 14;
        } else if(sel) {
            nui_text(s, &nui_font_title, right - 22, ry + 5 - 2 * d, "\xE2\x80\xBA", t->accent2, 0);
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
        nui_fill_round_rect(s, s->w - 8, ty, 3, th, 1, t->accent2);
    }
}

void nui_tile(
    NuiSurface* s,
    const NuiTheme* t,
    int x,
    int y,
    int w,
    int h,
    const NuiIconEntry* icon,
    const char* label,
    uint16_t acc,
    bool sel) {
    /* N8 glass tile, tinted with the app's accent; the selected tile glows. */
    nui_glass(s, t, x, y, w, h, 12);
    nui_blend_round_rect(s, x, y, w, h, 12, acc, sel ? 92 : 30);
    if(sel) {
        nui_round_rect_outline(s, x - 1, y - 1, w + 2, h + 2, 13, acc, 255);
        nui_round_rect_outline(s, x, y, w, h, 12, nui_rgb(255, 255, 255), 60);
    }
    if(icon) nui_icon_draw(s, icon, x + (w - icon->size) / 2, y + 8, false, acc);
    const NuiFont* f = &nui_font_small;
    const int lw = nui_text_width(f, label);
    nui_text(s, f, x + (lw < w - 6 ? (w - lw) / 2 : 3), y + h - 21, label, sel ? t->text : t->text_dim, w - 6);
}

void nui_page_dots(NuiSurface* s, const NuiTheme* t, int cx, int y, size_t count, size_t first, size_t visible) {
    for(size_t c = 0; c < count; c++) {
        const int dx = cx - (int)count * 4 + (int)c * 8;
        const bool on = c >= first && c < first + visible;
        if(on)
            nui_fill_round_rect_hgrad(s, dx, y, 5, 4, 2, t->accent, t->accent2);
        else
            nui_fill_round_rect(s, dx, y, 4, 4, 2, nui_mix(t->bg2, t->text_dim, 60));
    }
}
