#include "button_panel.h"

#include "../canvas.h"
#include "../elements.h"
#include <input.h>
#include <nui_screen.h>
#include <nui_list.h>
#include <toolbox/compress.h>
#include <string.h>

#include <furi.h>
#include <boards/board.h>
// #include <furi_hal_resources.h> // ESP32: not available
#include <stdint.h>

#include <m-array.h>
#include <m-i-list.h>
#include <m-list.h>

typedef struct {
    // uint16_t to support multi-screen, wide button panel
    uint16_t x;
    uint16_t y;
    Font font;
    const char* str;
} LabelElement;

LIST_DEF(LabelList, LabelElement, M_POD_OPLIST)
#define M_OPL_LabelList_t() LIST_OPLIST(LabelList)

typedef struct {
    uint16_t x;
    uint16_t y;
    const Icon* name;
    const Icon* name_selected;
} IconElement;

LIST_DEF(IconList, IconElement, M_POD_OPLIST)
#define M_OPL_IconList_t() LIST_OPLIST(IconList)

typedef struct ButtonItem {
    uint32_t index;
    ButtonItemCallback callback;
    IconElement icon;
    void* callback_context;
    const char* label; /* HD caption (button_panel_set_item_label), may be NULL */
} ButtonItem;

ARRAY_DEF(ButtonArray, ButtonItem*, M_PTR_OPLIST); // NOLINT
#define M_OPL_ButtonArray_t() ARRAY_OPLIST(ButtonArray, M_PTR_OPLIST)
ARRAY_DEF(ButtonMatrix, ButtonArray_t);
#define M_OPL_ButtonMatrix_t() ARRAY_OPLIST(ButtonMatrix, M_OPL_ButtonArray_t())

struct ButtonPanel {
    View* view;
    bool freeze_input;
};

typedef struct {
    ButtonMatrix_t button_matrix;
    IconList_t icons;
    LabelList_t labels;
    uint16_t reserve_x;
    uint16_t reserve_y;
    uint16_t selected_item_x;
    uint16_t selected_item_y;
} ButtonPanelModel;

static ButtonItem** button_panel_get_item(ButtonPanelModel* model, size_t x, size_t y);
static void button_panel_process_up(ButtonPanel* button_panel);
static void button_panel_process_down(ButtonPanel* button_panel);
static void button_panel_process_left(ButtonPanel* button_panel);
static void button_panel_process_right(ButtonPanel* button_panel);
static void button_panel_process_ok(ButtonPanel* button_panel, InputType input);
static void button_panel_view_draw_callback(Canvas* canvas, void* _model);
static bool button_panel_view_input_callback(InputEvent* event, void* context);

ButtonPanel* button_panel_alloc(void) {
    ButtonPanel* button_panel = malloc(sizeof(ButtonPanel));
    button_panel->view = view_alloc();
    button_panel->freeze_input = false; /* malloc: was read uninitialised (UBSan) */
    view_set_orientation(button_panel->view, ViewOrientationVertical);
    view_set_context(button_panel->view, button_panel);
    view_allocate_model(button_panel->view, ViewModelTypeLocking, sizeof(ButtonPanelModel));
    view_set_draw_callback(button_panel->view, button_panel_view_draw_callback);
    view_set_input_callback(button_panel->view, button_panel_view_input_callback);

    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            model->reserve_x = 0;
            model->reserve_y = 0;
            model->selected_item_x = 0;
            model->selected_item_y = 0;
            ButtonMatrix_init(model->button_matrix);
            LabelList_init(model->labels);
        },
        true);

    return button_panel;
}

void button_panel_reset_selection(ButtonPanel* button_panel) {
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            model->selected_item_x = 0;
            model->selected_item_y = 0;
        },
        true);
}

