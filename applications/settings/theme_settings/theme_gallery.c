#include "theme_gallery.h"
#include "theme_profiles.h"

#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <nui_screen.h>
#include <nui_app.h>
#include <stdio.h>

typedef struct {
    uint8_t sel;
} ThemeGalleryModel;

struct ThemeGallery {
    View* view;
    ThemeGalleryPreviewCallback preview;
    ThemeGalleryDoneCallback done;
    void* context;
};

static uint16_t profile_color(uint8_t profile, bool ink) {
    uint8_t f, i;
    theme_profile_indices(profile, &f, &i);
    uint16_t c = 0;
    notification_ui_color_of(ink ? i : f, &c);
    return c;
}

/* The screen already wears the hovered profile (applied live), so the
 * sample widgets show exactly what menus will look like. */
static bool draw_hd(const ThemeGalleryModel* m) {
    NuiTheme t;
    NuiSurface* s = nui_screen_begin(&t);
    if(!s) return false;
    nui_draw_background(s, &t);
    char pos[8];
    snprintf(pos, sizeof(pos), "%u/%u", (unsigned)(m->sel + 1), (unsigned)THEME_PROFILE_COUNT);
    nui_draw_header(s, &t, "Theme", pos);

    /* sample card: one selected and one plain list row, like the menus */
    const int px = 10, py = NUI_LIST_HEADER_H, pw = 172, ph = 84;
    nui_glass(s, &t, px, py, pw, ph, 14);
    const NuiIconEntry* e1 = nui_icon_find(&A_Sub1ghz_14, 26);
    const NuiIconEntry* e2 = nui_icon_find(&A_Settings_14, 26);
    nui_select(s, &t, px + 6, py + 6, pw - 12, 34, 11);
    if(e1) nui_icon_draw(s, e1, px + 14, py + 10, false, t.accent2);
    nui_text(s, &nui_font_title, px + 48, py + 10, "Sub-GHz", t.text, pw - 60);
    if(e2) nui_icon_draw(s, e2, px + 14, py + 48, false, t.accent);
    nui_text(s, &nui_font_title, px + 48, py + 48, "Settings", t.text, pw - 60);

    /* name, description, sample pill and meter */
    const int rx = px + pw + 12, rw = s->w - rx - 10;
    const ThemeProfileInfo* info = &theme_profiles[m->sel];
    nui_text(s, &nui_font_title, rx, py + 2, info->name, t.accent2, rw);
    nui_text_wrap(s, &nui_font_small, rx, py + 28, rw, info->about, t.text_dim, 2, false, true);
    nui_fill_round_rect_hgrad(s, rx, py + 62, 54, 22, 11, t.accent2, t.accent);
    nui_text(s, &nui_font_small, rx + 17, py + 65, "OK", t.on_accent, 0);
    nui_meter(s, &t, rx + 62, py + 70, rw - 62, 6, 170, t.accent);

    /* swatches of all profiles: field disc with an ink dot */
    const int n = THEME_PROFILE_COUNT, step = 24;
    const int sy = s->h - 18, sx0 = (s->w - (n - 1) * step) / 2;
    for(int i = 0; i < n; i++) {
        const int cx = sx0 + i * step;
        if(i == m->sel) nui_ring(s, cx, sy, 11.5f, 2.0f, t.accent);
        nui_disc(s, cx, sy, 8.0f, profile_color(i, false));
        nui_ring(s, cx, sy, 8.5f, 1.0f, nui_mix(t.bg, nui_rgb(255, 255, 255), 70));
        nui_disc(s, cx, sy, 3.5f, profile_color(i, true));
    }
    nui_screen_end();
    return true;
}

static void draw_callback(Canvas* canvas, void* _model) {
    const ThemeGalleryModel* m = _model;
    canvas_clear(canvas);
    if(draw_hd(m)) return;
    /* classic: name with arrows */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Theme");
    canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, theme_profiles[m->sel].name);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 34, "<");
    canvas_draw_str(canvas, 119, 34, ">");
    canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, theme_profiles[m->sel].about);
    char pos[8];
    snprintf(pos, sizeof(pos), "%u/%u", (unsigned)(m->sel + 1), (unsigned)THEME_PROFILE_COUNT);
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, pos);
}

static bool input_callback(InputEvent* event, void* context) {
    ThemeGallery* g = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    int step = 0;
    bool done = false, confirmed = false;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyLeft:
        step = -1;
        break;
    case InputKeyDown:
    case InputKeyRight:
        step = 1;
        break;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        done = confirmed = true;
        break;
    case InputKeyBack:
        if(event->type != InputTypeShort) return true;
        done = true;
        break;
    default:
        return false;
    }
    uint8_t sel = 0;
    with_view_model(
        g->view,
        ThemeGalleryModel * m,
        {
            if(step) m->sel = (uint8_t)((m->sel + THEME_PROFILE_COUNT + step) % THEME_PROFILE_COUNT);
            sel = m->sel;
        },
        step != 0);
    /* outside the model lock: the callbacks recolour / switch views */
    if(step && g->preview) g->preview(g->context, sel);
    if(done && g->done) g->done(g->context, sel, confirmed);
    return true;
}

ThemeGallery* theme_gallery_alloc(void) {
    ThemeGallery* g = malloc(sizeof(ThemeGallery));
    g->preview = NULL;
    g->done = NULL;
    g->context = NULL;
    g->view = view_alloc();
    view_set_context(g->view, g);
    view_allocate_model(g->view, ViewModelTypeLocking, sizeof(ThemeGalleryModel));
    view_set_draw_callback(g->view, draw_callback);
    view_set_input_callback(g->view, input_callback);
    return g;
}

void theme_gallery_free(ThemeGallery* g) {
    furi_check(g);
    view_free(g->view);
    free(g);
}

View* theme_gallery_get_view(ThemeGallery* g) {
    furi_check(g);
    return g->view;
}

void theme_gallery_set_callbacks(
    ThemeGallery* g,
    ThemeGalleryPreviewCallback preview,
    ThemeGalleryDoneCallback done,
    void* context) {
    furi_check(g);
    g->preview = preview;
    g->done = done;
    g->context = context;
}

void theme_gallery_set_profile(ThemeGallery* g, uint8_t profile) {
    furi_check(g);
    if(profile >= THEME_PROFILE_COUNT) profile = 0;
    with_view_model(g->view, ThemeGalleryModel * m, { m->sel = profile; }, true);
}
