/**
 * @file theme_settings_app.c
 * Settings > Theme: everything about the look in one place (colour profile
 * gallery, background/foreground colours, custom colour, screen scaling,
 * menu look, status bar).
 *
 * Colour changes are applied live and written to the SD card once, when the
 * app closes (or right after the gallery/picker is confirmed) - not on every
 * step of the wheel. Before, each detent queued a settings file write on the
 * SPI bus the display shares, which made fast turning through the colours
 * fragile.
 */
#include <momentum_settings.h>
#include <furi.h>
#include <furi_hal_display.h>
#include <notification/notification_app.h>
#include <gui/modules/variable_item_list.h>
#include <gui/view_dispatcher.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "theme_profiles.h"
#include "theme_gallery.h"
#include "theme_color_picker.h"

typedef enum {
    ThemeViewList,
    ThemeViewGallery,
    ThemeViewPicker,
} ThemeView;

typedef enum {
    ThemeEventOpenGallery = 1,
    ThemeEventOpenPicker,
} ThemeEvent;

/* List rows that react to OK (values_count == 1). */
#define ROW_PROFILE 0
#define ROW_CUSTOM  3

typedef struct {
    NotificationApp* notification;
    ViewDispatcher* view_dispatcher;
    VariableItemList* list;
    ThemeGallery* gallery;
    ThemeColorPicker* picker;
    VariableItem* profile_item;
    VariableItem* bg_item;
    VariableItem* fg_item;
    VariableItem* custom_item;
    /* colours before the gallery/picker opened, for Back */
    uint8_t undo_bg, undo_fg;
    bool dirty; /* colours changed since the last save */
    char hex[10];
} ThemeApp;

/* Fixed palette of UI Background / UI Foreground; order = ui_color_value[]
 * in notification.c, last entry "Spectrum" is the hue-cycle sentinel. */
#define UI_COLOR_COUNT    11
#define UI_COLOR_SPECTRUM (UI_COLOR_COUNT - 1)
static const char* const ui_color_text[UI_COLOR_COUNT] = {
    "Black", "Orange", "Red", "Green", "Blue", "Cyan",
    "Magenta", "Yellow", "White", "Purple", "Spectrum",
};

#define UI_SCALE_COUNT 4
static const char* const ui_scale_text[UI_SCALE_COUNT] = {"HD", "Smooth", "Sharp 2x", "Classic"};
static const uint8_t ui_scale_value[UI_SCALE_COUNT] = {
    FuriHalDisplayScaleHd,
    FuriHalDisplayScaleSmooth,
    FuriHalDisplayScaleSharp,
    FuriHalDisplayScaleClassic,
};
static const char* const ui_menu_look_text[2] = {"Classic", "Native"};
static const char* const ui_status_bar_text[2] = {"Classic", "HD (fixed)"};

static NotificationSettings* settings(ThemeApp* app) {
    return &app->notification->settings;
}

static void apply_colors(ThemeApp* app) {
    notification_apply_ui_color(app->notification);
    app->dirty = true;
}

static void save_if_dirty(ThemeApp* app) {
    if(!app->dirty) return;
    app->dirty = false;
    notification_message_save_settings(app->notification);
}

/* ---- list rows reflect the stored colours -------------------------------- */

static void sync_profile(ThemeApp* app) {
    const int p = theme_profile_current(settings(app));
    variable_item_set_current_value_index(app->profile_item, 0);
    variable_item_set_current_value_text(
        app->profile_item, p < 0 ? "Custom" : theme_profiles[p].name);
}

static void sync_bg(ThemeApp* app) {
    const NotificationSettings* s = settings(app);
    if(s->ui_color_index < UI_COLOR_COUNT) {
        variable_item_set_current_value_index(app->bg_item, s->ui_color_index);
        variable_item_set_current_value_text(app->bg_item, ui_color_text[s->ui_color_index]);
    } else if(s->ui_color_index == UI_COLOR_CUSTOM_INDEX) {
        variable_item_set_current_value_index(app->bg_item, 0);
        variable_item_set_current_value_text(app->bg_item, "Custom");
    } else {
        /* a profile owns the colours; turning switches to the fixed presets */
        variable_item_set_current_value_index(app->bg_item, 1);
        variable_item_set_current_value_text(app->bg_item, "Profile");
    }
}

