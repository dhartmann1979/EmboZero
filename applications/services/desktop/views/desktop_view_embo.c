#include "desktop_view_embo.h"
#include "../embo_pet.h"
#include "../embo_pet_icons.h"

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
    ItemCount,
} Item;

typedef struct {
    EmboPet pet;
    uint8_t sel;
    const char* msg;
    const Icon* reaction;
    uint8_t msg_ticks;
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

static const char* const embo_labels[ItemCount] = {"Füttern", "Streicheln", "Spielen", "Schlafen"};

static uint8_t level255(float v) {
    if(v <= 0) return 0;
    if(v >= 100) return 255;
    return (uint8_t)(v * 2.55f + 0.5f);
}

/* HD pet screen: Embo's colour picture in a glass card, needs as meters,
 * the four actions as a 2 x 2 grid of pills. */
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
    if(m->msg) {
        nui_glass(s, &t, rx, 8, rw, 62, 14);
        nui_blend_round_rect(s, rx, 8, rw, 62, 14, t.accent, 40);
        /* bubble tail towards Embo */
        for(int i = 0; i < 9; i++) nui_fill_rect(s, rx - 9 + i, 34 - i / 2, 1, i + 1, nui_mix(t.bg, t.accent, 60));
        const int tw = nui_text_width(&nui_font_title, m->msg);
        nui_text(s, &nui_font_title, rx + (tw < rw - 16 ? (rw - tw) / 2 : 8), 26, m->msg, t.text, rw - 16);
    } else {
        static const char* const names[3] = {"Futter", "Laune", "Energie"};
        const float vals[3] = {m->pet.satiety, m->pet.mood, m->pet.energy};
        static const uint32_t cols[3] = {0xFB923C, 0xFF5A7A, 0x34D399};
        for(int i = 0; i < 3; i++) {
            const int y = 8 + i * 22;
            nui_text(s, &nui_font_small, rx, y, names[i], t.text_dim, 60);
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", (int)(vals[i] + 0.5f));
            const int pw = nui_text_width(&nui_font_small, pct);
            nui_text(s, &nui_font_small, rx + rw - pw, y, pct, t.text, 0);
            nui_meter(
                s, &t, rx, y + 15, rw, 5, level255(vals[i]),
                nui_rgb(cols[i] >> 16, cols[i] >> 8, cols[i]));
        }
    }

    const int gy = 78, gap = 6;
    const int bw = (rw - gap) / 2, bh = (s->h - 6 - gy - gap) / 2;
    for(int i = 0; i < ItemCount; i++) {
        const char* label = embo_labels[i];
        if(i == ItemSleep && m->pet.sleeping) label = "Aufwecken";
        const int x = rx + (i % 2) * (bw + gap), y = gy + (i / 2) * (bh + gap);
        const bool sel = i == m->sel;
        if(sel) {
            nui_fill_round_rect_hgrad(s, x, y, bw, bh, bh / 2, t.accent2, t.accent);
        } else {
            nui_glass(s, &t, x, y, bw, bh, bh / 2);
        }
        const int lw = nui_text_width(&nui_font_body, label);
        nui_text(
            s, &nui_font_body, x + (lw < bw - 10 ? (bw - lw) / 2 : 5),
            y + (bh - nui_font_body.line_height) / 2, label, sel ? t.on_accent : t.text, bw - 10);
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

    for(int i = 0; i < ItemCount; i++) {
        const int y = 27 + i * 9;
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

static bool embo_view_input(InputEvent* event, void* context) {
    DesktopEmboView* v = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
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
        static const EmboPetAction actions[ItemCount] = {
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
    with_view_model(
        v->view,
        EmboViewModel * m,
        {
            m->pet = pet;
            if(m->msg_ticks && --m->msg_ticks == 0) {
                m->msg = NULL;
                m->reaction = NULL;
            }
        },
        true);
}

static void embo_view_enter(void* context) {
    DesktopEmboView* v = context;
    EmboPet pet;
    embo_pet_get(&pet);
    with_view_model(
        v->view,
        EmboViewModel * m,
        {
            m->pet = pet;
            m->msg = NULL;
            m->reaction = NULL;
            m->msg_ticks = 0;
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
