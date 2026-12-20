/**
 * @file nui_dialog.c
 * Native HD dialogs (see nui_dialog.h): sharp text in the real fonts, wrapped
 * to the panel instead of the 128x64 layout, and pill buttons.
 */
#include "nui_dialog.h"
#include "nui_list.h"
#include "nui_glyph.h"
#include <string.h>

#define PILL_H 18
#define NUI_LINE_MAX 96

static int text_width_n(const NuiFont* f, const char* s, size_t n) {
    char buf[NUI_LINE_MAX];
    if(n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, s, n);
    buf[n] = 0;
    return nui_text_width(f, buf);
}

int nui_text_wrap(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    int w,
    const char* utf8,
    uint16_t c,
    int max_lines,
    bool center,
    bool draw) {
    if(!utf8 || !*utf8 || w <= 0) return 0;
    int lines = 0;
    const char* p = utf8;
    while(*p && lines < max_lines) {
        /* longest run up to the next newline that fits, broken at a space */
        size_t end = 0, fit = 0, last_space = 0;
        while(p[end] && p[end] != '\n' && end < NUI_LINE_MAX - 1) {
            /* advance one UTF-8 code point */
            size_t n = 1;
            while((p[end + n] & 0xC0) == 0x80) n++;
            if(text_width_n(f, p, end + n) > w) break;
            end += n;
            fit = end;
            if(p[end] == ' ') last_space = end;
        }
        size_t take = fit;
        const bool overflow = p[fit] && p[fit] != '\n';
        if(overflow && last_space > 0) take = last_space;
        if(take == 0) { /* a single glyph wider than w: take it anyway */
            take = 1;
            while((p[take] & 0xC0) == 0x80) take++;
        }
        const bool last = lines == max_lines - 1;
        if(draw) {
            char buf[NUI_LINE_MAX];
            size_t n = take < sizeof(buf) - 1 ? take : sizeof(buf) - 1;
            memcpy(buf, p, n);
            buf[n] = 0;
            /* the last allowed line takes the rest and ends in an ellipsis */
            const char* rest = last ? p : buf;
            const int lw = nui_text_width(f, last ? rest : buf);
            const int tw = lw > w ? w : lw;
            const int tx = center ? x + (w - tw) / 2 : x;
            if(last) {
                char tail[NUI_LINE_MAX];
                size_t m = 0;
                while(rest[m] && rest[m] != '\n' && m < sizeof(tail) - 1) {
                    tail[m] = rest[m];
                    m++;
                }
                tail[m] = 0;
                nui_text(s, f, tx, y + lines * f->line_height, tail, c, w);
            } else {
                nui_text(s, f, tx, y + lines * f->line_height, buf, c, 0);
            }
        }
        lines++;
        p += take;
        while(*p == ' ') p++;
        if(*p == '\n') p++;
    }
    return lines;
}

int nui_pill(NuiSurface* s, const NuiTheme* t, int x, int y, const char* label, int side, bool primary) {
    const NuiFont* f = &nui_font_small;
    const int tw = nui_text_width(f, label);
    const int w = tw + 24;
    if(side > 0) x -= w;
    if(side == 0) x -= w / 2;
    /* N8 pills: primary = accent gradient, others = glass */
    const uint16_t fg = primary ? t->on_accent : t->text;
    const uint16_t mk = primary ? t->on_accent : t->accent2;
    if(primary)
        nui_fill_round_rect_hgrad(s, x, y, w, PILL_H, PILL_H / 2, t->accent, t->accent2);
    else
        nui_glass(s, t, x, y, w, PILL_H, PILL_H / 2);
    const int cy = y + PILL_H / 2;
    if(side < 0) {
        for(int i = 0; i < 4; i++) nui_fill_rect(s, x + 8 + i, cy - i, 1, 2 * i + 1, mk);
        nui_text(s, f, x + 15, y + 2, label, fg, 0);
    } else if(side > 0) {
        for(int i = 0; i < 4; i++) nui_fill_rect(s, x + w - 9 - i, cy - i, 1, 2 * i + 1, mk);
        nui_text(s, f, x + 8, y + 2, label, fg, 0);
    } else {
        nui_fill_round_rect(s, x + 7, cy - 3, 6, 6, 3, mk);
        nui_text(s, f, x + 16, y + 2, label, fg, 0);
    }
    return w;
}