static void sync_fg(ThemeApp* app) {
    const NotificationSettings* s = settings(app);
    if(s->ui_fg_color_index < UI_COLOR_COUNT) {
        variable_item_set_current_value_index(app->fg_item, s->ui_fg_color_index);
        variable_item_set_current_value_text(app->fg_item, ui_color_text[s->ui_fg_color_index]);
    } else {
        variable_item_set_current_value_index(app->fg_item, 0);
        variable_item_set_current_value_text(app->fg_item, "Profile");
    }
}

static void sync_custom(ThemeApp* app) {
    const NotificationSettings* s = settings(app);
    if(s->ui_custom_color_set) {
        snprintf(app->hex, sizeof(app->hex), "#%06lX", (unsigned long)(s->ui_custom_color & 0xFFFFFF));
        variable_item_set_current_value_text(app->custom_item, app->hex);
    } else {
        variable_item_set_current_value_text(app->custom_item, "Pick");
    }
}

static void sync_all(ThemeApp* app) {
    sync_profile(app);
    sync_bg(app);
    sync_fg(app);
    sync_custom(app);
}

/* ---- list callbacks (run inside the list's model lock: no view switches) - */

static void bg_changed(VariableItem* item) {
    ThemeApp* app = variable_item_get_context(item);
    NotificationSettings* s = settings(app);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(index >= UI_COLOR_COUNT) return;
    s->ui_color_index = index;
    /* leaving a profile: the ink falls back to Black */
    if(s->ui_fg_color_index >= UI_COLOR_COUNT) s->ui_fg_color_index = 0;
    variable_item_set_current_value_text(item, ui_color_text[index]);
    sync_fg(app);
    sync_profile(app);
    apply_colors(app);
}

static void fg_changed(VariableItem* item) {
    ThemeApp* app = variable_item_get_context(item);
    NotificationSettings* s = settings(app);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(index >= UI_COLOR_COUNT) return;
    s->ui_fg_color_index = index;
    /* leaving a profile: the field falls back to Orange */
    if(s->ui_color_index >= UI_COLOR_PROFILE_BASE) s->ui_color_index = 1;
    variable_item_set_current_value_text(item, ui_color_text[index]);
    sync_bg(app);
    sync_profile(app);
    apply_colors(app);
}

static void scale_changed(VariableItem* item) {
    ThemeApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(index >= UI_SCALE_COUNT) return;
    variable_item_set_current_value_text(item, ui_scale_text[index]);
    notification_set_ui_scale_mode(app->notification, ui_scale_value[index]);
}

static void menu_look_changed(VariableItem* item) {
    ThemeApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item) ? 1 : 0;
    variable_item_set_current_value_text(item, ui_menu_look_text[index]);
    notification_set_ui_native_menus(app->notification, index == 1);
}

static void status_bar_changed(VariableItem* item) {
    const uint8_t index = variable_item_get_current_value_index(item) ? 1 : 0;
    variable_item_set_current_value_text(item, ui_status_bar_text[index]);
    momentum_settings_set_hd_statusbar(index == 1);
    momentum_settings_save();
}

static void enter_callback(void* context, uint32_t index) {
    ThemeApp* app = context;
    /* runs inside the list lock: open the screens via custom events */
    if(index == ROW_PROFILE) {
        view_dispatcher_send_custom_event(app->view_dispatcher, ThemeEventOpenGallery);
    } else if(index == ROW_CUSTOM) {
        view_dispatcher_send_custom_event(app->view_dispatcher, ThemeEventOpenPicker);
    }
}

/* ---- gallery ------------------------------------------------------------- */

static void gallery_preview(void* context, uint8_t profile) {
    ThemeApp* app = context;
    NotificationSettings* s = settings(app);
    theme_profile_indices(profile, &s->ui_color_index, &s->ui_fg_color_index);
    notification_apply_ui_color(app->notification);
}

static void gallery_done(void* context, uint8_t profile, bool confirmed) {
    ThemeApp* app = context;
    NotificationSettings* s = settings(app);
    if(confirmed) {
        theme_profile_indices(profile, &s->ui_color_index, &s->ui_fg_color_index);
        app->dirty = true;
    } else {
        s->ui_color_index = app->undo_bg;
        s->ui_fg_color_index = app->undo_fg;
    }
    notification_apply_ui_color(app->notification);
    save_if_dirty(app);
    sync_all(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, ThemeViewList);
}

/* ---- picker -------------------------------------------------------------- */

