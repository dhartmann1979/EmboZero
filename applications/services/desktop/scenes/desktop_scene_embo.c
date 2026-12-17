#include "../desktop_i.h"
#include "../views/desktop_view_embo.h"
#include "desktop_scene.h"

/* Embo pet screen, opened with Right on the desktop (when no favourite app is
 * set for it). */
static void desktop_scene_embo_callback(DesktopEvent event, void* context) {
    Desktop* desktop = context;
    view_dispatcher_send_custom_event(desktop->view_dispatcher, event);
}

void desktop_scene_embo_on_enter(void* context) {
    Desktop* desktop = context;
    desktop_embo_view_set_callback(desktop->embo_view, desktop_scene_embo_callback, desktop);
    view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdEmbo);
}

bool desktop_scene_embo_on_event(void* context, SceneManagerEvent event) {
    Desktop* desktop = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == DesktopEmboEventExit) {
        scene_manager_search_and_switch_to_previous_scene(desktop->scene_manager, DesktopSceneMain);
        return true;
    }
    return false;
}

void desktop_scene_embo_on_exit(void* context) {
    UNUSED(context);
}
