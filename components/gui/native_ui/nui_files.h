/**
 * @file nui_files.h
 * Native HD file list in the Embo Zero / N8 look: the Archive (file manager)
 * and the file browser dialog of the apps share it.
 *
 * Pure drawing over a NuiSurface, so the PC preview (tools/native_ui/n8_host)
 * renders exactly what the T-Embed shows. The old 128x64 tab bar is gone: the
 * tab name and the current folder go into the HD status bar title
 * (nui_files_title), the tab position is shown as page dots at the bottom.
 */
#pragma once
#include <nui.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NUI_FILES_MAX_ROWS  5
#define NUI_FILES_MAX_MENU  8

typedef enum {
    NuiFilesRowFile,
    NuiFilesRowFolder,
    NuiFilesRowLoading,
    NuiFilesRowBack, /* ".." entry of the file browser dialog */
} NuiFilesRowKind;

typedef struct {
    const char* name;
    NuiFilesRowKind kind;
    const char* badge; /* short type on the document icon ("SUB", "NFC", ...) */
    uint32_t color; /* RGB888 of the app that opens the file, 0 = theme accent */
    const uint8_t* icon; /* optional FAP icon (mono bitmap, icon_w x 10, 0 = 11) */
    uint8_t icon_w;
    bool fav;
} NuiFilesRow;

typedef struct {
    NuiFilesRow rows[NUI_FILES_MAX_ROWS];
    uint8_t row_count; /* rows on screen */
    uint8_t rows_max; /* rows the list scrolls by (MENU_ITEMS) */
    int8_t sel_row; /* -1 = none */
    uint32_t item_cnt;
    uint32_t list_offset;
    size_t scroll; /* marquee step of the selected name */
    bool loading;
    bool empty;
    bool move_fav;
    const char* clip; /* "Copy" / "Cut" or NULL */
    uint8_t tab_count; /* 0/1 = no tab dots and no ‹ › hints (file browser dialog) */
    uint8_t tab_pos;
    const char* empty_text; /* NULL = "No files here" */
    /* context menu */
    bool menu;
    const char* menu_head;
    bool menu_can_switch;
    const char* menu_items[NUI_FILES_MAX_MENU];
    uint8_t menu_count;
    uint8_t menu_idx;
    uint32_t tick; /* for the loading animation */
} NuiFilesScreen;

void nui_files_draw(NuiSurface* s, const NuiTheme* t, const NuiFilesScreen* scr);

/** Status bar title: "Sub-GHz" or "Sub-GHz › Garage" (UTF-8 safe, fits out_len). */
void nui_files_title(char* out, size_t out_len, const char* tab, const char* folder);

#ifdef __cplusplus
}
#endif
