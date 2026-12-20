#include "desktop_view_embo.h"
#include "../embo_pet.h"
#include "../embo_pet_icons.h"
#include "../embo_env.h"
#include <esp_heap_caps.h>
#include <furi_hal_rtc.h>
#include <string.h>

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <hdc.h>
#include <nui_screen.h>
#include <nui_app.h>
#include <nui_glyph.h>
#include <stdio.h>

#define MSG_TICKS 3 /* seconds a reaction stays */

typedef enum {
    ItemFeed,
    ItemPet,
    ItemPlay,
    ItemSleep,
    ItemLook, /* scan the surroundings */
    ItemPlaces, /* places card */
    ItemCount,
} Item;

#define ACTIONS 4 /* first items that are pet actions */

typedef struct {
    EmboPet pet;
    EmboEnv* env; /* snapshot of the places (PSRAM), may be NULL */
    uint8_t sel;
    const char* msg;
    char msg_buf[48];
    const Icon* reaction;
    uint8_t msg_ticks;
    bool places; /* places card instead of the actions */
    uint8_t places_first;
    bool scanning;
    uint32_t scan_seq;
} EmboViewModel;

struct DesktopEmboView {
    View* view;
    FuriTimer* timer;
    DesktopEmboViewCallback callback;
    void* context;
};

static const Icon* look_icon(EmboPetLook look) {
    switch(look) {
    case EmboPetLookHungry:
        return &I_EmboPetHungry_56x56;
    case EmboPetLookTired:
        return &I_EmboPetTired_56x56;
    case EmboPetLookSad:
        return &I_EmboPetSad_56x56;
    case EmboPetLookSleeping:
        return &I_EmboPetSleeping_56x56;
    default:
        return &I_EmboPetHappy_56x56;
    }
}

void desktop_embo_view_register_sprites(void) {
    hdc_sprites_register(&I_EmboPetHappy_56x56, "EmboPetHappy_56x56");
    hdc_sprites_register(&I_EmboPetHungry_56x56, "EmboPetHungry_56x56");
    hdc_sprites_register(&I_EmboPetTired_56x56, "EmboPetTired_56x56");
    hdc_sprites_register(&I_EmboPetSad_56x56, "EmboPetSad_56x56");
    hdc_sprites_register(&I_EmboPetSleeping_56x56, "EmboPetSleeping_56x56");
    hdc_sprites_register(&I_EmboPetEat_56x56, "EmboPetEat_56x56");
    hdc_sprites_register(&I_EmboPetLove_56x56, "EmboPetLove_56x56");
    hdc_sprites_register(&I_EmboPetPlay_56x56, "EmboPetPlay_56x56");
}

static void draw_bar(Canvas* canvas, int y, const char* label, float v) {
    canvas_draw_str(canvas, 60, y + 7, label);
    canvas_draw_rframe(canvas, 98, y + 2, 30, 6, 2);
    int w = (int)(v * 26.0f / 100.0f + 0.5f);
    if(w > 0) canvas_draw_box(canvas, 100, y + 4, w, 2);
}

static const char* const embo_labels[ItemCount] = {
    "Füttern", "Streicheln", "Spielen", "Schlafen", "Umschauen", "Orte"};

/* "45 min", "3 h 20", "2 T 4 h" */
static void fmt_minutes(char* out, size_t n, uint32_t m) {
    if(m < 60) {
        snprintf(out, n, "%lu min", (unsigned long)m);
    } else if(m < 24 * 60) {
        snprintf(out, n, "%lu h %02lu", (unsigned long)(m / 60), (unsigned long)(m % 60));
    } else {
        snprintf(out, n, "%lu T %lu h", (unsigned long)(m / 1440), (unsigned long)(m % 1440 / 60));
    }
}

static uint32_t rtc_now(void) {
    return furi_hal_rtc_get_timestamp();
}

static uint8_t level255(float v) {
    if(v <= 0) return 0;
    if(v >= 100) return 255;
    return (uint8_t)(v * 2.55f + 0.5f);
}

