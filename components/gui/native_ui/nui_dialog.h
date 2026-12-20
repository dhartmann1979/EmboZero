#pragma once
#include "nui.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Native HD dialog (dialog_ex, popup): wrapped header and text, pill buttons
 *  and an optional picture in a slot on the left (text on the right). */
typedef struct {
    const char* header;
    const char* text;
    const char* left;
    const char* center;
    const char* right;
    bool center_text; /* centre the lines (dialogs without a picture) */
    /* colour picture (Embo sprite), shrunk to fit its slot */
    const uint16_t* pic_rgb;
    const uint8_t* pic_alpha;
    int pic_w, pic_h;
    /* or a picture the caller draws itself (mono icon on the HD canvas):
     * its size in surface pixels; nui_dialog_draw() returns where it goes */
    int pic_ext_w, pic_ext_h;
    int pic_out_x, pic_out_y; /* out: top-left of the external picture, -1 if left out */
} NuiDialog;

/** Draws the dialog; fills d->pic_out_* for an external picture. */
void nui_dialog_draw(NuiSurface* s, const NuiTheme* t, NuiDialog* d);
/** Pill button with a ‹ / › / ● marker; returns its width. side: -1 left, 0 centre, 1 right. */
int nui_pill(NuiSurface* s, const NuiTheme* t, int x, int y, const char* label, int side, bool primary);

/** Word-wrapped text: draws at most max_lines lines inside width w and
 *  returns the number of lines (draw=false only measures). */
int nui_text_wrap(
    NuiSurface* s,
    const NuiFont* f,
    int x,
    int y,
    int w,
    const char* utf8,
    uint16_t c,
    int max_lines,
    bool center,
    bool draw);

#ifdef __cplusplus
}
#endif
