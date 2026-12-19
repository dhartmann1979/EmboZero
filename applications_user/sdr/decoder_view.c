/* Decoder screen, see decoder_view.h. */
#include "decoder_view.h"

#include <gui/canvas.h>
#include <gui/elements.h>
#include <input/input.h>
#include <string.h>

#define HEADER_H  8
#define STRIP_Y   9
#define STRIP_H   9
#define LIST_Y    20
#define LINE_H    8
#define SCREEN_W  128
#define SCREEN_H  64
#define TEXT_X    3

typedef struct {
    View* view;
    DecKeyCallback cb;
    void* cb_ctx;
    DecExitCallback exit_cb;
    void* exit_ctx;
    DecOkCallback ok_cb;
    void* ok_ctx;
} DecHolder;

/* One decoder screen per app (view_get_context is not exported to apps). */
static DecHolder* holder;

static void decoder_exit(void* context) {
    DecHolder* h = context;
    if(h->exit_cb) h->exit_cb(h->exit_ctx);
}

/* ------------------------------------------------------------- wrapping */

/* Copies the next line of `text` that fits `width` pixels into line and
 * returns the number of characters consumed, leading spaces included
 * (0 at the end of the text). */
static size_t wrap_next(Canvas* canvas, const char* text, int width, char* line, size_t cap) {
    size_t skip = 0;
    while(text[skip] == ' ') skip++;
    const char* start = text + skip;
    if(!*start) return 0;
    size_t n = 0, last_space = 0;
    while(start[n] && n + 1 < cap) {
        line[n] = start[n];
        line[n + 1] = '\0';
        if(canvas_string_width(canvas, line) > width) {
            line[n] = '\0';
            break;
        }
        if(start[n] == ' ') last_space = n;
        n++;
    }
    size_t used = n;
    if(start[n] && last_space > 0) {
        /* cut inside a word: break at the last space */
        line[last_space] = '\0';
        used = last_space + 1;
    }
    if(used == 0) {
        /* a single glyph wider than the line: take it anyway */
        line[0] = start[0];
        line[1] = '\0';
        used = 1;
    }
    return skip + used;
}

/* Lines a message needs at the given width (meta line included). */
static int wrap_count(Canvas* canvas, const char* text, int width) {
    char line[DEC_TEXT_LEN];
    int lines = 0;
    const char* p = text;
    while(*p) {
        while(*p == ' ') p++;
        if(!*p) break;
        size_t used = wrap_next(canvas, p, width, line, sizeof(line));
        if(!used) break;
        p += used;
        lines++;
    }
    return lines;
}

/* ---------------------------------------------------------------- drawing */

static const DecMessage* msg_at(const DecModel* m, uint8_t i) {
    return &m->msg[(m->msg_head + DEC_MSGS - i) % DEC_MSGS];
}

static void draw_strip(Canvas* canvas, const DecModel* m) {
    canvas_draw_line(canvas, 0, STRIP_Y + STRIP_H, SCREEN_W - 1, STRIP_Y + STRIP_H);
    if(!m->hist_valid) return;
    for(int x = 0; x < DEC_HIST; x++) {
        /* oldest at the left, newest at the right */
        const uint8_t v = m->hist[(m->hist_head + 1 + x) % DEC_HIST];
        const int h = (v * STRIP_H + 50) / 100;
        if(h > 0) {
            canvas_draw_line(
                canvas, x, STRIP_Y + STRIP_H - 1, x, STRIP_Y + STRIP_H - h);
        }
    }
}

static void draw_list(Canvas* canvas, DecModel* m) {
    const int width = SCREEN_W - TEXT_X - 4;
    int y = LIST_Y + LINE_H - 1;
    char line[DEC_TEXT_LEN];
    for(uint8_t i = m->scroll; i < m->msg_count && y <= SCREEN_H; i++) {
        const DecMessage* msg = msg_at(m, i);
        /* meta line, inverted bar for the selected (topmost) message */
        if(i == m->scroll) {
            canvas_draw_box(canvas, 0, y - LINE_H + 1, SCREEN_W - 3, LINE_H);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 1, y, msg->meta);
        canvas_set_color(canvas, ColorBlack);
        y += LINE_H;
        const char* p = msg->text;
        int lines = 0;
        while(*p && y <= SCREEN_H + LINE_H - 2 && lines < 3) {
            size_t used = wrap_next(canvas, p, width, line, sizeof(line));
            if(!used) break;
            p += used;
            while(*p == ' ') p++;
            if(lines == 2 && *p) {
                /* more text: show "..." and leave the rest to the detail view */
                size_t l = strlen(line);
                if(l > 3) memcpy(line + l - 3, "...", 4);
            }
            canvas_draw_str(canvas, TEXT_X, y, line);
            y += LINE_H;
            lines++;
        }
    }
    elements_scrollbar_pos(canvas, SCREEN_W - 1, LIST_Y, SCREEN_H - LIST_Y, m->scroll, m->msg_count);
}

