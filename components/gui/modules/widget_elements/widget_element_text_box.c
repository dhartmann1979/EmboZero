#include "widget_element_i.h"
#include "widget_element_hd.h"
#include "../../elements.h"

typedef struct {
    uint8_t x;
    uint8_t y;
    uint8_t width;
    uint8_t height;
    Align horizontal;
    Align vertical;
    FuriString* text;
    bool strip_to_dots;
} GuiTextBoxModel;

static void gui_text_box_draw(Canvas* canvas, WidgetElement* element) {
    furi_assert(canvas);
    furi_assert(element);
    GuiTextBoxModel* model = element->model;

    if(furi_string_size(model->text)) {
        elements_text_box(
            canvas,
            model->x,
            model->y,
            model->width,
            model->height,
            model->horizontal,
            model->vertical,
            furi_string_get_cstr(model->text),
            model->strip_to_dots);
    }
}

static void gui_text_box_free(WidgetElement* gui_string) {
    furi_assert(gui_string);

    GuiTextBoxModel* model = gui_string->model;
    furi_string_free(model->text);
    free(gui_string->model);
    free(gui_string);
}

/* Lay out (draw=false: measure) all paragraphs; returns the height used. */
static int gui_text_box_layout_hd(
    NuiSurface* s,
    const NuiTheme* t,
    GuiTextBoxModel* model,
    int x,
    int y,
    int w,
    bool small,
    bool draw) {
    const char* p = furi_string_get_cstr(model->text);
    char line[160];
    int h = 0;
    while(true) {
        char marker;
        const size_t used = widget_hd_clean_line(p, line, sizeof(line), &marker);
        /* compact mode: everything in the small (semibold) face, plain text dimmed */
        const NuiFont* f = marker == '*' ? &nui_font_mono :
                           small         ? &nui_font_small :
                           marker == '#' ? &nui_font_title :
                                           &nui_font_body;
        const uint16_t c = small && marker != '#' ? nui_mix(t->bg, t->text, 200) : t->text;
        const int n = line[0] ? nui_text_wrap(s, f, x, y + h, w, line, c, 12, model->horizontal == AlignCenter, draw) : 1;
        h += n * f->line_height;
        p += used;
        if(*p != '\n') break;
        p++;
    }
    return h;
}

static void gui_text_box_draw_hd(Canvas* canvas, NuiSurface* s, const NuiTheme* t, WidgetElement* element) {
    UNUSED(canvas);
    GuiTextBoxModel* model = element->model;
    if(!furi_string_size(model->text)) return;
    const int x = WH_X(model->x), y = WH_Y(model->y);
    const int w = WH_X(model->x + model->width) - x, h = WH_Y(model->y + model->height) - y;
    bool small = false;
    int th = gui_text_box_layout_hd(s, t, model, x, y, w, false, false);
    if(th > h) {
        small = true;
        th = gui_text_box_layout_hd(s, t, model, x, y, w, true, false);
    }
    int ty = y;
    if(model->vertical == AlignCenter) ty = y + (h - th) / 2;
    else if(model->vertical == AlignBottom) ty = y + h - th;
    if(ty < y) ty = y;
    gui_text_box_layout_hd(s, t, model, x, ty, w, small, true);
}

WidgetElement* widget_element_text_box_create(
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    Align horizontal,
    Align vertical,
    const char* text,
    bool strip_to_dots) {
    furi_assert(text);

    // Allocate and init model
    GuiTextBoxModel* model = malloc(sizeof(GuiTextBoxModel));
    model->x = x;
    model->y = y;
    model->width = width;
    model->height = height;
    model->horizontal = horizontal;
    model->vertical = vertical;
    model->text = furi_string_alloc_set(text);
    model->strip_to_dots = strip_to_dots;

    // Allocate and init Element
    WidgetElement* gui_string = calloc(1, sizeof(WidgetElement));
    gui_string->parent = NULL;
    gui_string->input = NULL;
    gui_string->draw = gui_text_box_draw;
    gui_string->draw_hd = gui_text_box_draw_hd;
    gui_string->free = gui_text_box_free;
    gui_string->model = model;

    return gui_string;
} //-V773
