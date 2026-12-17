#pragma once
static inline void nui_screen_background_frame(void) {}
bool nui_screen_is_enabled(void);
#include <nui.h>
NuiSurface* nui_screen_begin(NuiTheme* theme);
void nui_screen_end(void);
