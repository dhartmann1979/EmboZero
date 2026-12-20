#include <furi.h>
#include <gui/elements.h>
#include <input/input.h>

#include "desktop_view_usb_storage.h"
#include <nui_screen.h>
#include <nui_app.h>
#include <nui_glyph.h>

void desktop_usb_storage_set_callback(
    DesktopUsbStorageView* usb_storage,
    DesktopUsbStorageViewCallback callback,
    void* context) {
    furi_assert(usb_storage);
    furi_assert(callback);
    usb_storage->callback = callback;
    usb_storage->context = context;
}

void desktop_usb_storage_set_state(
    DesktopUsbStorageView* usb_storage,
    DesktopUsbStorageState state,
    const char* error_msg) {
    furi_assert(usb_storage);
    with_view_model(
        usb_storage->view,
        DesktopUsbStorageViewModel * model,
        {
            model->state = state;
            model->error_msg = error_msg;
        },
        true);
}

/* HD: USB glyph in a glow ring, status title, hint lines, footer button. */
static bool usb_storage_draw_hd(const DesktopUsbStorageViewModel* m) {
    NuiTheme t;
    NuiSurface* s = nui_screen_begin(&t);
    if(!s) return false;
    nui_draw_background(s, &t);
    nui_draw_header(s, &t, "USB Storage", NULL);
    const char* title = "Mounting on PC ...";
    const char* l1 = NULL;
    const char* l2 = NULL;
    const char* button = NULL;
    uint16_t ring = t.accent;
    switch(m->state) {
    case DesktopUsbStorageStateInit:
        break;
    case DesktopUsbStorageStateActive:
        title = "SD visible as USB drive";
        l1 = "Eject it on the PC first,";
        l2 = "then press Disconnect.";
        button = "Disconnect";
        ring = nui_rgb(0x34, 0xD3, 0x99);
        break;
    case DesktopUsbStorageStateError:
        title = m->error_msg ? m->error_msg : "Error";
        button = "Back";
        ring = nui_rgb(0xF8, 0x71, 0x71);
        break;
    case DesktopUsbStorageStateEjectFirst:
        title = "PC still uses the drive";
        l1 = "Eject it on the PC first.";
        l2 = "Hold Back to force exit.";
        button = "Retry";
        ring = nui_rgb(0xFB, 0xBF, 0x24);
        break;
    case DesktopUsbStorageStateEjected:
        title = "PC ejected the drive";
        l1 = "Safe to disconnect.";
        button = "Disconnect";
        ring = nui_rgb(0x34, 0xD3, 0x99);
        break;
    }
    const int foot = button ? NUI_FOOTER_H : 0;
    const int cy = NUI_LIST_HEADER_H + (s->h - NUI_LIST_HEADER_H - foot) / 2;
    nui_glass(s, &t, 12, NUI_LIST_HEADER_H + 2, s->w - 24, s->h - NUI_LIST_HEADER_H - foot - 8, 16);
    nui_disc(s, 58, cy, 30.0f, nui_mix(t.bg, ring, 50));
    nui_ring(s, 58, cy, 30.0f, 2.0f, ring);
    nui_vglyph(s, NuiVGlyphUsb, 58 - 20, cy - 20, 40, ring);
    const int tx = 104, tw = s->w - tx - 20;
    const int lines = 1 + (l1 ? 1 : 0) + (l2 ? 1 : 0);
    int y = cy - (nui_font_body.line_height + (lines - 1) * nui_font_small.line_height) / 2;
    nui_text(s, &nui_font_body, tx, y, title, t.text, tw);
    y += nui_font_body.line_height + 2;
    if(l1) nui_text(s, &nui_font_small, tx, y, l1, t.text_dim, tw);
    y += nui_font_small.line_height;
    if(l2) nui_text(s, &nui_font_small, tx, y, l2, t.text_dim, tw);
    if(button) nui_footer(s, &t, button, NULL, NULL);
    nui_screen_end();
    return true;
}