void button_panel_reserve(ButtonPanel* button_panel, size_t reserve_x, size_t reserve_y) {
    furi_check(reserve_x > 0);
    furi_check(reserve_y > 0);

    with_view_model( //-V621
        button_panel->view,
        ButtonPanelModel * model,
        {
            model->reserve_x = reserve_x;
            model->reserve_y = reserve_y;
            ButtonMatrix_reserve(model->button_matrix, model->reserve_y);
            for(size_t i = 0; i > model->reserve_y; ++i) {
                ButtonArray_t* array = ButtonMatrix_get(model->button_matrix, i);
                ButtonArray_init(*array);
                ButtonArray_reserve(*array, reserve_x);
            }
            LabelList_init(model->labels);
        },
        true);
}

void button_panel_free(ButtonPanel* button_panel) {
    furi_check(button_panel);

    button_panel_reset(button_panel);

    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            LabelList_clear(model->labels);
            ButtonMatrix_clear(model->button_matrix);
        },
        true);

    view_free(button_panel->view);
    free(button_panel);
}

void button_panel_reset(ButtonPanel* button_panel) {
    furi_check(button_panel);

    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            for(size_t x = 0; x < model->reserve_x; ++x) {
                for(size_t y = 0; y < model->reserve_y; ++y) {
                    ButtonItem** button_item = button_panel_get_item(model, x, y);
                    free(*button_item);
                    *button_item = NULL;
                }
            }
            model->reserve_x = 0;
            model->reserve_y = 0;
            model->selected_item_x = 0;
            model->selected_item_y = 0;
            LabelList_reset(model->labels);
            IconList_reset(model->icons);
            ButtonMatrix_reset(model->button_matrix);
        },
        true);
}

static ButtonItem** button_panel_get_item(ButtonPanelModel* model, size_t x, size_t y) {
    furi_assert(model);

    furi_check(x < model->reserve_x);
    furi_check(y < model->reserve_y);
    ButtonArray_t* button_array = ButtonMatrix_safe_get(model->button_matrix, x);
    ButtonItem** button_item = ButtonArray_safe_get(*button_array, y);
    return button_item;
}

void button_panel_add_item(
    ButtonPanel* button_panel,
    uint32_t index,
    uint16_t matrix_place_x,
    uint16_t matrix_place_y,
    uint16_t x,
    uint16_t y,
    const Icon* icon_name,
    const Icon* icon_name_selected,
    ButtonItemCallback callback,
    void* callback_context) {
    furi_check(button_panel);

    with_view_model( //-V773
        button_panel->view,
        ButtonPanelModel * model,
        {
            ButtonItem** button_item_ptr =
                button_panel_get_item(model, matrix_place_x, matrix_place_y);
            furi_check(*button_item_ptr == NULL);
            *button_item_ptr = malloc(sizeof(ButtonItem));
            ButtonItem* button_item = *button_item_ptr;
            button_item->callback = callback;
            button_item->callback_context = callback_context;
            button_item->icon.x = x;
            button_item->icon.y = y;
            button_item->icon.name = icon_name;
            button_item->icon.name_selected = icon_name_selected;
            button_item->index = index;
            button_item->label = NULL;
        },
        true);
}

void button_panel_set_item_label(ButtonPanel* button_panel, uint32_t index, const char* label) {
    furi_check(button_panel);
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            for(size_t x = 0; x < model->reserve_x; ++x) {
                for(size_t y = 0; y < model->reserve_y; ++y) {
                    ButtonItem* item = *button_panel_get_item(model, x, y);
                    if(item && item->index == index) item->label = label;
                }
            }
        },
        false);
}

View* button_panel_get_view(ButtonPanel* button_panel) {
    furi_check(button_panel);
    return button_panel->view;
}


/* ── HD (320x170 backdrop) ─────────────────────────────────────────────
 * The classic panel is a portrait picture of framed bitmap buttons. In HD
 * the buttons become a landscape grid of glass tiles in reading order (the
 * wheel walks them row-major, see process_left/right). Each tile shows the
 * symbol of its bitmap button (the frame is stripped, the symbol is scaled
 * up smoothly) and its caption. The title is the panel's first big label. */