/* Places card: where Embo is, the places with their share of the time. */
static void embo_view_draw_places(NuiSurface* s, const NuiTheme* t, const EmboViewModel* m, int rx, int rw) {
    const EmboEnv* e = m->env;
    nui_glass(s, t, rx - 4, 4, rw + 8, s->h - 8, 14);
    nui_text(s, &nui_font_title, rx + 4, 8, "Orte", t->text, rw - 8);
    char line[64], dur[20];
    if(!e || e->current < 0) {
        snprintf(line, sizeof(line), "%s", e && e->last_scan_ts ? "Hier: unterwegs" : "Noch nicht umgeschaut");
    } else {
        const uint32_t now = rtc_now();
        fmt_minutes(dur, sizeof(dur), now > e->arrived_ts ? (now - e->arrived_ts) / 60 : 0);
        snprintf(line, sizeof(line), "Hier: %s · %s", embo_env_label(e, e->current), dur);
    }
    nui_text(s, &nui_font_small, rx + 4, 32, line, t->accent, rw - 8);
    if(!e || !e->count) {
        nui_text(s, &nui_font_small, rx + 4, 56, "Mit WLAN an schaut", t->text_dim, rw - 8);
        nui_text(s, &nui_font_small, rx + 4, 72, "Embo sich alle 10 min", t->text_dim, rw - 8);
        nui_text(s, &nui_font_small, rx + 4, 88, "um, oder: Umschauen.", t->text_dim, rw - 8);
        return;
    }
    /* places sorted by time */
    uint8_t order[EMBO_ENV_PLACES];
    for(int i = 0; i < e->count; i++) order[i] = (uint8_t)i;
    for(int i = 1; i < e->count; i++)
        for(int j = i; j > 0 && e->places[order[j]].minutes > e->places[order[j - 1]].minutes; j--) {
            const uint8_t x = order[j];
            order[j] = order[j - 1];
            order[j - 1] = x;
        }
    uint32_t total = 0;
    for(int i = 0; i < e->count; i++) total += e->places[i].minutes;
    const int rows = 4, row_h = 22, y0 = 52;
    int first = m->places_first;
    if(first > e->count - rows) first = e->count > rows ? e->count - rows : 0;
    for(int r = 0; r < rows && first + r < e->count; r++) {
        const int idx = order[first + r];
        const EmboPlace* p = &e->places[idx];
        const int y = y0 + r * row_h;
        const bool here = idx == e->current;
        fmt_minutes(dur, sizeof(dur), p->minutes);
        const int dw = nui_text_width(&nui_font_small, dur);
        nui_text(s, &nui_font_small, rx + 4, y, embo_env_label(e, idx), here ? t->accent : t->text, rw - dw - 14);
        nui_text(s, &nui_font_small, rx + rw - 4 - dw, y, dur, t->text_dim, 0);
        const uint8_t lvl = total ? (uint8_t)(p->minutes * 255u / total) : 0;
        nui_meter(s, t, rx + 4, y + 15, rw - 8, 3, lvl ? lvl : 8, here ? t->accent : t->accent2);
    }
    char foot[24];
    snprintf(foot, sizeof(foot), "%u Orte", (unsigned)e->count);
    const int fw = nui_text_width(&nui_font_small, foot);
    nui_text(s, &nui_font_small, rx + rw - 4 - fw, 13, foot, t->text_dim, 0);
}

/* HD pet screen: Embo's colour picture in a glass card, needs as meters,
 * six actions as a 2 x 3 grid of pills; "Orte" swaps the right side for the
 * places card. */