static void desktop_usb_storage_draw_callback(Canvas* canvas, void* model) {
    DesktopUsbStorageViewModel* m = model;

    canvas_clear(canvas);
    if(usb_storage_draw_hd(m)) return;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, "USB-Storage");
    canvas_draw_line(canvas, 16, 13, 112, 13);

    canvas_set_font(canvas, FontSecondary);

    switch(m->state) {
    case DesktopUsbStorageStateInit:
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Mounting on PC ...");
        break;
    case DesktopUsbStorageStateActive:
        canvas_draw_str_aligned(
            canvas, 64, 22, AlignCenter, AlignCenter, "SD visible as USB drive");
        canvas_set_font(canvas, FontBatteryPercent);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, "Eject from PC first,");
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, "then press Disconnect.");
        canvas_set_font(canvas, FontSecondary);
        elements_button_left(canvas, "Disconnect");
        break;
    case DesktopUsbStorageStateError:
        canvas_draw_str_aligned(
            canvas, 64, 28, AlignCenter, AlignCenter, m->error_msg ? m->error_msg : "Fehler");
        elements_button_left(canvas, "Back");
        break;
    case DesktopUsbStorageStateEjectFirst:
        canvas_draw_str_aligned(
            canvas, 64, 22, AlignCenter, AlignCenter, "PC still uses the drive");
        canvas_set_font(canvas, FontBatteryPercent);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, "Eject it on the PC first.");
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, "Hold Back to force exit.");
        canvas_set_font(canvas, FontSecondary);
        elements_button_left(canvas, "Retry");
        break;
    case DesktopUsbStorageStateEjected:
        canvas_draw_str_aligned(
            canvas, 64, 22, AlignCenter, AlignCenter, "PC ejected the drive");
        canvas_set_font(canvas, FontBatteryPercent);
        canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignCenter, "Safe to disconnect.");
        canvas_set_font(canvas, FontSecondary);
        elements_button_left(canvas, "Disconnect");
        break;
    }
}

static bool desktop_usb_storage_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    DesktopUsbStorageView* usb_storage = context;

    /* Forcing is only offered on the warning screen, so it always follows an
     * explicit "PC still uses the drive" notice. */
    if(event->type == InputTypeLong && event->key == InputKeyBack) {
        bool warning = false;
        with_view_model(
            usb_storage->view,
            DesktopUsbStorageViewModel * model,
            { warning = model->state == DesktopUsbStorageStateEjectFirst; },
            false);
        if(warning) usb_storage->callback(DesktopUsbStorageEventForceExit, usb_storage->context);
        return true;
    }

    if(event->type == InputTypeShort &&
       (event->key == InputKeyBack || event->key == InputKeyUp)) {
        usb_storage->callback(DesktopUsbStorageEventExit, usb_storage->context);
        return true;
    }

    /* Swallow everything else so the desktop underneath doesn't react. */
    return true;
}

View* desktop_usb_storage_get_view(DesktopUsbStorageView* usb_storage) {
    furi_assert(usb_storage);
    return usb_storage->view;
}

DesktopUsbStorageView* desktop_usb_storage_alloc(void) {
    DesktopUsbStorageView* usb_storage = malloc(sizeof(DesktopUsbStorageView));
    usb_storage->view = view_alloc();
    view_allocate_model(
        usb_storage->view, ViewModelTypeLocking, sizeof(DesktopUsbStorageViewModel));
    view_set_context(usb_storage->view, usb_storage);
    view_set_draw_callback(usb_storage->view, desktop_usb_storage_draw_callback);
    view_set_input_callback(usb_storage->view, desktop_usb_storage_input_callback);
    return usb_storage;
}

void desktop_usb_storage_free(DesktopUsbStorageView* usb_storage) {
    furi_assert(usb_storage);
    view_free(usb_storage->view);
    free(usb_storage);
}
