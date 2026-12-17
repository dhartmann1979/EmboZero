#pragma once

#include <gui/view.h>
#include "desktop_events.h"

/* Embo pet screen: needs (food, mood, energy) and care actions. */
typedef struct DesktopEmboView DesktopEmboView;
typedef void (*DesktopEmboViewCallback)(DesktopEvent event, void* context);

DesktopEmboView* desktop_embo_view_alloc(void);
void desktop_embo_view_free(DesktopEmboView* view);
View* desktop_embo_view_get_view(DesktopEmboView* view);
void desktop_embo_view_set_callback(
    DesktopEmboView* view,
    DesktopEmboViewCallback callback,
    void* context);
/* Register the colour pictures for the HD canvas (once at start). */
void desktop_embo_view_register_sprites(void);