static void picker_done(void* context, uint32_t rgb, bool confirmed) {
    ThemeApp* app = context;
    NotificationSettings* s = settings(app);
    if(confirmed) {
        s->ui_custom_color = rgb & 0xFFFFFF;
        s->ui_custom_color_set = true;
        s->ui_color_index = UI_COLOR_CUSTOM_INDEX;
        if(s->ui_fg_color_index >= UI_COLOR_COUNT) s->ui_fg_color_index = 0;
        app->dirty = true;
    } else {
        s->ui_color_index = app->undo_bg;
        s->ui_fg_color_index = app->undo_fg;
    }
    /* re-pushes the stored field colour (the picker previewed its own) */
    notification_apply_ui_color(app->notification);
    save_if_dirty(app);
    sync_all(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, ThemeViewList);
}

static bool custom_event(void* context, uint32_t event) {
    ThemeApp* app = context;
    NotificationSettings* s = settings(app);
    app->undo_bg = s->ui_color_index;
    app->undo_fg = s->ui_fg_color_index;
    if(event == ThemeEventOpenGallery) {
        const int p = theme_profile_current(s);
        theme_gallery_set_profile(app->gallery, p < 0 ? 2 : (uint8_t)p);
        if(p < 0) gallery_preview(app, 2); /* start at N8 Night */
        view_dispatcher_switch_to_view(app->view_dispatcher, ThemeViewGallery);
        return true;
    }
    if(event == ThemeEventOpenPicker) {
        /* Spectrum would overwrite the live preview every tick */
        if(s->ui_color_index == UI_COLOR_SPECTRUM) s->ui_color_index = 1;
        if(s->ui_fg_color_index == UI_COLOR_SPECTRUM) s->ui_fg_color_index = 0;
        notification_apply_ui_color(app->notification);
        theme_color_picker_set_color(
            app->picker, s->ui_custom_color_set ? (s->ui_custom_color & 0xFFFFFF) : UI_CUSTOM_DEFAULT_RGB);
        view_dispatcher_switch_to_view(app->view_dispatcher, ThemeViewPicker);
        return true;
    }
    return false;
}

static uint32_t exit_callback(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static ThemeApp* theme_app_alloc(void) {
    ThemeApp* app = malloc(sizeof(ThemeApp));
    memset(app, 0, sizeof(ThemeApp));
    app->notification = furi_record_open(RECORD_NOTIFICATION);

    app->list = variable_item_list_alloc();
    View* list_view = variable_item_list_get_view(app->list);
    view_set_previous_callback(list_view, exit_callback);
    variable_item_list_set_header(app->list, "Theme");
    variable_item_list_set_enter_callback(app->list, enter_callback, app);

    VariableItem* item;
    uint8_t value_index;

    app->profile_item = variable_item_list_add(app->list, "Color Profile", 1, NULL, app);
    app->bg_item =
        variable_item_list_add(app->list, "Background", UI_COLOR_COUNT, bg_changed, app);
    app->fg_item =
        variable_item_list_add(app->list, "Foreground", UI_COLOR_COUNT, fg_changed, app);
    app->custom_item = variable_item_list_add(app->list, "Custom Color", 1, NULL, app);

    if(furi_hal_display_get_h_res() > 128) {
        item = variable_item_list_add(app->list, "Screen Scaling", UI_SCALE_COUNT, scale_changed, app);
        value_index = 0;
        for(uint8_t i = 0; i < UI_SCALE_COUNT; i++) {
            if(ui_scale_value[i] == app->notification->ui_scale_mode) value_index = i;
        }
        variable_item_set_current_value_index(item, value_index);
        variable_item_set_current_value_text(item, ui_scale_text[value_index]);

        item = variable_item_list_add(app->list, "Menu Look", 2, menu_look_changed, app);
        value_index = app->notification->ui_native_menus ? 1 : 0;
        variable_item_set_current_value_index(item, value_index);
        variable_item_set_current_value_text(item, ui_menu_look_text[value_index]);

        item = variable_item_list_add(app->list, "Status Bar", 2, status_bar_changed, app);
        value_index = momentum_settings_get_hd_statusbar() ? 1 : 0;
        variable_item_set_current_value_index(item, value_index);
        variable_item_set_current_value_text(item, ui_status_bar_text[value_index]);
    }
    sync_all(app);

    app->gallery = theme_gallery_alloc();
    theme_gallery_set_callbacks(app->gallery, gallery_preview, gallery_done, app);
    app->picker = theme_color_picker_alloc();
    theme_color_picker_set_callback(app->picker, picker_done, app);

    Gui* gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event);
    view_dispatcher_add_view(app->view_dispatcher, ThemeViewList, list_view);
    view_dispatcher_add_view(app->view_dispatcher, ThemeViewGallery, theme_gallery_get_view(app->gallery));
    view_dispatcher_add_view(app->view_dispatcher, ThemeViewPicker, theme_color_picker_get_view(app->picker));
    view_dispatcher_switch_to_view(app->view_dispatcher, ThemeViewList);
    return app;
}

