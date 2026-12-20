#include "theme_color_picker.h"

#include <furi.h>
#include <furi_hal_display.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <nui_screen.h>
#include <nui_app.h>
#include <stdio.h>

/* Cursor fields: the three channels, then the Save button. */
#define FIELD_R     0
#define FIELD_G     1
#define FIELD_B     2
#define FIELD_SAVE  3
#define FIELD_COUNT 4

/* Rotating edits in coarse steps; Left/Right (press + rotate, or a D-pad)
 * fine-tunes by 1 so every exact value is reachable. */
#define STEP_COARSE 5
#define STEP_FINE   1

typedef struct {
    uint8_t channel[3]; /* R, G, B (0-255) */
    uint8_t cursor; /* FIELD_* */
    bool editing; /* true = rotating changes the selected channel */
} ThemeColorPickerModel;

struct ThemeColorPicker {
    View* view;
    ThemeColorPickerCallback callback;
    void* context;
};

/* RGB888 -> RGB565 with the ESP32-S3 SPI byte swap (as nui_rgb). */
static inline uint16_t pack_swap(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t v = ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    return (uint16_t)((v << 8) | (v >> 8));
}

/* The chosen colour becomes the field of the whole screen (live preview). */
static void push_preview(const uint8_t ch[3]) {
    furi_hal_display_set_fg_color(pack_swap(ch[0], ch[1], ch[2]));
}

static void adjust(ThemeColorPickerModel* model, int delta) {
    if(model->cursor > FIELD_B) return;
    int v = (int)model->channel[model->cursor] + delta;
    if(v < 0) v = 0;
    if(v > 255) v = 255;
    model->channel[model->cursor] = (uint8_t)v;
}

/* ---- HD layout (320 x 156 below the status bar) --------------------------- */

