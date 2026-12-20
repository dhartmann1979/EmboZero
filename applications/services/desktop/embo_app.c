/* "Embo" in the main menu: Embo's care screen (feed, pet, play, sleep) as its
 * own app, so the pet is reachable without the desktop's Right key.
 *
 * It lives in the desktop app's folder because it reuses the desktop's Embo
 * view and pet state (embo_pet.c, mutex protected); the manifest entry "embo"
 * in application.fam has no sources of its own. */
#include "embo_pet.h"
#include "views/desktop_view_embo.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>

enum {
    EmboAppViewPet,
};

static void embo_app_view_callback(DesktopEvent event, void* context) {
    ViewDispatcher* view_dispatcher = context;
    if(event == DesktopEmboEventExit) view_dispatcher_stop(view_dispatcher);
}

int32_t embo_app(void* p) {
    UNUSED(p);
    embo_pet_init(); /* no-op once the desktop has started it */

    Gui* gui = furi_record_open(RECORD_GUI);
    ViewDispatcher* view_dispatcher = view_dispatcher_alloc();
    DesktopEmboView* pet_view = desktop_embo_view_alloc();
    desktop_embo_view_set_callback(pet_view, embo_app_view_callback, view_dispatcher);

    view_dispatcher_add_view(
        view_dispatcher, EmboAppViewPet, desktop_embo_view_get_view(pet_view));
    view_dispatcher_attach_to_gui(view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(view_dispatcher, EmboAppViewPet);
    view_dispatcher_run(view_dispatcher);

    view_dispatcher_remove_view(view_dispatcher, EmboAppViewPet);
    view_dispatcher_free(view_dispatcher);
    desktop_embo_view_free(pet_view);
    furi_record_close(RECORD_GUI);
    return 0;
}
