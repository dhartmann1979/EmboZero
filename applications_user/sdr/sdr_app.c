/* SDR: receiver app for all radios of the LilyGo T-Embed CC1101, modelled on
 * OpenWebRX+ (waterfall + decoders), on a 128x64 screen.
 *
 *   Spektrum   CC1101 (Sub-GHz), nRF24, ESP32-SDR, 2.4 GHz combined, Wi-Fi
 *   Decoder    POCSAG (CC1101), Meshtastic and MeshCore (external LoRa node)
 *   Mehr       starts the dedicated decoder apps on the SD card: rtl_433,
 *              weather stations, wM-Bus meters, car key fobs
 *
 * Controls (T-Embed): turn = Up/Down, press = OK, press+turn = Left/Right,
 * key button = Back. */
#include "rf_spectrum.h"
#include "decoder_view.h"

#include <esp_sdr/esp_sdr.h>
#include <loader/loader.h>
#include <power/power_service/power.h>
#include <storage/storage.h>
#include <string.h>

#define TAG "Sdr"

/* menu indices */
#define MENU_DECODER 10
#define MENU_LAUNCH  20
#define MENU_SETTINGS 30
#define MENU_HELP    31
#define MENU_SCANNER 40

typedef struct {
    const char* label;
    const char* path;
} Launcher;

static const Launcher launchers[] = {
    {"rtl_433 Sensoren", EXT_PATH("apps/SubGhz/rtl433.fap")},
    {"Wetterstationen", EXT_PATH("apps/SubGhz/weather_station.fap")},
    {"wM-Bus Zaehler", EXT_PATH("apps/SubGhz/wmbuster.fap")},
    {"Kfz-Funkschluessel", EXT_PATH("apps/SubGhz/proto_pirate.fap")},
    {"Sub-GHz Analyzer", EXT_PATH("apps/SubGhz/sub_analyzer.fap")},
};

static const char* const decoder_names[DecoderCount] = {
    "POCSAG-Pager",
    "Meshtastic",
    "MeshCore",
};

static const char* const decoder_hints[DecoderCount] = {
    "Warte auf POCSAG ...\nLinks/Rechts: Frequenz",
    "Warte auf Pakete ...",
    "Warte auf Pakete ...",
};

static const char help_text[] =
    "SDR fuer den T-Embed\n"
    "\n"
    "SPEKTRUM\n"
    "Drehen: Marker. Druecken: Ansicht (Live, Peak, Wasserfall, Split). "
    "Druecken+Drehen: Band (CC1101). Auf dem Farbdisplay in voller Aufloesung "
    "(256 Messpunkte, Farb-Wasserfall).\n"
    "\n"
    "PROTOKOLL-SCANNER\n"
    "Springt ueber 433, 868, 315 und 915 MHz (OOK und FSK) und erkennt alle "
    "Protokolle von Sub-GHz > Lesen. Prozent = wie sicher (wie oft gleich "
    "empfangen). Unbekannte Signale mit Pulsbreiten. Druecken: Details mit Pulsbild, "
    "lang Druecken: als .sub speichern. Druecken+Drehen: Band fest / Auto.\n"
    "\n"
    "POCSAG\n"
    "Funkrufe mit 512/1200/2400 Baud, automatisch erkannt, BCH-Fehlerkorrektur. "
    "Links/Rechts: DAPNET 439,9875 / e*Message 466,075 / 466,230 MHz. "
    "Lang Links/Rechts: 12,5 kHz Schritte.\n"
    "\n"
    "MESHTASTIC / MESHCORE\n"
    "LoRa kann der CC1101 nicht empfangen. Die App liest einen eigenen LoRa-Knoten "
    "aus: per WLAN (Meshtastic Port 4403, MeshCore WLAN-Companion Port 5000) oder "
    "am UART-Anschluss GPIO43/44 (nur Firmware-Profil externer UART). "
    "IP-Adresse unter Einstellungen.\n"
    "\n"
    "PROTOKOLL\n"
    "Alle Meldungen landen in apps_data/sdr/*.csv.\n"
    "\n"
    "Bedienung Decoder: Drehen blaettert, Druecken zeigt die ganze Meldung.";