#define BP_HD_ICON_MAX 32 /* largest bitmap button side we take a symbol from */

static CompressIcon* bp_decoder;

/* Symbol of a framed button icon as a 0/1 mask (frame removed, cropped).
 * Returns false if the icon is too big or holds no symbol. */
static bool bp_symbol(const Icon* icon, uint8_t* mask, int* mw, int* mh) {
    const int w = icon_get_width(icon), h = icon_get_height(icon);
    if(w > BP_HD_ICON_MAX || h > BP_HD_ICON_MAX) return false;
    if(!bp_decoder) bp_decoder = compress_icon_alloc(BP_HD_ICON_MAX * BP_HD_ICON_MAX / 8 + 8);
    if(!bp_decoder) return false;
    uint8_t* bits = NULL;
    compress_icon_decode(bp_decoder, icon_get_frame_data(icon, 0), &bits);
    if(!bits) return false;
    static uint8_t px[BP_HD_ICON_MAX * BP_HD_ICON_MAX];
    const int row = (w + 7) / 8;
    for(int y = 0; y < h; y++)
        for(int x = 0; x < w; x++)
            px[y * w + x] = (bits[y * row + x / 8] >> (x % 8)) & 1;
    /* flood the frame: every set pixel 8-connected to the icon border */
    static uint16_t stack[BP_HD_ICON_MAX * BP_HD_ICON_MAX];
    int sp = 0;
    for(int y = 0; y < h; y++)
        for(int x = 0; x < w; x++)
            if((x == 0 || y == 0 || x == w - 1 || y == h - 1) && px[y * w + x] == 1) {
                px[y * w + x] = 2;
                stack[sp++] = (uint16_t)(y * w + x);
            }
    while(sp) {
        const int i = stack[--sp], cx = i % w, cy = i / w;
        for(int dy = -1; dy <= 1; dy++)
            for(int dx = -1; dx <= 1; dx++) {
                const int nx = cx + dx, ny = cy + dy;
                if(nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                if(px[ny * w + nx] == 1) {
                    px[ny * w + nx] = 2;
                    stack[sp++] = (uint16_t)(ny * w + nx);
                }
            }
    }
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for(int y = 0; y < h; y++)
        for(int x = 0; x < w; x++)
            if(px[y * w + x] == 1) {
                if(x < x0) x0 = x;
                if(x > x1) x1 = x;
                if(y < y0) y0 = y;
                if(y > y1) y1 = y;
            }
    if(x1 < 0) return false;
    *mw = x1 - x0 + 1;
    *mh = y1 - y0 + 1;
    for(int y = 0; y < *mh; y++)
        for(int x = 0; x < *mw; x++)
            mask[y * *mw + x] = px[(y + y0) * w + x + x0] == 1;
    return true;
}

static inline float bp_mask_at(const uint8_t* m, int w, int h, int x, int y) {
    if(x < 0 || y < 0 || x >= w || y >= h) return 0.f;
    return m[y * w + x] ? 1.f : 0.f;
}

/* Mask drawn at `scale` (EPX-like smoothing via bilinear + sharpen), centred on cx/cy. */
static void bp_draw_mask(
    NuiSurface* s, const uint8_t* m, int w, int h, float scale, int cx, int cy, uint16_t c) {
    const int dw = (int)(w * scale + 0.5f), dh = (int)(h * scale + 0.5f);
    const int ox = cx - dw / 2, oy = cy - dh / 2;
    for(int y = 0; y < dh; y++) {
        const int py = oy + y;
        if(py < 0 || py >= s->h) continue;
        const float sy = (y + 0.5f) / scale - 0.5f;
        const int iy = (int)(sy < 0 ? sy - 1 : sy);
        const float fy = sy - iy;
        for(int x = 0; x < dw; x++) {
            const int pxx = ox + x;
            if(pxx < 0 || pxx >= s->w) continue;
            const float sx = (x + 0.5f) / scale - 0.5f;
            const int ix = (int)(sx < 0 ? sx - 1 : sx);
            const float fx = sx - ix;
            float v = (bp_mask_at(m, w, h, ix, iy) * (1 - fx) + bp_mask_at(m, w, h, ix + 1, iy) * fx) *
                          (1 - fy) +
                      (bp_mask_at(m, w, h, ix, iy + 1) * (1 - fx) +
                       bp_mask_at(m, w, h, ix + 1, iy + 1) * fx) *
                          fy;
            v = (v - 0.5f) * 2.2f + 0.5f;
            if(v <= 0.f) continue;
            if(v > 1.f) v = 1.f;
            uint16_t* d = &s->px[py * s->stride + pxx];
            *d = nui_mix(*d, c, (uint8_t)(v * 255.f));
        }
    }
}

static bool button_panel_draw_hd(ButtonPanelModel* model) {
    NuiTheme t;
    NuiSurface* s = nui_screen_begin(&t);
    if(!s) return false;
    nui_draw_background(s, &t);

    /* items in the order the wheel visits them (row-major) */
    ButtonItem* items[24];
    size_t n = 0, sel = 0;
    for(size_t y = 0; y < model->reserve_y; ++y) {
        for(size_t x = 0; x < model->reserve_x; ++x) {
            ButtonItem* item = *button_panel_get_item(model, x, y);
            if(!item || n >= COUNT_OF(items)) continue;
            if(x == model->selected_item_x && y == model->selected_item_y) sel = n;
            items[n++] = item;
        }
    }
    const char* title = "";
    for
        M_EACH(label, model->labels, LabelList_t) {
            if(label->font == FontPrimary) {
                title = label->str;
                break;
            }
        }
    char pos[16];
    if(n) {
        snprintf(pos, sizeof(pos), "%u/%u", (unsigned)(sel + 1), (unsigned)n);
    } else {
        pos[0] = 0;
    }
    nui_draw_header(s, &t, title, pos);

    const size_t cols = n <= 4 ? (n ? n : 1) : (n <= 6 ? 3 : 4);
    const size_t rows = n ? (n + cols - 1) / cols : 1;
    const int gap = 8, mx = 10;
    const int top = NUI_LIST_HEADER_H + 4, bottom = s->h - 8;
    const int bw = (s->w - 2 * mx - (int)(cols - 1) * gap) / (int)cols;
    const int bh = (bottom - top - (int)(rows - 1) * gap) / (int)rows;
    const int r = bh / 2 < 14 ? bh / 2 : 14;
    static uint8_t mask[BP_HD_ICON_MAX * BP_HD_ICON_MAX];

    for(size_t i = 0; i < n; i++) {
        const ButtonItem* item = items[i];
        const int x = mx + (int)(i % cols) * (bw + gap);
        const int y = top + (int)(i / cols) * (bh + gap);
        const bool on = i == sel;
        uint16_t ink;
        if(on) {
            nui_fill_round_rect_hgrad(s, x, y, bw, bh, r, t.accent2, t.accent);
            ink = t.on_accent;
        } else {
            nui_glass(s, &t, x, y, bw, bh, r);
            ink = t.text;
        }
        const char* label = item->label ? item->label : "";
        const NuiFont* f = &nui_font_body;
        int lw = nui_text_width(f, label);
        if(lw > bw - 12) {
            f = &nui_font_small;
            lw = nui_text_width(f, label);
        }
        const int text_h = label[0] ? f->line_height : 0;
        int mw = 0, mh = 0;
        const bool sym = item->icon.name && bp_symbol(item->icon.name, mask, &mw, &mh);
        if(sym) {
            const int room_h = bh - text_h - 12, room_w = bw - 16;
            float sc = 2.0f;
            if(mh * sc > room_h) sc = (float)room_h / mh;
            if(mw * sc > room_w) sc = (float)room_w / mw;
            if(sc < 1.f) sc = 1.f;
            const int sym_cy = y + 6 + (bh - text_h - 12) / 2;
            bp_draw_mask(s, mask, mw, mh, sc, x + bw / 2, sym_cy, on ? ink : t.accent);
        }
        if(label[0]) {
            const int ty = sym ? y + bh - text_h - 5 : y + (bh - text_h) / 2;
            const int tx = lw < bw - 12 ? x + (bw - lw) / 2 : x + 6;
            nui_text(s, f, tx, ty, label, ink, bw - 12);
        }
    }
    nui_screen_end();
    return true;
}

static void button_panel_view_draw_callback(Canvas* canvas, void* _model) {
    furi_assert(canvas);
    furi_assert(_model);

    ButtonPanelModel* model = _model;
    if(button_panel_draw_hd(model)) {
        canvas_clear(canvas);
        return;
    }

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    for
        M_EACH(icon, model->icons, IconList_t) {
            canvas_draw_icon(canvas, icon->x, icon->y, icon->name);
        }

    for(size_t x = 0; x < model->reserve_x; ++x) {
        for(size_t y = 0; y < model->reserve_y; ++y) {
            ButtonItem* button_item = *button_panel_get_item(model, x, y);
            if(!button_item) {
                continue;
            }
            const Icon* icon_name = button_item->icon.name;
            if((model->selected_item_x == x) && (model->selected_item_y == y)) {
                icon_name = button_item->icon.name_selected;
            }
            canvas_draw_icon(canvas, button_item->icon.x, button_item->icon.y, icon_name);
        }
    }

    for
        M_EACH(label, model->labels, LabelList_t) {
            canvas_set_font(canvas, label->font);
            canvas_draw_str(canvas, label->x, label->y, label->str);
        }
}

static void button_panel_process_down(ButtonPanel* button_panel) {
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            uint16_t new_selected_item_x = model->selected_item_x;
            uint16_t new_selected_item_y = model->selected_item_y;
            size_t i;

            if(new_selected_item_y < (model->reserve_y - 1)) {
                ++new_selected_item_y;

                for(i = 0; i < model->reserve_x; ++i) {
                    new_selected_item_x = (model->selected_item_x + i) % model->reserve_x;
                    if(*button_panel_get_item(model, new_selected_item_x, new_selected_item_y)) {
                        break;
                    }
                }
                if(i != model->reserve_x) {
                    model->selected_item_x = new_selected_item_x;
                    model->selected_item_y = new_selected_item_y;
                }
            }
        },
        true);
}