static bool draw_hd(const ThemeColorPickerModel* m) {
    NuiTheme t;
    NuiSurface* s = nui_screen_begin(&t);
    if(!s) return false;
    nui_draw_background(s, &t);
    char hex[10];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", m->channel[0], m->channel[1], m->channel[2]);
    nui_draw_header(s, &t, "Custom Color", hex);

    /* swatch: the colour on a glass card, with the profile ink as sample text */
    const uint16_t col = pack_swap(m->channel[0], m->channel[1], m->channel[2]);
    const int cx = 10, cy = NUI_LIST_HEADER_H + 2, cw = 96, ch = s->h - cy - 8;
    nui_glass(s, &t, cx, cy, cw, ch, 14);
    nui_disc(s, cx + cw / 2, cy + 44, 34.0f, col);
    nui_ring(s, cx + cw / 2, cy + 44, 35.0f, 1.6f, nui_rgb(255, 255, 255));
    nui_text(s, &nui_font_mono, cx + (cw - nui_text_width(&nui_font_mono, hex)) / 2, cy + 88, hex, t.text, 0);
    nui_text(s, &nui_font_small, cx + 12, cy + ch - 22, "Field color", t.text_dim, cw - 20);

    /* sliders */
    static const char* const names[3] = {"R", "G", "B"};
    const int sx = cx + cw + 10, sw = s->w - sx - 10, row = 28;
    for(int i = 0; i < 3; i++) {
        const int y = cy + i * row;
        const bool sel = m->cursor == i;
        if(sel) nui_select(s, &t, sx, y, sw, row - 4, 10);
        nui_text(s, &nui_font_title, sx + 14, y + 1, names[i], sel ? t.text : t.text_dim, 0);
        /* track: this channel from 0 to 255, the others as they are */
        uint8_t lo[3] = {m->channel[0], m->channel[1], m->channel[2]};
        uint8_t hi[3] = {m->channel[0], m->channel[1], m->channel[2]};
        lo[i] = 0;
        hi[i] = 255;
        const int tx = sx + 34, tw = sw - 34 - 44, ty = y + 8;
        nui_fill_round_rect_hgrad(s, tx, ty, tw, 8, 4, pack_swap(lo[0], lo[1], lo[2]), pack_swap(hi[0], hi[1], hi[2]));
        nui_round_rect_outline(s, tx, ty, tw, 8, 4, nui_rgb(255, 255, 255), 50);
        const int kx = tx + (tw - 1) * m->channel[i] / 255;
        const float kr = sel && m->editing ? 7.5f : 6.0f;
        nui_disc(s, kx, ty + 4, kr, nui_rgb(255, 255, 255));
        nui_disc(s, kx, ty + 4, kr - 2.2f, col);
        if(sel && m->editing) nui_ring(s, kx, ty + 4, kr + 2.0f, 1.4f, t.accent);
        char num[4];
        snprintf(num, sizeof(num), "%u", (unsigned)m->channel[i]);
        const int nw = nui_text_width(&nui_font_mono, num);
        nui_text(s, &nui_font_mono, sx + sw - 10 - nw, y + 5, num, sel ? t.text : t.text_dim, 0);
    }

    /* Save pill and hint */
    const int by = cy + 3 * row + 4, bw = 92, bh = 26;
    const int bx = sx + sw - bw;
    if(m->cursor == FIELD_SAVE) {
        nui_fill_round_rect_hgrad(s, bx, by, bw, bh, bh / 2, t.accent2, t.accent);
    } else {
        nui_glass(s, &t, bx, by, bw, bh, bh / 2);
    }
    const int lw = nui_text_width(&nui_font_body, "Save");
    nui_text(
        s, &nui_font_body, bx + (bw - lw) / 2, by + (bh - nui_font_body.line_height) / 2, "Save",
        m->cursor == FIELD_SAVE ? t.on_accent : t.text, 0);
    const char* l1 = m->editing ? "Turn: 5 steps" : "OK: edit";
    const char* l2 = m->editing ? "Press+turn: 1" : "Back: cancel";
    nui_text(s, &nui_font_small, sx + 6, by - 2, l1, t.text_dim, bx - sx - 10);
    nui_text(s, &nui_font_small, sx + 6, by + 13, l2, t.text_dim, bx - sx - 10);
    nui_screen_end();
    return true;
}

/* ---- classic 128 x 64 layout --------------------------------------------- */

static void draw_classic(Canvas* canvas, const ThemeColorPickerModel* model) {
    static const char* const labels[3] = {"R", "G", "B"};
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Custom Color");
    canvas_set_font(canvas, FontSecondary);

    const uint8_t row_h = 12, bar_x = 16, bar_w = 80;
    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t y = 13 + i * row_h;
        const bool selected = model->cursor == i;
        if(selected) canvas_draw_rframe(canvas, 0, y, 128, row_h, 2);
        if(selected && model->editing) canvas_draw_rframe(canvas, 2, y + 2, 124, row_h - 4, 2);
        canvas_draw_str(canvas, 4, y + 9, labels[i]);
        canvas_draw_frame(canvas, bar_x, y + 2, bar_w, 7);
        const uint8_t fill = (uint8_t)(((uint16_t)model->channel[i] * (bar_w - 2)) / 255);
        if(fill > 0) canvas_draw_box(canvas, bar_x + 1, y + 3, fill, 5);
        char num[6];
        snprintf(num, sizeof(num), "%u", (unsigned)model->channel[i]);
        canvas_draw_str_aligned(canvas, 124, y + 9, AlignRight, AlignBottom, num);
    }

    const uint8_t y = 13 + 3 * row_h;
    char hex[10];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", model->channel[0], model->channel[1], model->channel[2]);
    canvas_draw_str(canvas, 4, y + 10, hex);
    const uint8_t btn_x = 84, btn_y = y + 1, btn_w = 42, btn_h = 12;
    if(model->cursor == FIELD_SAVE) {
        canvas_draw_rbox(canvas, btn_x, btn_y, btn_w, btn_h, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, btn_x, btn_y, btn_w, btn_h, 2);
    }
    canvas_draw_str_aligned(canvas, btn_x + btn_w / 2, btn_y + btn_h - 2, AlignCenter, AlignBottom, "Save");
    canvas_set_color(canvas, ColorBlack);
}

