/* FRN for Embo Zero: screen contents (filled by the app, drawn by frn_view.c, also on the PC for screenshots). */
#pragma once
#include "frn_client.h"

typedef enum {
    FrnPageRadio,
    FrnPageHeard,
    FrnPageStations,
    FrnPageTexts,
    FrnPageInfo,
    FrnPageCount,
} FrnPage;

#define FRN_INFO_ROWS 20

typedef struct {
    FrnPage page;
    int16_t sel; /* selected row on list pages */
    uint32_t now;

    /* radio page */
    char badge[4]; /* RX · TX · zZz · --- */
    char channel[44]; /* "1 Nachtschicht" */
    char big[40]; /* talker / own call / room */
    char sub[64]; /* name · city / server */
    char chips[4][20];
    uint8_t chip_n;
    char state[40]; /* "Empfang", "SPRICHT", "BEREIT", "VERBINDE …" */
    uint8_t state_kind; /* 0 idle · 1 rx · 2 tx · 3 wait · 4 error */
    char timer[12]; /* "0:13" */
    char line2[64]; /* "2:47 übrig von 3:00" / server detail */
    char last[64]; /* "Zuletzt DM5QRP Sabine" */
    char last_ago[16];
    float level_db; /* -90..0 */
    bool level_tx;
    float volume; /* 0..1 */
    bool show_volume;
    char hint_left[48];
    char hint_right[24];
    char toast[96];

    /* lists (lock held while drawing) */
    const FrnModel* m;

    /* info page */
    char info[FRN_INFO_ROWS][2][40];
    uint8_t info_n;

    /* overlays */
    char pin[8];
    bool confirm;
    char confirm_who[40];
} FrnView;

/** Draw the HD screen; false when no HD surface (mono display). */
bool frn_view_draw_hd(const FrnView* v);

/** Number of rows of the current list page. */
int frn_view_rows(const FrnView* v);