/* ------------------------------------------------------------- decoders */

static void decoder_key(void* context, InputKey key, InputType type) {
    RfSpectrumApp* app = context;
    const int8_t dir = key == InputKeyRight ? 1 : -1;
    app->dec_key = (type == InputTypeShort) ? dir : (int8_t)(dir * 2);
}

static void decoder_stop(void* context) {
    RfSpectrumApp* app = context;
    if(!app->dec_worker) return;
    app->dec_run = false;
    furi_thread_join(app->dec_worker);
    furi_thread_free(app->dec_worker);
    app->dec_worker = NULL;
    sdr_settings_save(&app->settings); /* last POCSAG frequency */
}

static void decoder_start(RfSpectrumApp* app, DecoderId id) {
    app->decoder = id;
    app->dec_key = 0;
    decoder_view_reset(app->decoder_view, decoder_names[id], decoder_hints[id]);
    app->dec_run = true;
    app->dec_worker = furi_thread_alloc_ex(
        "SdrDecoder",
        id == DecoderPocsag ? 6 * 1024 : 8 * 1024,
        id == DecoderPocsag ? pocsag_worker : mesh_worker,
        app);
    furi_thread_start(app->dec_worker);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewDecoder);
}

/* -------------------------------------------------------------- launcher */

static void launch(RfSpectrumApp* app, const Launcher* l) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool present = storage_file_exists(storage, l->path);
    furi_record_close(RECORD_STORAGE);
    if(!present) {
        dialog_ex_reset(app->dialog);
        dialog_ex_set_header(app->dialog, l->label, 64, 2, AlignCenter, AlignTop);
        dialog_ex_set_text(
            app->dialog, "App fehlt auf der\nSD-Karte (apps/SubGhz)", 64, 32, AlignCenter, AlignCenter);
        dialog_ex_set_left_button_text(app->dialog, "Zurueck");
        dialog_ex_set_right_button_text(app->dialog, NULL);
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewDialog);
        return;
    }
    /* the loader starts it as soon as the SDR app has closed */
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_enqueue_launch(loader, l->path, NULL, LoaderDeferredLaunchFlagGui);
    furi_record_close(RECORD_LOADER);
    view_dispatcher_stop(app->view_dispatcher);
}

/* -------------------------------------------------------------- settings */

static const char* const link_names[MeshLinkCount] = {"WLAN", "UART"};

static void link_changed(VariableItem* item) {
    RfSpectrumApp* app = variable_item_get_context(item);
    const uint8_t i = variable_item_get_current_value_index(item);
    app->settings.mesh_link = i;
    variable_item_set_current_value_text(item, link_names[i]);
    sdr_settings_save(&app->settings);
}

static void baud_changed(VariableItem* item) {
    RfSpectrumApp* app = variable_item_get_context(item);
    const uint8_t i = variable_item_get_current_value_index(item);
    app->settings.mesh_baud = i;
    char text[12];
    snprintf(text, sizeof(text), "%lu", (unsigned long)sdr_mesh_baud(i));
    variable_item_set_current_value_text(item, text);
    sdr_settings_save(&app->settings);
}

static void log_changed(VariableItem* item) {
    RfSpectrumApp* app = variable_item_get_context(item);
    app->settings.log_to_sd = variable_item_get_current_value_index(item) != 0;
    variable_item_set_current_value_text(item, app->settings.log_to_sd ? "An" : "Aus");
    sdr_settings_save(&app->settings);
}

static void settings_build(RfSpectrumApp* app);

static void host_entered(void* context) {
    RfSpectrumApp* app = context;
    char* dst = app->text_target == DecoderMeshcore ? app->settings.meshcore_host :
                                                      app->settings.meshtastic_host;
    snprintf(dst, SDR_HOST_LEN, "%s", app->text_buf);
    sdr_settings_save(&app->settings);
    settings_build(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSettings);
}

