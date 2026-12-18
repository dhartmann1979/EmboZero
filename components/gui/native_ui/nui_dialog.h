#pragma once
#include "nui.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Native HD dialog (dialog_ex, popup): wrapped header and text, pill buttons.
 *  A picture stays on the mono canvas; avoid_x0..avoid_x1 (surface pixels) is
 *  the column it takes, the text uses the wider side next to it. */
typedef struct {
    const char* header;
    const char* text;
    const char* left;
    const char* center;
    const char* right;
    int avoid_x0, avoid_x1; /* both 0: no picture */
    bool center_text; /* centre the lines (dialogs without a picture) */
} NuiDialog;

/** True if the picture leaves a text column of at least 110 px (else keep the classic layout). */
bool nui_dialog_fits(const NuiDialog* d, int surface_w);

void nui_dialog_draw(NuiSurface* s, const NuiTheme* t, const NuiDialog* d);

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