static void theme_app_free(ThemeApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, ThemeViewList);
    view_dispatcher_remove_view(app->view_dispatcher, ThemeViewGallery);
    view_dispatcher_remove_view(app->view_dispatcher, ThemeViewPicker);
    view_dispatcher_free(app->view_dispatcher);
    variable_item_list_free(app->list);
    theme_gallery_free(app->gallery);
    theme_color_picker_free(app->picker);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    free(app);
}

/* ---- remote apply (Embo Zero Studio) -------------------------------------- */
/* The Studio starts this app over RPC with arguments instead of opening the
 * screens: "studio profile=2 custom=1E90FF scale=3 menus=1 statusbar=1".
 * Every key is optional; profile -1 keeps the colours, custom picks the field
 * colour by hand. LED ring: led=RRGGBB ledbright=0..100 ledeffect=<LedEffect>.
 * Applied and saved at once, then the app ends. */
static bool theme_apply_args(const char* args) {
    if(!args || strncmp(args, "studio", 6) != 0) return false;
    NotificationApp* notification = furi_record_open(RECORD_NOTIFICATION);
    NotificationSettings* s = &notification->settings;
    bool colours = false, leds = false;
    const char* p = args + 6;
    while(*p) {
        while(*p == ' ' || *p == ';') p++;
        if(!*p) break;
        char key[16] = {0};
        size_t k = 0;
        while(*p && *p != '=' && *p != ' ' && k < sizeof(key) - 1) key[k++] = *p++;
        if(*p != '=') {
            while(*p && *p != ' ') p++;
            continue;
        }
        p++;
        char* end = NULL;
        if(!strcmp(key, "led")) {
            const unsigned long rgb = strtoul(p, &end, 16);
            if(end != p) {
                s->led_color = rgb & 0xFFFFFF;
                leds = true;
            }
        } else if(!strcmp(key, "custom")) {
            const unsigned long rgb = strtoul(p, &end, 16);
            if(end != p) {
                s->ui_custom_color = rgb & 0xFFFFFF;
                s->ui_custom_color_set = true;
                s->ui_color_index = UI_COLOR_CUSTOM_INDEX;
                if(s->ui_fg_color_index >= UI_COLOR_COUNT) s->ui_fg_color_index = 0;
                colours = true;
            }
        } else {
            const long v = strtol(p, &end, 10);
            if(end != p) {
                if(!strcmp(key, "profile") && v >= 0 && v < THEME_PROFILE_COUNT) {
                    theme_profile_indices((uint8_t)v, &s->ui_color_index, &s->ui_fg_color_index);
                    colours = true;
                } else if(!strcmp(key, "scale") && v >= 0 && v < FuriHalDisplayScaleCount &&
                          furi_hal_display_get_h_res() > 128) {
                    /* FuriHalDisplayScaleMode value, as "theme" property display.scale */
                    notification_set_ui_scale_mode(notification, (uint8_t)v);
                } else if(!strcmp(key, "menus") && furi_hal_display_get_h_res() > 128) {
                    notification_set_ui_native_menus(notification, v != 0);
                } else if(!strcmp(key, "ledbright") && v >= 0 && v <= 100) {
                    s->led_brightness = v / 100.0f;
                    leds = true;
                } else if(!strcmp(key, "ledeffect") && v >= 0 && v < LedEffectCount) {
                    s->led_effect = (uint8_t)v;
                    leds = true;
                } else if(!strcmp(key, "statusbar") && furi_hal_display_get_h_res() > 128) {
                    momentum_settings_set_hd_statusbar(v != 0);
                    momentum_settings_save();
                }
            }
        }
        p = end && end != p ? end : p;
        while(*p && *p != ' ' && *p != ';') p++;
    }
    if(colours) notification_apply_ui_color(notification);
    if(leds) notification_apply_led_color(notification);
    if(colours || leds) notification_message_save_settings(notification);
    furi_record_close(RECORD_NOTIFICATION);
    return true;
}

int32_t theme_settings_app(void* p) {
    if(theme_apply_args(p)) return 0;
    ThemeApp* app = theme_app_alloc();
    view_dispatcher_run(app->view_dispatcher);
    save_if_dirty(app);
    theme_app_free(app);
    return 0;
}