static void button_panel_process_up(ButtonPanel* button_panel) {
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            size_t new_selected_item_x = model->selected_item_x;
            size_t new_selected_item_y = model->selected_item_y;
            size_t i;

            if(new_selected_item_y > 0) {
                --new_selected_item_y;

                for(i = 0; i < model->reserve_x; ++i) {
                    new_selected_item_x = (model->selected_item_x + i) % model->reserve_x;
                    if(*button_panel_get_item(model, new_selected_item_x, new_selected_item_y)) {
                        break;
                    }
                }
                if(i != model->reserve_x) {
                    model->selected_item_x = new_selected_item_x;
                    model->selected_item_y = new_selected_item_y;
                }
            }
        },
        true);
}

/* Linear (row-major) traversal: right moves to the next non-empty button,
 * wrapping to the first column of the next row at the row's end and to the
 * matrix start after the last button. Lets a single-axis input (e.g. rotary
 * encoder) reach every button without a row-jump modifier. */
static void button_panel_process_right(ButtonPanel* button_panel) {
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            size_t total = (size_t)model->reserve_x * (size_t)model->reserve_y;
            if(total > 0) {
                size_t cur = (size_t)model->selected_item_y * model->reserve_x +
                             model->selected_item_x;
                for(size_t step = 1; step <= total; ++step) {
                    size_t idx = (cur + step) % total;
                    size_t try_x = idx % model->reserve_x;
                    size_t try_y = idx / model->reserve_x;
                    if(*button_panel_get_item(model, try_x, try_y)) {
                        model->selected_item_x = try_x;
                        model->selected_item_y = try_y;
                        break;
                    }
                }
            }
        },
        true);
}