static void draw_detail(Canvas* canvas, DecModel* m) {
    const DecMessage* msg = msg_at(m, m->scroll);
    const int width = SCREEN_W - 6;
    char line[DEC_TEXT_LEN];
    canvas_draw_box(canvas, 0, 0, SCREEN_W, HEADER_H + 1);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, 1, 7, msg->meta);
    canvas_set_color(canvas, ColorBlack);

    const int total = wrap_count(canvas, msg->text, width);
    const int visible = (SCREEN_H - HEADER_H - 2) / LINE_H;
    if(m->detail_line > 0 && m->detail_line + visible > total) {
        m->detail_line = total > visible ? total - visible : 0;
    }
    const char* p = msg->text;
    int idx = 0, y = HEADER_H + LINE_H + 1;
    while(*p && y <= SCREEN_H) {
        size_t used = wrap_next(canvas, p, width, line, sizeof(line));
        if(!used) break;
        p += used;
        while(*p == ' ') p++;
        if(idx++ < m->detail_line) continue;
        canvas_draw_str(canvas, 1, y, line);
        y += LINE_H;
    }
    if(total > visible) {
        elements_scrollbar_pos(
            canvas, SCREEN_W - 1, HEADER_H + 2, SCREEN_H - HEADER_H - 2, m->detail_line,
            total - visible + 1);
    }
}

static void decoder_draw(Canvas* canvas, void* model) {
    DecModel* m = model;
    canvas_clear(canvas);
    if(decoder_draw_hd(m)) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    if(m->detail && m->msg_count > 0) {
        draw_detail(canvas, m);
        return;
    }

    canvas_draw_str(canvas, 0, 7, m->title);
    if(m->info[0]) canvas_draw_str_aligned(canvas, 127, 0, AlignRight, AlignTop, m->info);

    draw_strip(canvas, m);

    if(m->status[0]) {
        elements_multiline_text_aligned(
            canvas, 64, LIST_Y + (SCREEN_H - LIST_Y) / 2, AlignCenter, AlignCenter, m->status);
        return;
    }
    if(m->msg_count == 0) {
        elements_multiline_text_aligned(
            canvas, 64, LIST_Y + (SCREEN_H - LIST_Y) / 2, AlignCenter, AlignCenter,
            m->hint[0] ? m->hint : "Warte auf Daten ...");
        return;
    }
    draw_list(canvas, m);
}

/* ------------------------------------------------------------------ input */

static bool decoder_input(InputEvent* event, void* context) {
    DecHolder* h = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat &&
       event->type != InputTypeLong) {
        return false;
    }
    bool handled = false;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown:
        if(event->type == InputTypeLong) break;
        with_view_model(
            h->view,
            DecModel * m,
            {
                const int dir = event->key == InputKeyDown ? 1 : -1;
                if(m->detail) {
                    if(dir > 0) {
                        m->detail_line++;
                    } else if(m->detail_line > 0) {
                        m->detail_line--;
                    }
                } else if(m->msg_count > 0) {
                    int s = (int)m->scroll + dir;
                    if(s < 0) s = 0;
                    if(s >= m->msg_count) s = m->msg_count - 1;
                    m->scroll = (uint8_t)s;
                }
            },
            true);
        handled = true;
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort && h->ok_cb) {
            /* short press: OK menu (settings of this decoder); long press: whole message */
            bool detail = false;
            with_view_model(h->view, DecModel * m, { detail = m->detail; }, false);
            if(!detail) {
                h->ok_cb(h->ok_ctx);
                handled = true;
                break;
            }
        } else if(event->type != InputTypeLong && !(event->type == InputTypeShort && !h->ok_cb)) {
            break;
        }
        with_view_model(
            h->view,
            DecModel * m,
            {
                if(m->msg_count > 0) m->detail = !m->detail;
                m->detail_line = 0;
            },
            true);
        handled = true;
        break;
    case InputKeyLeft:
    case InputKeyRight:
        if(h->cb) h->cb(h->cb_ctx, event->key, event->type);
        handled = true;
        break;
    case InputKeyBack: {
        /* Back leaves the detail view first */
        bool was_detail = false;
        if(event->type == InputTypeShort) {
            with_view_model(
                h->view,
                DecModel * m,
                {
                    was_detail = m->detail;
                    m->detail = false;
                },
                true);
        }
        handled = was_detail;
        break;
    }
    default:
        break;
    }
    return handled;
}

