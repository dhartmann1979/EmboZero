/**
 * @file widget_element_hd.h
 * Native HD drawing for widget elements: maps the 128x64 layout onto the
 * 320x156 surface (same geometry as the HD canvas) and draws text in the
 * real fonts instead of scaled pixel fonts.
 */
#pragma once
#include "widget_element_i.h"
#include <nui_dialog.h>

#define WH_X(x) (4 + ((int)(x) * 39) / 16)
#define WH_Y(y) (((int)(y) * 39) / 16)

const NuiFont* widget_hd_font(Font font);
/** canvas_draw_str_aligned() semantics on the HD surface. */
void widget_hd_text_aligned(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    Align h,
    Align v,
    const char* text,
    uint16_t c);
/** elements_multiline_text_aligned() semantics on the HD surface. */
void widget_hd_multiline_aligned(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    Align h,
    Align v,
    const char* text,
    uint16_t c);
/** Copy one line of text without \e control pairs; reports bold/mono/centre markers. */
size_t widget_hd_clean_line(const char* src, char* dst, size_t dst_size, char* marker);