static void button_panel_process_left(ButtonPanel* button_panel) {
    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            size_t total = (size_t)model->reserve_x * (size_t)model->reserve_y;
            if(total > 0) {
                size_t cur = (size_t)model->selected_item_y * model->reserve_x +
                             model->selected_item_x;
                for(size_t step = 1; step <= total; ++step) {
                    size_t idx = (cur + total - (step % total)) % total;
                    size_t try_x = idx % model->reserve_x;
                    size_t try_y = idx / model->reserve_x;
                    if(*button_panel_get_item(model, try_x, try_y)) {
                        model->selected_item_x = try_x;
                        model->selected_item_y = try_y;
                        break;
                    }
                }
            }
        },
        true);
}

void button_panel_process_ok(ButtonPanel* button_panel, InputType type) {
    ButtonItem* button_item = NULL;

    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            button_item =
                *button_panel_get_item(model, model->selected_item_x, model->selected_item_y);
        },
        true);

    if(button_item && button_item->callback) {
        button_item->callback(button_item->callback_context, button_item->index, type);
    }
}

static bool button_panel_view_input_callback(InputEvent* event, void* context) {
    ButtonPanel* button_panel = context;
    furi_assert(button_panel);
    bool consumed = false;
    if(event->key == InputKeyOk) {
        if((event->type == InputTypePress) || (event->type == InputTypeRelease)) {
            button_panel->freeze_input = (event->type == InputTypePress);
        }
        consumed = true;
        button_panel_process_ok(button_panel, event->type);
    }
    if(!button_panel->freeze_input &&
       (!(event->type == InputTypePress) && !(event->type == InputTypeRelease))) {
        switch(event->key) {
        case InputKeyUp:
            consumed = true;
            button_panel_process_up(button_panel);
            break;
        case InputKeyDown:
            consumed = true;
            button_panel_process_down(button_panel);
            break;
#if defined(BOARD_INPUT_DPAD) && BOARD_INPUT_DPAD
        /* Real D-pad: the view_port already rotates the arrows to the
         * vertical layout, so they map 1:1 as on Flipper. */
        case InputKeyLeft:
            consumed = true;
            button_panel_process_left(button_panel);
            break;
        case InputKeyRight:
            consumed = true;
            button_panel_process_right(button_panel);
            break;
#else
        case InputKeyLeft:
            /* Swapped with Right: rotary encoder CW (clockwise) feels like
             * "forward / next button" to users; the orientation mapping
             * otherwise turns CW into Left, which felt backwards. */
            consumed = true;
            button_panel_process_right(button_panel);
            break;
        case InputKeyRight:
            consumed = true;
            button_panel_process_left(button_panel);
            break;
#endif
        default:
            break;
        }
    }

    return consumed;
}

void button_panel_add_label(
    ButtonPanel* button_panel,
    uint16_t x,
    uint16_t y,
    Font font,
    const char* label_str) {
    furi_check(button_panel);

    with_view_model(
        button_panel->view,
        ButtonPanelModel * model,
        {
            LabelElement* label = LabelList_push_raw(model->labels);
            label->x = x;
            label->y = y;
            label->font = font;
            label->str = label_str;
        },
        true);
}

// Draw an icon but don't make it a button.
void button_panel_add_icon(
    ButtonPanel* button_panel,
    uint16_t x,
    uint16_t y,
    const Icon* icon_name) {
    furi_check(button_panel);

    with_view_model( //-V773
        button_panel->view,
        ButtonPanelModel * model,
        {
            IconElement* icon = IconList_push_raw(model->icons);
            icon->x = x;
            icon->y = y;
            icon->name = icon_name;
            icon->name_selected = icon_name;
        },
        true);
}