/* Soft accent halo behind a picture. */
static void pic_glow(NuiSurface* s, const NuiTheme* t, int cx, int cy, int r) {
    if(r < 8) return;
    /* three soft steps: reads as a glow, not as rings */
    for(int i = 0; i < 3; i++) {
        const int ri = r - i * r / 5;
        nui_blend_round_rect(s, cx - ri, cy - ri, 2 * ri, 2 * ri, ri, t->accent, t->light ? 12 : 10);
    }
}

#define PIC_SLOT_W 128

void nui_dialog_draw(NuiSurface* s, const NuiTheme* t, NuiDialog* d) {
    nui_draw_background(s, t);
    d->pic_out_x = d->pic_out_y = -1;
    const bool has_buttons = (d->left && *d->left) || (d->center && *d->center) || (d->right && *d->right);
    const int bottom = has_buttons ? s->h - PILL_H - 8 : s->h - 4;
    const bool has_text = (d->header && *d->header) || (d->text && *d->text);

    /* picture: colour sprite (scaled) or an external one of fixed size */
    const bool colour = d->pic_rgb && d->pic_alpha && d->pic_w > 0 && d->pic_h > 0;
    const bool ext = !colour && d->pic_ext_w > 0 && d->pic_ext_h > 0;
    int pw = 0, ph = 0;
    const int slot_w = has_text ? PIC_SLOT_W : s->w - 24;
    const int slot_h = bottom - 8;
    if(colour) {
        pw = d->pic_w;
        ph = d->pic_h;
        if(pw > slot_w) {
            ph = ph * slot_w / pw;
            pw = slot_w;
        }
        if(ph > slot_h) {
            pw = pw * slot_h / ph;
            ph = slot_h;
        }
    } else if(ext && d->pic_ext_w <= (has_text ? PIC_SLOT_W + 24 : s->w - 8) && d->pic_ext_h <= slot_h + 8) {
        pw = d->pic_ext_w;
        ph = d->pic_ext_h;
    }
    const bool pic = pw > 0 && ph > 0;

    int x0 = 14, x1 = s->w - 14;
    if(pic) {
        const int px = has_text ? 12 : (s->w - pw) / 2;
        int py = 4 + (bottom - 4 - ph) / 2;
        if(py < 2) py = 2;
        pic_glow(s, t, px + pw / 2, py + ph / 2, (pw < ph ? pw : ph) / 2 + 8);
        if(colour) {
            nui_sprite_scaled(s, px, py, d->pic_rgb, d->pic_alpha, d->pic_w, d->pic_h, pw, ph);
        } else {
            d->pic_out_x = px;
            d->pic_out_y = py;
        }
        x0 = px + pw + 14;
    }
    const int w = x1 - x0;
    const bool center = d->center_text || !pic;

    if(has_text) {
        const NuiFont* hf = &nui_font_title;
        const NuiFont* bf = &nui_font_body;
        int hl = nui_text_wrap(s, hf, 0, 0, w, d->header, 0, 2, false, false);
        int bl = nui_text_wrap(s, bf, 0, 0, w, d->text, 0, 6, false, false);
        /* shrink the body to the small font when it does not fit */
        const int avail = bottom - 6;
        if(hl * hf->line_height + 4 + bl * bf->line_height > avail) {
            bf = &nui_font_small;
            bl = nui_text_wrap(s, bf, 0, 0, w, d->text, 0, 8, false, false);
        }
        int max_bl = (avail - hl * hf->line_height - (hl ? 4 : 0)) / bf->line_height;
        if(max_bl < 0) max_bl = 0;
        if(bl > max_bl) bl = max_bl;
        const int block = hl * hf->line_height + (hl && bl ? 4 : 0) + bl * bf->line_height;
        int y = 4 + (avail - block) / 2;
        if(y < 4) y = 4;
        if(hl) {
            nui_text_wrap(s, hf, x0, y, w, d->header, t->text, 2, center, true);
            y += hl * hf->line_height + 4;
        }
        if(bl) nui_text_wrap(s, bf, x0, y, w, d->text, t->text_dim, bl, center, true);
    }

    if(has_buttons) {
        const int by = s->h - PILL_H - 4;
        if(d->left && *d->left) nui_pill(s, t, 6, by, d->left, -1, false);
        if(d->center && *d->center) nui_pill(s, t, s->w / 2, by, d->center, 0, true);
        if(d->right && *d->right)
            nui_pill(s, t, s->w - 6, by, d->right, 1, !(d->center && *d->center));
    }
}