static void draw_callback(Canvas* canvas, void* _model) {
    const ThemeColorPickerModel* model = _model;
    canvas_clear(canvas);
    if(draw_hd(model)) return;
    draw_classic(canvas, model);
}

static bool input_callback(InputEvent* event, void* context) {
    ThemeColorPicker* picker = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    bool consumed = false, do_confirm = false, do_cancel = false;
    uint32_t rgb = 0;
    with_view_model(
        picker->view,
        ThemeColorPickerModel * model,
        {
            switch(event->key) {
            case InputKeyBack:
                do_cancel = true;
                consumed = true;
                break;
            case InputKeyOk:
                if(event->type != InputTypeShort) break;
                if(model->editing) {
                    model->editing = false;
                } else if(model->cursor == FIELD_SAVE) {
                    rgb = ((uint32_t)model->channel[0] << 16) |
                          ((uint32_t)model->channel[1] << 8) | (uint32_t)model->channel[2];
                    do_confirm = true;
                } else {
                    model->editing = true;
                }
                consumed = true;
                break;
            case InputKeyDown:
                if(model->editing)
                    adjust(model, +STEP_COARSE);
                else
                    model->cursor = (model->cursor + 1) % FIELD_COUNT;
                consumed = true;
                break;
            case InputKeyUp:
                if(model->editing)
                    adjust(model, -STEP_COARSE);
                else
                    model->cursor = (model->cursor + FIELD_COUNT - 1) % FIELD_COUNT;
                consumed = true;
                break;
            case InputKeyRight:
                adjust(model, +STEP_FINE);
                consumed = true;
                break;
            case InputKeyLeft:
                adjust(model, -STEP_FINE);
                consumed = true;
                break;
            default:
                break;
            }
            push_preview(model->channel);
        },
        true);

    /* Outside the model lock: the callback switches views. */
    if((do_confirm || do_cancel) && picker->callback) {
        picker->callback(picker->context, rgb, do_confirm);
    }
    return consumed;
}

ThemeColorPicker* theme_color_picker_alloc(void) {
    ThemeColorPicker* picker = malloc(sizeof(ThemeColorPicker));
    picker->callback = NULL;
    picker->context = NULL;
    picker->view = view_alloc();
    view_set_context(picker->view, picker);
    view_allocate_model(picker->view, ViewModelTypeLocking, sizeof(ThemeColorPickerModel));
    view_set_draw_callback(picker->view, draw_callback);
    view_set_input_callback(picker->view, input_callback);
    with_view_model(
        picker->view,
        ThemeColorPickerModel * model,
        {
            model->channel[0] = 0xFF;
            model->channel[1] = 0x80;
            model->channel[2] = 0x00;
            model->cursor = FIELD_R;
            model->editing = false;
        },
        false);
    return picker;
}

void theme_color_picker_free(ThemeColorPicker* picker) {
    furi_check(picker);
    view_free(picker->view);
    free(picker);
}

View* theme_color_picker_get_view(ThemeColorPicker* picker) {
    furi_check(picker);
    return picker->view;
}

void theme_color_picker_set_callback(
    ThemeColorPicker* picker,
    ThemeColorPickerCallback callback,
    void* context) {
    furi_check(picker);
    picker->callback = callback;
    picker->context = context;
}

void theme_color_picker_set_color(ThemeColorPicker* picker, uint32_t rgb) {
    furi_check(picker);
    uint8_t ch[3] = {(rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF};
    with_view_model(
        picker->view,
        ThemeColorPickerModel * model,
        {
            memcpy(model->channel, ch, 3);
            model->cursor = FIELD_R;
            model->editing = false;
        },
        true);
    push_preview(ch);
}