static bool embo_view_draw_hd(const EmboViewModel* m) {
    NuiTheme t;
    NuiSurface* s = nui_screen_begin(&t);
    if(!s) return false;
    nui_draw_background(s, &t);

    const int card = s->h - 12;
    nui_glass(s, &t, 8, 6, card, card, 16);
    const Icon* icon = m->reaction ? m->reaction : look_icon(embo_pet_look(&m->pet));
    const uint16_t* rgb;
    const uint8_t* alpha;
    uint16_t w, h;
    if(hdc_sprites_get(icon, &rgb, &alpha, &w, &h)) {
        nui_sprite(s, 8 + (card - w) / 2, 6 + (card - h) / 2, rgb, alpha, w, h);
    } else {
        nui_text(s, &nui_font_title, 30, 6 + card / 2 - 10, "Embo", t.text_dim, 0);
    }

    const int rx = card + 20, rw = s->w - rx - 10;
    if(m->places) {
        embo_view_draw_places(s, &t, m, rx, rw);
        nui_screen_end();
        return true;
    }
    const char* msg = m->msg;
    if(m->scanning && !msg) msg = "Ich schau mich um ...";
    if(msg) {
        nui_glass(s, &t, rx, 6, rw, 56, 14);
        nui_blend_round_rect(s, rx, 6, rw, 56, 14, t.accent, 40);
        /* bubble tail towards Embo */
        for(int i = 0; i < 9; i++) nui_fill_rect(s, rx - 9 + i, 30 - i / 2, 1, i + 1, nui_mix(t.bg, t.accent, 60));
        const NuiFont* f = nui_text_width(&nui_font_title, msg) <= rw - 16 ? &nui_font_title : &nui_font_body;
        const int tw = nui_text_width(f, msg);
        nui_text(s, f, rx + (tw < rw - 16 ? (rw - tw) / 2 : 8), 6 + (56 - f->line_height) / 2, msg, t.text, rw - 16);
    } else {
        static const char* const names[3] = {"Futter", "Laune", "Energie"};
        const float vals[3] = {m->pet.satiety, m->pet.mood, m->pet.energy};
        static const uint32_t cols[3] = {0xFB923C, 0xFF5A7A, 0x34D399};
        for(int i = 0; i < 3; i++) {
            const int y = 4 + i * 19;
            nui_text(s, &nui_font_small, rx, y, names[i], t.text_dim, 60);
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", (int)(vals[i] + 0.5f));
            const int pw = nui_text_width(&nui_font_small, pct);
            nui_text(s, &nui_font_small, rx + rw - pw, y, pct, t.text, 0);
            nui_meter(
                s, &t, rx, y + 14, rw, 4, level255(vals[i]),
                nui_rgb(cols[i] >> 16, cols[i] >> 8, cols[i]));
        }
    }

    const int gy = 66, gap = 5;
    const int bw = (rw - gap) / 2, bh = (s->h - 4 - gy - 2 * gap) / 3;
    for(int i = 0; i < ItemCount; i++) {
        const char* label = embo_labels[i];
        if(i == ItemSleep && m->pet.sleeping) label = "Aufwecken";
        const int x = rx + (i % 2) * (bw + gap), y = gy + (i / 2) * (bh + gap);
        const bool sel = i == m->sel;
        if(sel) {
            nui_fill_round_rect_hgrad(s, x, y, bw, bh, bh / 2, t.accent2, t.accent);
        } else {
            nui_glass(s, &t, x, y, bw, bh, bh / 2);
            if(i >= ACTIONS) nui_round_rect_outline(s, x, y, bw, bh, bh / 2, t.accent, 110);
        }
        const NuiFont* f = &nui_font_small;
        const int lw = nui_text_width(f, label);
        nui_text(
            s, f, x + (lw < bw - 8 ? (bw - lw) / 2 : 4),
            y + (bh - f->line_height) / 2, label, sel ? t.on_accent : t.text, bw - 8);
    }
    nui_screen_end();
    return true;
}

static void embo_view_draw(Canvas* canvas, void* model_) {
    EmboViewModel* m = model_;
    canvas_clear(canvas);
    if(embo_view_draw_hd(m)) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 0, 6, m->reaction ? m->reaction : look_icon(embo_pet_look(&m->pet)));

    canvas_set_font(canvas, FontSecondary);
    if(m->msg) {
        canvas_draw_rframe(canvas, 60, 3, 68, 18, 4);
        canvas_draw_str_aligned(canvas, 94, 12, AlignCenter, AlignCenter, m->msg);
    } else {
        draw_bar(canvas, 0, "Futter", m->pet.satiety);
        draw_bar(canvas, 8, "Laune", m->pet.mood);
        draw_bar(canvas, 16, "Energie", m->pet.energy);
    }

    const int first = m->sel >= 4 ? m->sel - 3 : 0;
    for(int i = first; i < ItemCount && i < first + 4; i++) {
        const int y = 27 + (i - first) * 9;
        const char* label = embo_labels[i];
        if(i == ItemSleep && m->pet.sleeping) label = "Aufwecken";
        if(i == m->sel) {
            canvas_draw_rbox(canvas, 60, y, 68, 9, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 64, y + 7, label);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 64, y + 7, label);
        }
    }
}

