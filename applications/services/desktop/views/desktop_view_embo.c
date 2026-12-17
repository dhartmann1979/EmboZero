#include "desktop_view_embo.h"
#include "../embo_pet.h"
#include "../embo_pet_icons.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <hdc.h>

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

static void embo_view_draw(Canvas* canvas, void* model_) {
    EmboViewModel* m = model_;
    canvas_clear(canvas);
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

    static const char* const labels[ItemCount] = {"Füttern", "Streicheln", "Spielen", "Schlafen"};
    for(int i = 0; i < ItemCount; i++) {
        const int y = 27 + i * 9;
        const char* label = labels[i];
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
    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        with_view_model(
            v->view,
            EmboViewModel * m,
            {
                if(event->key == InputKeyUp)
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