/* ----------------------------------------------------------------- public */

View* decoder_view_alloc(void) {
    View* view = view_alloc();
    DecHolder* h = calloc(1, sizeof(DecHolder));
    h->view = view;
    holder = h;
    view_allocate_model(view, ViewModelTypeLocking, sizeof(DecModel));
    view_set_context(view, h);
    view_set_draw_callback(view, decoder_draw);
    view_set_input_callback(view, decoder_input);
    view_set_exit_callback(view, decoder_exit);
    return view;
}

void decoder_view_free(View* view) {
    view_free(view);
    free(holder);
    holder = NULL;
}

void decoder_view_set_key_callback(View* view, DecKeyCallback cb, void* ctx) {
    UNUSED(view);
    holder->cb = cb;
    holder->cb_ctx = ctx;
}

void decoder_view_set_exit_callback(View* view, DecExitCallback cb, void* ctx) {
    UNUSED(view);
    holder->exit_cb = cb;
    holder->exit_ctx = ctx;
}

void decoder_view_reset(View* view, const char* title, const char* hint) {
    with_view_model(
        view,
        DecModel * m,
        {
            memset(m, 0, sizeof(*m));
            snprintf(m->title, sizeof(m->title), "%s", title);
            snprintf(m->hint, sizeof(m->hint), "%s", hint ? hint : "");
        },
        true);
}

void decoder_view_set_info(View* view, const char* info) {
    with_view_model(view, DecModel * m, { snprintf(m->info, sizeof(m->info), "%s", info); }, true);
}

void decoder_view_set_title(View* view, const char* title) {
    with_view_model(
        view, DecModel * m, { snprintf(m->title, sizeof(m->title), "%s", title); }, true);
}

void decoder_view_set_status(View* view, const char* status) {
    with_view_model(
        view, DecModel * m, { snprintf(m->status, sizeof(m->status), "%s", status); }, true);
}

void decoder_view_push_level(View* view, uint8_t level) {
    if(level > 100) level = 100;
    with_view_model(
        view,
        DecModel * m,
        {
            m->hist_head = (m->hist_head + 1) % DEC_HIST;
            m->hist[m->hist_head] = level;
            m->hist_valid = true;
        },
        true);
}

void decoder_view_set_ok_callback(View* view, DecOkCallback cb, void* ctx) {
    UNUSED(view);
    holder->ok_cb = cb;
    holder->ok_ctx = ctx;
}

void decoder_view_update(View* view, uint32_t serial, const char* meta, const char* text) {
    with_view_model(
        view,
        DecModel * m,
        {
            const uint32_t back = m->msg_total - serial;
            if(serial && back < m->msg_count) {
                DecMessage* msg = &m->msg[(m->msg_head + DEC_MSGS - back) % DEC_MSGS];
                snprintf(msg->meta, sizeof(msg->meta), "%s", meta);
                snprintf(msg->text, sizeof(msg->text), "%s", text);
            }
        },
        true);
}

uint32_t decoder_view_add(View* view, const char* meta, const char* text) {
    uint32_t serial = 0;
    with_view_model(
        view,
        DecModel * m,
        {
            m->msg_head = (m->msg_head + 1) % DEC_MSGS;
            DecMessage* msg = &m->msg[m->msg_head];
            snprintf(msg->meta, sizeof(msg->meta), "%s", meta);
            snprintf(msg->text, sizeof(msg->text), "%s", text);
            if(m->msg_count < DEC_MSGS) m->msg_count++;
            m->msg_total++;
            /* keep the reader's place when scrolled, else follow the newest */
            if(m->scroll > 0 && m->scroll + 1 < m->msg_count) m->scroll++;
            m->status[0] = '\0';
            serial = m->msg_total;
        },
        true);
    return serial;
}

void decoder_view_set_card(View* view, uint8_t index, const DecCard* card) {
    if(index >= DEC_CARDS) return;
    with_view_model(view, DecModel * m, { m->card[index] = *card; }, true);
}

void decoder_view_set_stats(View* view, const char* stats) {
    with_view_model(
        view, DecModel * m, { snprintf(m->stats, sizeof(m->stats), "%s", stats); }, true);
}

void decoder_view_set_keys(View* view, const char* keys) {
    with_view_model(view, DecModel * m, { snprintf(m->keys, sizeof(m->keys), "%s", keys); }, true);
}