static const char* result_text(EmboPetAction a, EmboPetResult r, const Icon** icon) {
    switch(r) {
    case EmboPetResultFull:
        *icon = &I_EmboPetHappy_56x56;
        return "Ich bin satt!";
    case EmboPetResultTooTired:
        *icon = &I_EmboPetTired_56x56;
        return "Zu müde ...";
    case EmboPetResultLittle:
        *icon = &I_EmboPetLove_56x56;
        return "Hihi, genug!";
    case EmboPetResultFellAsleep:
        *icon = &I_EmboPetSleeping_56x56;
        return "Gute Nacht!";
    case EmboPetResultWokeUp:
        *icon = &I_EmboPetHappy_56x56;
        return "Guten Morgen!";
    default:
        break;
    }
    switch(a) {
    case EmboPetFeed:
        *icon = &I_EmboPetEat_56x56;
        return "Mmh, lecker!";
    case EmboPetPet:
        *icon = &I_EmboPetLove_56x56;
        return "Schnurr ...";
    case EmboPetPlay:
        *icon = &I_EmboPetPlay_56x56;
        return "Juhu!";
    default:
        *icon = NULL;
        return NULL;
    }
}

static void scan_result_text(EmboViewModel* m, EmboEnvResult r) {
    const EmboEnv* e = m->env;
    const char* where = e ? embo_env_label(e, e->current) : "";
    switch(r) {
    case EmboEnvResultNew:
        snprintf(m->msg_buf, sizeof(m->msg_buf), "Neuer Ort: %s!", where);
        m->reaction = &I_EmboPetPlay_56x56;
        break;
    case EmboEnvResultArrived:
        snprintf(m->msg_buf, sizeof(m->msg_buf), "Wieder in %s!", where);
        m->reaction = &I_EmboPetLove_56x56;
        break;
    case EmboEnvResultKnown:
        snprintf(m->msg_buf, sizeof(m->msg_buf), "Ich bin in %s", where);
        m->reaction = NULL;
        break;
    default:
        snprintf(m->msg_buf, sizeof(m->msg_buf), "%s", e && e->last_aps == 0 && e->current < 0 ? "Keine Netze hier" : "WLAN ist belegt");
        m->reaction = &I_EmboPetTired_56x56;
        break;
    }
    m->msg = m->msg_buf;
    m->msg_ticks = MSG_TICKS + 1;
}

static bool embo_view_input(InputEvent* event, void* context) {
    DesktopEmboView* v = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    bool in_places = false;
    with_view_model(v->view, EmboViewModel * m, { in_places = m->places; }, false);
    if(in_places) {
        /* places card: wheel scrolls, OK or Back return to the actions */
        if(event->key == InputKeyBack || event->key == InputKeyOk) {
            with_view_model(v->view, EmboViewModel * m, { m->places = false; }, true);
            return true;
        }
        with_view_model(
            v->view,
            EmboViewModel * m,
            {
                if(event->key == InputKeyUp || event->key == InputKeyLeft) {
                    if(m->places_first) m->places_first--;
                } else if(m->env && m->places_first + 4 < m->env->count) {
                    m->places_first++;
                }
            },
            true);
        return true;
    }
    if(event->key == InputKeyBack) {
        if(v->callback) v->callback(DesktopEmboEventExit, v->context);
        return true;
    }
    if(event->key == InputKeyUp || event->key == InputKeyDown || event->key == InputKeyLeft ||
       event->key == InputKeyRight) {
        with_view_model(
            v->view,
            EmboViewModel * m,
            {
                if(event->key == InputKeyUp || event->key == InputKeyLeft)
                    m->sel = (m->sel + ItemCount - 1) % ItemCount;
                else
                    m->sel = (m->sel + 1) % ItemCount;
            },
            true);
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        uint8_t sel = 0;
        with_view_model(v->view, EmboViewModel * m, { sel = m->sel; }, false);
        if(sel == ItemPlaces) {
            with_view_model(
                v->view,
                EmboViewModel * m,
                {
                    if(m->env) embo_env_get(m->env);
                    m->places = true;
                    m->places_first = 0;
                },
                true);
            return true;
        }
        if(sel == ItemLook) {
            /* the owner asked: Wi-Fi may be switched on just for this scan */
            const bool started = embo_env_scan_request(true);
            with_view_model(
                v->view,
                EmboViewModel * m,
                {
                    m->scanning = started || embo_env_scan_busy();
                    m->msg = NULL;
                    m->reaction = &I_EmboPetPlay_56x56;
                    m->msg_ticks = 0;
                },
                true);
            return true;
        }
        static const EmboPetAction actions[ACTIONS] = {
            EmboPetFeed, EmboPetPet, EmboPetPlay, EmboPetSleep};
        const EmboPetResult r = embo_pet_do(actions[sel]);
        EmboPet pet;
        embo_pet_get(&pet);
        const Icon* icon = NULL;
        const char* msg = result_text(actions[sel], r, &icon);
        with_view_model(
            v->view,
            EmboViewModel * m,
            {
                m->pet = pet;
                m->msg = msg;
                m->reaction = icon;
                m->msg_ticks = MSG_TICKS;
            },
            true);
        return true;
    }
    return false;
}