static void settings_enter(void* context, uint32_t index) {
    RfSpectrumApp* app = context;
    if(index != 2 && index != 3) return;
    app->text_target = index == 2 ? DecoderMeshtastic : DecoderMeshcore;
    const char* cur = index == 2 ? app->settings.meshtastic_host : app->settings.meshcore_host;
    snprintf(app->text_buf, sizeof(app->text_buf), "%s", cur);
    text_input_reset(app->text_input);
    text_input_set_header_text(
        app->text_input, index == 2 ? "Meshtastic-IP[:Port]" : "MeshCore-IP[:Port]");
    text_input_set_result_callback(
        app->text_input, host_entered, app, app->text_buf, sizeof(app->text_buf), false);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewTextInput);
}

static void settings_build(RfSpectrumApp* app) {
    VariableItemList* list = app->settings_list;
    variable_item_list_reset(list);
    VariableItem* item;
    char text[16];

    item = variable_item_list_add(list, "Mesh-Verbindung", MeshLinkCount, link_changed, app);
    variable_item_set_current_value_index(item, app->settings.mesh_link);
    variable_item_set_current_value_text(item, link_names[app->settings.mesh_link]);

    item = variable_item_list_add(list, "UART-Baud", sdr_mesh_baud_count(), baud_changed, app);
    variable_item_set_current_value_index(item, app->settings.mesh_baud);
    snprintf(text, sizeof(text), "%lu", (unsigned long)sdr_mesh_baud(app->settings.mesh_baud));
    variable_item_set_current_value_text(item, text);

    item = variable_item_list_add(list, "Meshtastic-IP", 1, NULL, app);
    variable_item_set_current_value_text(
        item, app->settings.meshtastic_host[0] ? app->settings.meshtastic_host : "--");

    item = variable_item_list_add(list, "MeshCore-IP", 1, NULL, app);
    variable_item_set_current_value_text(
        item, app->settings.meshcore_host[0] ? app->settings.meshcore_host : "--");

    item = variable_item_list_add(list, "SD-Protokoll", 2, log_changed, app);
    variable_item_set_current_value_index(item, app->settings.log_to_sd ? 1 : 0);
    variable_item_set_current_value_text(item, app->settings.log_to_sd ? "An" : "Aus");

    variable_item_list_set_enter_callback(list, settings_enter, app);
}

/* ------------------------------------------------------------------ menu */

static void dialog_result(DialogExResult result, void* context) {
    RfSpectrumApp* app = context;
    if(result == DialogExResultRight) {
        esp_sdr_arm_for_next_boot();
        Power* power = furi_record_open(RECORD_POWER);
        power_reboot(power, PowerBootModeNormal);
        furi_record_close(RECORD_POWER);
    } else {
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewMenu);
    }
}

static void menu_callback(void* context, uint32_t index) {
    RfSpectrumApp* app = context;
    if(index < SourceCount) {
        app->source = (SourceId)index;
        if((index == SourceEspSdr || index == SourceCombined24) &&
           esp_sdr_get_state() == EspSdrStateNeedsReboot) {
            dialog_ex_reset(app->dialog);
            dialog_ex_set_header(app->dialog, "ESP32-SDR", 64, 2, AlignCenter, AlignTop);
            dialog_ex_set_text(
                app->dialog,
                "Braucht 64 KB RAM bis\nzum naechsten Neustart.\nJetzt neu starten?",
                64,
                34,
                AlignCenter,
                AlignCenter);
            dialog_ex_set_left_button_text(app->dialog, "Zurueck");
            dialog_ex_set_right_button_text(app->dialog, "Neustart");
            dialog_ex_set_result_callback(app->dialog, dialog_result);
            dialog_ex_set_context(app->dialog, app);
            view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewDialog);
            return;
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSpectrum);
    } else if(index >= MENU_DECODER && index < MENU_DECODER + DecoderCount) {
        decoder_start(app, (DecoderId)(index - MENU_DECODER));
    } else if(index >= MENU_LAUNCH && index < MENU_LAUNCH + COUNT_OF(launchers)) {
        launch(app, &launchers[index - MENU_LAUNCH]);
    } else if(index == MENU_SCANNER) {
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewScanner);
    } else if(index == MENU_SETTINGS) {
        settings_build(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSettings);
    } else if(index == MENU_HELP) {
        view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewHelp);
    }
}

