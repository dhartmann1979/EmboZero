/**
 * @file nui_screen.h
 * Glue between GUI views and the native 16-bit renderer.
 *
 * A view that supports native drawing calls nui_screen_begin() at the top of
 * its draw callback. If it returns a surface, the view paints it with nui_*,
 * leaves the mono canvas cleared and calls nui_screen_end(). Otherwise it
 * draws its classic 128x64 UI as before.
 */
#pragma once
#include "nui.h"
#include "nui_list.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Native menus on/off (Settings > Sound & Display > Menu Style). */
void nui_screen_set_enabled(bool enabled);
bool nui_screen_is_enabled(void);

/** Start a native frame: returns the panel-sized backdrop surface and fills
 *  `theme`, or NULL when native drawing is off/unavailable. */
NuiSurface* nui_screen_begin(NuiTheme* theme);
/** Finish the frame: the whole surface is sent with the next commit. */
void nui_screen_end(void);
/** Paint only the profile background into the backdrop (for classic mono
 *  screens) and request it; no-op unless native look + Smooth scaling. */
void nui_screen_background_frame(void);
/** Forget the last native frame (someone else drew into the backdrop). */
void nui_screen_invalidate(void);

/** Rows the HD status bar takes above the surface of the last nui_screen_begin(). */
int nui_screen_top(void);

#ifdef __cplusplus
}
#endif