static void embo_view_timer(void* context) {
    DesktopEmboView* v = context;
    EmboPet pet;
    embo_pet_get(&pet);
    uint32_t seq;
    const EmboEnvResult r = embo_env_last_result(&seq);
    const bool busy = embo_env_scan_busy();
    with_view_model(
        v->view,
        EmboViewModel * m,
        {
            m->pet = pet;
            if(m->scanning && !busy && seq != m->scan_seq) {
                m->scanning = false;
                m->scan_seq = seq;
                if(m->env) embo_env_get(m->env);
                scan_result_text(m, r);
            } else if(m->msg_ticks && --m->msg_ticks == 0) {
                m->msg = NULL;
                m->reaction = NULL;
            }
            if(m->places && m->env) embo_env_get(m->env);
        },
        true);
}

static void embo_view_enter(void* context) {
    DesktopEmboView* v = context;
    EmboPet pet;
    embo_pet_get(&pet);
    uint32_t seq;
    embo_env_last_result(&seq);
    with_view_model(
        v->view,
        EmboViewModel * m,
        {
            m->pet = pet;
            m->msg = NULL;
            m->reaction = NULL;
            m->msg_ticks = 0;
            m->places = false;
            m->scanning = embo_env_scan_busy();
            m->scan_seq = seq;
            if(!m->env) m->env = heap_caps_malloc(sizeof(EmboEnv), MALLOC_CAP_SPIRAM);
            if(m->env) embo_env_get(m->env);
        },
        true);
    furi_timer_start(v->timer, furi_ms_to_ticks(1000));
}

static void embo_view_exit(void* context) {
    DesktopEmboView* v = context;
    furi_timer_stop(v->timer);
}

DesktopEmboView* desktop_embo_view_alloc(void) {
    DesktopEmboView* v = malloc(sizeof(DesktopEmboView));
    v->callback = NULL;
    v->context = NULL;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(EmboViewModel));
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, embo_view_draw);
    view_set_input_callback(v->view, embo_view_input);
    view_set_enter_callback(v->view, embo_view_enter);
    view_set_exit_callback(v->view, embo_view_exit);
    v->timer = furi_timer_alloc(embo_view_timer, FuriTimerTypePeriodic, v);
    return v;
}

void desktop_embo_view_free(DesktopEmboView* v) {
    furi_timer_free(v->timer);
    with_view_model(v->view, EmboViewModel * m, { free(m->env); m->env = NULL; }, false);
    view_free(v->view);
    free(v);
}

View* desktop_embo_view_get_view(DesktopEmboView* v) {
    return v->view;
}

void desktop_embo_view_set_callback(
    DesktopEmboView* v,
    DesktopEmboViewCallback callback,
    void* context) {
    v->callback = callback;
    v->context = context;
}
