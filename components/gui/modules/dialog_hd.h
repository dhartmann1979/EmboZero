/**
 * @file dialog_hd.h
 * Shared native HD drawing for dialog_ex and popup: text, pill buttons and
 * the picture in its own slot (Embo colour sprite, or the mono icon smoothed
 * by the HD canvas).
 */
#pragma once
#include "../canvas.h"
#include <nui_dialog.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Draw d natively with `icon` (may be NULL) as its picture.
 *  Returns false when native drawing is off (classic layout then). */
bool dialog_hd_draw(Canvas* canvas, NuiDialog* d, const Icon* icon);

#ifdef __cplusplus
}
#endif