static uint32_t exit_previous(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t menu_previous(void* context) {
    UNUSED(context);
    return SdrViewMenu;
}

static uint32_t settings_previous(void* context) {
    UNUSED(context);
    return SdrViewSettings;
}

int32_t sdr_app(void* p) {
    UNUSED(p);
    RfSpectrumApp* app = calloc(1, sizeof(RfSpectrumApp));
    app->sdr_rate = EspSdrRate40M;
    sdr_settings_load(&app->settings);

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "SDR");
    for(uint32_t i = 0; i < SourceCount; i++) {
        submenu_add_item(app->menu, spectrum_source_name((SourceId)i), i, menu_callback, app);
    }
    submenu_add_item(app->menu, "Protokoll-Scanner", MENU_SCANNER, menu_callback, app);
    submenu_add_item(app->menu, "POCSAG-Pager", MENU_DECODER + DecoderPocsag, menu_callback, app);
    submenu_add_item(app->menu, "Meshtastic (LoRa)", MENU_DECODER + DecoderMeshtastic, menu_callback, app);
    submenu_add_item(app->menu, "MeshCore (LoRa)", MENU_DECODER + DecoderMeshcore, menu_callback, app);
    for(uint32_t i = 0; i < COUNT_OF(launchers); i++) {
        char label[32];
        snprintf(label, sizeof(label), "> %s", launchers[i].label);
        submenu_add_item(app->menu, label, MENU_LAUNCH + i, menu_callback, app);
    }
    submenu_add_item(app->menu, "Einstellungen", MENU_SETTINGS, menu_callback, app);
    submenu_add_item(app->menu, "Hilfe", MENU_HELP, menu_callback, app);
    view_set_previous_callback(submenu_get_view(app->menu), exit_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewMenu, submenu_get_view(app->menu));

    app->view = spectrum_view_alloc(app);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewSpectrum, app->view);

    app->scanner_view = scanner_view_alloc(app);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewScanner, app->scanner_view);

    app->dialog = dialog_ex_alloc();
    dialog_ex_set_result_callback(app->dialog, dialog_result);
    dialog_ex_set_context(app->dialog, app);
    view_set_previous_callback(dialog_ex_get_view(app->dialog), menu_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewDialog, dialog_ex_get_view(app->dialog));

    app->decoder_view = decoder_view_alloc();
    decoder_view_set_key_callback(app->decoder_view, decoder_key, app);
    decoder_view_set_exit_callback(app->decoder_view, decoder_stop, app);
    view_set_previous_callback(app->decoder_view, menu_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewDecoder, app->decoder_view);

    app->settings_list = variable_item_list_alloc();
    View* settings_view = variable_item_list_get_view(app->settings_list);
    view_set_previous_callback(settings_view, menu_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewSettings, settings_view);

    app->text_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text_input), settings_previous);
    view_dispatcher_add_view(
        app->view_dispatcher, SdrViewTextInput, text_input_get_view(app->text_input));

    app->help = widget_alloc();
    widget_add_text_scroll_element(app->help, 0, 0, 128, 64, help_text);
    view_set_previous_callback(widget_get_view(app->help), menu_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewHelp, widget_get_view(app->help));

    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewMenu);
    view_dispatcher_run(app->view_dispatcher);

    /* exit callbacks have stopped the workers when their views were left */
    decoder_stop(app);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewSpectrum);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewDialog);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewDecoder);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewSettings);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewHelp);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewScanner);
    scanner_view_free(app);
    submenu_free(app->menu);
    view_free(app->view);
    dialog_ex_free(app->dialog);
    decoder_view_free(app->decoder_view);
    variable_item_list_free(app->settings_list);
    text_input_free(app->text_input);
    widget_free(app->help);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    sdr_settings_save(&app->settings);
    free(app);
    return 0;
}
