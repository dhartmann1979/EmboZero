#include "widget_element_hd.h"
#include <string.h>

const NuiFont* widget_hd_font(Font font) {
    switch(font) {
    case FontPrimary:
        return &nui_font_title;
    case FontSecondary:
        return &nui_font_body;
    case FontKeyboard:
        return &nui_font_mono;
    case FontBigNumbers:
        return &nui_font_big;
    default:
        return &nui_font_small;
    }
}

void widget_hd_text_aligned(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    Align h,
    Align v,
    const char* text,
    uint16_t c) {
    const int w = nui_text_width(f, text);
    if(h == AlignCenter) x -= w / 2;
    else if(h == AlignRight) x -= w;
    if(v == AlignCenter) y -= f->line_height / 2;
    else if(v == AlignBottom) y -= f->ascent;
    if(x < 0) x = 0;
    nui_text(s, f, x, y, text, c, s->w - x - 2);
}

void widget_hd_multiline_aligned(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    Align h,
    Align v,
    const char* text,
    uint16_t c) {
    int lines = 1;
    for(const char* p = text; *p; p++)
        if(*p == '\n') lines++;
    const int lh = f->line_height;
    if(v == AlignCenter) y -= lines * lh / 2;
    else if(v == AlignBottom) y -= lines * lh;
    char buf[96];
    const char* p = text;
    for(int i = 0; i < lines; i++) {
        const char* e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if(n >= sizeof(buf)) n = sizeof(buf) - 1;
        memcpy(buf, p, n);
        buf[n] = 0;
        widget_hd_text_aligned(s, f, x, y + i * lh, h, AlignTop, buf, c);
        if(!e) break;
        p = e + 1;
    }
}

size_t widget_hd_clean_line(const char* src, char* dst, size_t dst_size, char* marker) {
    size_t i = 0, o = 0;
    *marker = 0;
    while(src[i] && src[i] != '\n') {
        if(src[i] == '\e' && src[i + 1]) {
            if(!*marker) *marker = src[i + 1];
            i += 2;
            continue;
        }
        if(o + 1 < dst_size) dst[o++] = src[i];
        i++;
    }
    dst[o] = 0;
    return i;
}
