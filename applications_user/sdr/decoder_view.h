/* Decoder screen of the SDR app (OpenWebRX-style: signal strip on top,
 * decoded messages below, newest first).
 *
 *   +------------------------------------------+
 *   | POCSAG 439.9875           1200Bd  12 Msg |  header
 *   | ..::||||:...........::|||:.............. |  level history (10 px)
 *   | 23:41 RIC 208 D  Alpha                   |  meta line
 *   |   Einsatz: Brand Kueche Hauptstr. 12      |  text (wrapped)
 *   | 23:40 RIC 1234567 A                      |
 *   +------------------------------------------+
 *
 * Controls: turn / Up-Down = scroll, press / OK = OK menu (settings), long press = list <-> detail,
 * Left-Right = handled by the decoder (preset, baud rate ...). */
#pragma once

#include <furi.h>
#include <gui/view.h>
#include <input/input.h>

#define DEC_MSGS      24
#define DEC_META_LEN  32
#define DEC_TEXT_LEN  168
#define DEC_HIST      128

typedef struct {
    char meta[DEC_META_LEN];
    char text[DEC_TEXT_LEN];
} DecMessage;

/* Live cards above the list (HD screen): one per DMR time slot / dPMR call. */
#define DEC_CARDS 2
typedef struct {
    bool used;
    bool live; /* call running */
    char label[8]; /* "TS1" */
    char head[24]; /* "TG 262" */
    char line1[32]; /* "ID 2621234" */
    char line2[40]; /* "CC1  12 s  BER 0.4 %" */
    char flag[12]; /* "NOTRUF", "verschl." */
} DecCard;

typedef struct {
    char title[24]; /* left of the header */
    char info[24]; /* right of the header */
    char status[64]; /* shown instead of the list when set */
    char hint[80]; /* shown while the list is empty */
    /* level history, newest at hist[(hist_head)]; 0..100 */
    uint8_t hist[DEC_HIST];
    uint8_t hist_head;
    bool hist_valid;
    DecMessage msg[DEC_MSGS]; /* ring, newest at msg_head */
    uint8_t msg_head;
    uint8_t msg_count;
    uint32_t msg_total;
    uint8_t scroll; /* index of the first message shown, 0 = newest */
    bool detail;
    uint8_t detail_line;
    DecCard card[DEC_CARDS];
    char stats[48]; /* footer, left (receiver statistics) */
    char keys[32]; /* footer, right (key hint) */
} DecModel;

typedef void (*DecKeyCallback)(void* ctx, InputKey key, InputType type);
/* Called when the screen is left (stop the worker there). */
typedef void (*DecExitCallback)(void* ctx);
/* Short OK in the list: the app opens its OK menu. Long OK shows the whole message. */
typedef void (*DecOkCallback)(void* ctx);

View* decoder_view_alloc(void);
void decoder_view_free(View* view);
void decoder_view_reset(View* view, const char* title, const char* hint);
void decoder_view_set_key_callback(View* view, DecKeyCallback cb, void* ctx);
void decoder_view_set_exit_callback(View* view, DecExitCallback cb, void* ctx);

/* Thread-safe updates (model is locking). */
void decoder_view_set_info(View* view, const char* info);
void decoder_view_set_title(View* view, const char* title);
void decoder_view_set_status(View* view, const char* status);
void decoder_view_push_level(View* view, uint8_t level);
/* Returns the message's serial number for decoder_view_update (live entries, e.g. a running DMR call). */
uint32_t decoder_view_add(View* view, const char* meta, const char* text);
void decoder_view_update(View* view, uint32_t serial, const char* meta, const char* text);
void decoder_view_set_ok_callback(View* view, DecOkCallback cb, void* ctx);
void decoder_view_set_card(View* view, uint8_t index, const DecCard* card);
void decoder_view_set_stats(View* view, const char* stats);
void decoder_view_set_keys(View* view, const char* keys);

/* Native HD drawing (decoder_hd.c); false on mono screens. */
bool decoder_draw_hd(DecModel* m);
