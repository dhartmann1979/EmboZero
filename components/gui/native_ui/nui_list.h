#pragma once
#include "nui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char* label;
    const char* value; /* optional, right-aligned (variable item lists) */
    const Icon* icon; /* optional mono icon; its colour sprite is drawn if one exists */
    bool locked;
    bool separator; /* thin divider row, never selected */
    bool action; /* value opens a screen on OK: only › after it, no ‹ */
} NuiListItem;

typedef struct {
    const char* title; /* optional header text */
    const NuiListItem* items; /* items[i - items_offset] for the visible rows */
    size_t items_offset;
    size_t count; /* total rows (for the counter and scrollbar) */
    size_t selected;
    size_t first; /* first visible row */
    bool value_arrows; /* show ‹ › around the selected row's value */
} NuiList;

#define NUI_LIST_HEADER_H 24
#define NUI_LIST_ROW_H    36
#define NUI_LIST_ROW_H_COMPACT 33
/** Rows that fit below the header on a surface of the given height. */
size_t nui_list_visible_rows(int surface_h, bool has_title);
/** Keep `selected` visible: returns the new `first`. */
size_t nui_list_scroll(size_t first, size_t selected, size_t count, size_t visible);

void nui_list_draw(NuiSurface* s, const NuiTheme* t, const NuiList* list);
/** Background used by every native screen. */
void nui_draw_background(NuiSurface* s, const NuiTheme* t);
/** N8 glass tile with colour icon and label (tile main menu). */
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
    bool sel);
/** Page dots under a tile grid; dots first..first+visible-1 are lit. */
void nui_page_dots(NuiSurface* s, const NuiTheme* t, int cx, int y, size_t count, size_t first, size_t visible);
/** N8 header: crescent moon, title (accent2), optional right text, accent hairline. */
void nui_draw_header(NuiSurface* s, const NuiTheme* t, const char* title, const char* right);

#ifdef __cplusplus
}
#endif
