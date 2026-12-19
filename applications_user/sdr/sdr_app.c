/* SDR: receiver app for all radios of the LilyGo T-Embed CC1101, modelled on
 * OpenWebRX+ (waterfall + decoders), on a 128x64 screen.
 *
 *   Spektrum   CC1101 (Sub-GHz), nRF24, ESP32-SDR, 2.4 GHz combined, Wi-Fi
 *   Decoder    POCSAG (CC1101), Meshtastic and MeshCore (external LoRa node)
 *   Mehr       starts the dedicated decoder apps on the SD card: rtl_433,
 *              weather stations, wM-Bus meters, car key fobs
 *
 * Controls (T-Embed): turn = Up/Down, press = OK, press+turn = Left/Right,
 * key button = Back. OK in every screen opens its settings (OK menu). */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "scanner.h"

#include <furi_hal_subghz.h>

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
    "DMR / dPMR",
    "BLE-Geraete",
    "2,4-GHz-Geraete",
};

static const char* const decoder_hints[DecoderCount] = {
    "Warte auf POCSAG ...\nLinks/Rechts: Frequenz",
    "Warte auf Pakete ...",
    "Warte auf Pakete ...",
    "Warte auf DMR/dPMR ...\nOK: Menue (Kanalliste), Links/Rechts: Kanal",
    "Suche BLE-Geraete (ESP32) ...",
    "Suche Tastaturen/Maeuse (nRF24) ...",
};

static RfSpectrumApp* g_app; /* one SDR app at a time; for the settings callbacks */

static const char help_text[] =
    "SDR fuer den T-Embed\n"
    "\n"
    "SPEKTRUM\n"
    "Drehen: Marker. Druecken: OK-Menue. Lang Druecken: Ansicht (Live, Peak, Wasserfall, Split). "
    "Druecken+Drehen: Band (CC1101). Auf dem Farbdisplay in voller Aufloesung "
    "(256 Messpunkte, Farb-Wasserfall).\n"
    "\n"
    "PROTOKOLL-SCANNER\n"
    "Springt ueber 433, 868, 315 und 915 MHz (OOK und FSK) und erkennt alle "
    "Protokolle von Sub-GHz > Lesen. Prozent = wie sicher (wie oft gleich "
    "empfangen). Unbekannte Signale mit Pulsbreiten. Lang Druecken: Details mit Pulsbild, "
    "in den Details lang Druecken: als .sub speichern. Druecken+Drehen: Band fest / Auto.\n"
    "\n"
    "POCSAG\n"
    "Funkrufe mit 512/1200/2400 Baud, automatisch erkannt, BCH-Fehlerkorrektur. "
    "Links/Rechts: DAPNET 439,9875 / e*Message 466,075 / 466,230 MHz. "
    "Lang Links/Rechts: 12,5 kHz Schritte.\n"
    "\n"
    "DMR\n"
    "70-cm-DMR mit dem CC1101 (4-FSK, 4800 Baud): Repeater/Hotspot (beide Zeitschlitze) und "
    "Direktbetrieb. Zeigt TG bzw. Privatruf, DMR-ID, Farbcode, Zeitschlitz, Dauer und Bitfehler. "
    "Sprache ueber den N8-Vocoder auf dem Lautsprecher. Farbcode- und Zeitschlitz-Filter im OK-Menue.\n"
    "\n"
    "dPMR\n"
    "dPMR446 (32 Kanaele, 6,25 kHz) und andere dPMR-Frequenzen: Ruf-ID, Absender-ID, Kanalcode, "
    "Sprache ueber den N8-Vocoder. Kanalliste (Amateurfunk-DMR, DMR446, dPMR446) im OK-Menue unter "
    "Kanal: OK oeffnet die Liste. Fuer freie Frequenzen die Betriebsart DMR/dPMR waehlen.\n"
    "\n"
    "BLE-GERAETE\n"
    "Passiver BLE-Scan mit dem ESP32 (sendet nichts): Hersteller, iBeacon/Eddystone, "
    "Sensoren (BTHome, Xiaomi/ATC, Govee, Ruuvi), Tracker (AirTag/FindMy, SmartTag, Tile, "
    "Google-Finder) mit Pegel. Tracker-Ton im OK-Menue.\n"
    "\n"
    "2,4 GHZ TASTATUR/MAUS\n"
    "nRF24 im Lauschmodus (nur Empfang): findet Enhanced-ShockBurst-Geraete wie Logitech "
    "Unifying, Microsoft-Funkmaeuse und Presenter. Zeigt Adresse, Kanal und Paketzahl.\n"
    "\n"
    "OK-MENUE\n"
    "In jedem Bildschirm oeffnet Druecken die Einstellungen dieses Bildschirms "
    "(Frequenz, Filter, Audio, Lautstaerke, Squelch ...). Lang Druecken: Ansicht bzw. "
    "ganze Meldung.\n"
    "\n"
    "MITHOEREN\n"
    "Spektrum CC1101, OK-Menue > Mithoeren FM/AM: der Empfaenger bleibt auf der "
    "Markerfrequenz, der Demodulator geht auf den Lautsprecher (FM begrenzt). Squelch "
    "schaltet unter dem Pegel stumm.\n"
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
    "Bedienung Decoder: Drehen blaettert, Druecken: OK-Menue, lang Druecken zeigt die ganze Meldung.";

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
    sdr_audio_stop();
    sdr_settings_save(&app->settings); /* last frequencies */
}

static FuriThreadCallback decoder_entry(DecoderId id) {
    switch(id) {
    case DecoderPocsag:
        return pocsag_worker;
    case DecoderDmr:
        return dmr_worker;
    case DecoderBle:
        return ble_worker;
    case DecoderNrf24:
        return nrf24_sniff_worker;
    default:
        return mesh_worker;
    }
}

/* Starts the worker of app->decoder (screen and messages stay). */
static void decoder_run(RfSpectrumApp* app) {
    if(app->dec_worker) return;
    app->dec_key = 0;
    app->dec_run = true;
    /* audio first: the worker queues tones and voice from its first message on */
    sdr_audio_start(app);
    sdr_audio_set_volume(app->settings.volume);
    app->dec_worker = furi_thread_alloc_ex(
        "SdrDecoder", app->decoder == DecoderPocsag ? 6 * 1024 : 8 * 1024, decoder_entry(app->decoder), app);
    furi_thread_start(app->dec_worker);
}

static void decoder_start(RfSpectrumApp* app, DecoderId id) {
    app->decoder = id;
    decoder_view_reset(app->decoder_view, decoder_names[id], decoder_hints[id]);
    decoder_run(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewDecoder);
}

static void decoder_ok(void* context) {
    sdr_open_settings(context, SdrCtxDecoder);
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

/* Every setting of the app. The OK menu of a screen shows the ones that belong to it; the main menu's
 * "Einstellungen" shows all of them. */
typedef enum {
    OptVolume,
    OptBeep,
    OptLog,
    /* spectrum */
    OptSpecMode,
    OptCcBand,
    OptListen,
    OptSquelch,
    OptSpecAvg,
    OptSpecPeak,
    OptSpecRange,
    OptWfSpeed,
    OptMarkerStep,
    /* scanner */
    OptScanBand,
    /* POCSAG */
    OptPocsagFreq,
    OptPocsagPreset,
    OptPocsagBaud,
    OptPocsagTone,
    /* DMR */
    OptDmrFreq,
    OptDmrPreset,
    OptDmrProto,
    OptDmrStep,
    OptDmrCc,
    OptDmrTs,
    OptDmrVoice,
    OptDmrData,
    OptDmrRaw,
    /* LoRa nodes */
    OptMeshLink,
    OptMeshBaud,
    OptMeshtasticIp,
    OptMeshcoreIp,
    OptCount,
} OptId;

static const char* const opt_labels[OptCount] = {
    [OptVolume] = "Lautstaerke",
    [OptBeep] = "Signalton",
    [OptLog] = "SD-Protokoll",
    [OptSpecMode] = "Ansicht",
    [OptCcBand] = "Band CC1101",
    [OptListen] = "Mithoeren",
    [OptSquelch] = "Squelch",
    [OptSpecAvg] = "Mittelung",
    [OptSpecPeak] = "Peak halten",
    [OptSpecRange] = "Skala",
    [OptWfSpeed] = "Wasserfall",
    [OptMarkerStep] = "Marker-Schritt",
    [OptScanBand] = "Scanner-Band",
    [OptPocsagFreq] = "POCSAG Frequenz",
    [OptPocsagPreset] = "POCSAG Kanal",
    [OptPocsagBaud] = "POCSAG Baud",
    [OptPocsagTone] = "Nur-Ton-Rufe",
    [OptDmrFreq] = "DMR/dPMR Frequenz",
    [OptDmrPreset] = "Kanal (OK: Liste)",
    [OptDmrProto] = "Betriebsart",
    [OptDmrStep] = "DMR Raster",
    [OptDmrCc] = "Farbcode",
    [OptDmrTs] = "Zeitschlitz",
    [OptDmrVoice] = "DMR Sprache",
    [OptDmrData] = "DMR Daten/CSBK",
    [OptDmrRaw] = "Rohdaten 30 s (SD)",
    [OptMeshLink] = "Mesh-Verbindung",
    [OptMeshBaud] = "UART-Baud",
    [OptMeshtasticIp] = "Meshtastic-IP",
    [OptMeshcoreIp] = "MeshCore-IP",
};

#define FREQ_CENTER 128 /* frequency items: index 128 = current value, one detent = one channel step */
#define MAX_ITEMS   OptCount

static OptId g_items[MAX_ITEMS];
static uint8_t g_item_count;

static const char* const on_off[2] = {"Aus", "An"};
static const char* const mode_names_long[4] = {"Live", "Peak", "Wasserfall", "Split"};
static const char* const listen_names[ListenCount] = {"Aus", "FM", "AM"};
static const char* const avg_names[4] = {"Aus", "2x", "4x", "8x"};
static const char* const peak_names[3] = {"Fest", "Langsam", "Schnell"};
static const char* const range_names[4] = {"Auto", "-110..-30", "-120..-20", "-100..-60"};
static const char* const wf_names[3] = {"Schnell", "Mittel", "Langsam"};
static const char* const step_names[4] = {"1", "2", "4", "8"};
static const char* const pocsag_baud_names[4] = {"Auto", "512", "1200", "2400"};
static const char* const dmr_step_names[3] = {"12,5 kHz", "6,25 kHz", "25 kHz"};
static const char* const dmr_ts_names[3] = {"Beide", "TS1", "TS2"};
static const char* const link_names[MeshLinkCount] = {"WLAN", "UART"};
static const uint32_t dmr_steps[3] = {12500, 6250, 25000};

void sdr_format_mhz(char* out, size_t len, uint32_t hz) {
    snprintf(
        out,
        len,
        "%lu.%04lu",
        (unsigned long)(hz / 1000000u),
        (unsigned long)((hz % 1000000u) / 100u));
    /* 6.25 kHz channels need 5 or 6 decimals (446.103125) */
    const uint32_t rest = hz % 100u;
    if(rest) {
        const size_t n = strlen(out);
        if(rest % 10u) {
            snprintf(out + n, len > n ? len - n : 0, "%02lu", (unsigned long)rest);
        } else {
            snprintf(out + n, len > n ? len - n : 0, "%lu", (unsigned long)(rest / 10u));
        }
    }
}

static uint8_t opt_count(OptId id) {
    switch(id) {
    case OptVolume:
        return 11;
    case OptBeep:
    case OptLog:
    case OptPocsagTone:
    case OptDmrVoice:
    case OptDmrData:
    case OptDmrRaw:
        return 2;
    case OptDmrProto:
        return SdrProtoCount;
    case OptSpecMode:
        return 4;
    case OptCcBand:
        return cc1101_preset_count();
    case OptListen:
        return ListenCount;
    case OptSquelch:
        return 13; /* Aus, -120 .. -60 dBm in 5 dB steps */
    case OptSpecAvg:
    case OptSpecRange:
    case OptMarkerStep:
    case OptPocsagBaud:
        return 4;
    case OptSpecPeak:
    case OptWfSpeed:
    case OptDmrStep:
    case OptDmrTs:
        return 3;
    case OptScanBand:
        return HOP_N + 1;
    case OptPocsagFreq:
    case OptDmrFreq:
        return 255;
    case OptPocsagPreset:
        return pocsag_preset_count() + 1;
    case OptDmrPreset:
        return dmr_preset_count() + 1;
    case OptDmrCc:
        return 17;
    case OptMeshLink:
        return MeshLinkCount;
    case OptMeshBaud:
        return sdr_mesh_baud_count();
    default:
        return 1;
    }
}

static uint8_t preset_index(uint32_t hz, uint8_t n, uint32_t (*get)(uint8_t)) {
    for(uint8_t i = 0; i < n; i++)
        if(get(i) == hz) return (uint8_t)(i + 1);
    return 0; /* "Frei" */
}

static uint8_t opt_get(RfSpectrumApp* app, OptId id) {
    const SdrSettings* st = &app->settings;
    switch(id) {
    case OptVolume:
        return st->volume;
    case OptBeep:
        return st->beep;
    case OptLog:
        return st->log_to_sd;
    case OptSpecMode:
        return st->spec_mode % 4;
    case OptCcBand:
        return st->cc_preset % cc1101_preset_count();
    case OptListen:
        return st->listen % ListenCount;
    case OptSquelch:
        return st->squelch == 0 ? 0 : (uint8_t)((st->squelch + 125) / 5);
    case OptSpecAvg:
        return st->spec_avg % 4;
    case OptSpecPeak:
        return st->spec_peak % 3;
    case OptSpecRange:
        return st->spec_range % 4;
    case OptWfSpeed:
        return st->spec_wf_speed % 3;
    case OptMarkerStep:
        return st->marker_step % 4;
    case OptScanBand:
        return st->scan_hop % (HOP_N + 1);
    case OptPocsagFreq:
    case OptDmrFreq:
        return FREQ_CENTER;
    case OptPocsagPreset:
        return preset_index(st->pocsag_hz, pocsag_preset_count(), pocsag_preset_hz);
    case OptPocsagBaud:
        return st->pocsag_baud % 4;
    case OptPocsagTone:
        return st->pocsag_tone_only;
    case OptDmrPreset:
        return preset_index(st->dmr_hz, dmr_preset_count(), dmr_preset_hz);
    case OptDmrProto:
        return st->dmr_proto % SdrProtoCount;
    case OptDmrStep:
        return st->dmr_step % 3;
    case OptDmrCc:
        return st->dmr_cc > 16 ? 16 : st->dmr_cc;
    case OptDmrTs:
        return st->dmr_ts % 3;
    case OptDmrVoice:
        return st->dmr_voice;
    case OptDmrData:
        return st->dmr_data;
    case OptDmrRaw:
        return st->dmr_raw;
    case OptMeshLink:
        return st->mesh_link;
    case OptMeshBaud:
        return st->mesh_baud;
    default:
        return 0;
    }
}

static void opt_text(RfSpectrumApp* app, OptId id, uint8_t i, char* out, size_t len) {
    const SdrSettings* st = &app->settings;
    switch(id) {
    case OptVolume:
        if(i == 0) {
            snprintf(out, len, "Stumm");
        } else {
            snprintf(out, len, "%u%%", i * 10);
        }
        break;
    case OptBeep:
    case OptLog:
    case OptPocsagTone:
    case OptDmrVoice:
    case OptDmrData:
    case OptDmrRaw:
        snprintf(out, len, "%s", on_off[i & 1]);
        break;
    case OptSpecMode:
        snprintf(out, len, "%s", mode_names_long[i & 3]);
        break;
    case OptCcBand:
        snprintf(out, len, "%s", cc1101_preset_label(i));
        break;
    case OptListen:
        snprintf(out, len, "%s", listen_names[i % ListenCount]);
        break;
    case OptSquelch:
        if(i == 0) {
            snprintf(out, len, "Offen");
        } else {
            snprintf(out, len, "%d dBm", -125 + i * 5);
        }
        break;
    case OptSpecAvg:
        snprintf(out, len, "%s", avg_names[i & 3]);
        break;
    case OptSpecPeak:
        snprintf(out, len, "%s", peak_names[i % 3]);
        break;
    case OptSpecRange:
        snprintf(out, len, "%s", range_names[i & 3]);
        break;
    case OptWfSpeed:
        snprintf(out, len, "%s", wf_names[i % 3]);
        break;
    case OptMarkerStep:
        snprintf(out, len, "%s", step_names[i & 3]);
        break;
    case OptScanBand:
        if(i == 0) {
            snprintf(out, len, "Auto");
        } else {
            const Hop* h = &scan_hops[i - 1];
            snprintf(out, len, "%lu %s", (unsigned long)(h->hz / 1000000u), h->mod);
        }
        break;
    case OptPocsagFreq:
        sdr_format_mhz(out, len, st->pocsag_hz);
        break;
    case OptDmrFreq:
        sdr_format_mhz(out, len, st->dmr_hz);
        break;
    case OptPocsagPreset:
        if(i == 0) {
            snprintf(out, len, "Frei");
        } else {
            char mhz[16];
            sdr_format_mhz(mhz, sizeof(mhz), pocsag_preset_hz(i - 1));
            snprintf(out, len, "%s %s", pocsag_preset_name(pocsag_preset_hz(i - 1)), mhz);
        }
        break;
    case OptDmrPreset:
        if(i == 0) {
            snprintf(out, len, "Frei");
        } else {
            snprintf(out, len, "%s", dmr_preset_label(i - 1));
        }
        break;
    case OptDmrProto:
        snprintf(out, len, "%s", (i % SdrProtoCount) == SdrProtoDpmr ? "dPMR" : "DMR");
        break;
    case OptPocsagBaud:
        snprintf(out, len, "%s", pocsag_baud_names[i & 3]);
        break;
    case OptDmrStep:
        snprintf(out, len, "%s", dmr_step_names[i % 3]);
        break;
    case OptDmrCc:
        if(i >= 16) {
            snprintf(out, len, "Alle");
        } else {
            snprintf(out, len, "CC %u", i);
        }
        break;
    case OptDmrTs:
        snprintf(out, len, "%s", dmr_ts_names[i % 3]);
        break;
    case OptMeshLink:
        snprintf(out, len, "%s", link_names[i % MeshLinkCount]);
        break;
    case OptMeshBaud:
        snprintf(out, len, "%lu", (unsigned long)sdr_mesh_baud(i));
        break;
    case OptMeshtasticIp:
        snprintf(out, len, "%s", st->meshtastic_host[0] ? st->meshtastic_host : "--");
        break;
    case OptMeshcoreIp:
        snprintf(out, len, "%s", st->meshcore_host[0] ? st->meshcore_host : "--");
        break;
    default:
        out[0] = '\0';
        break;
    }
}

static bool frequency_valid(uint32_t hz) {
    return furi_hal_subghz_is_frequency_valid(hz);
}

static void opt_set(RfSpectrumApp* app, OptId id, uint8_t i) {
    SdrSettings* st = &app->settings;
    switch(id) {
    case OptVolume:
        st->volume = i > 10 ? 10 : i;
        sdr_audio_set_volume(st->volume);
        if(st->volume) sdr_audio_beep(1000, 40);
        break;
    case OptBeep:
        st->beep = i != 0;
        break;
    case OptLog:
        st->log_to_sd = i != 0;
        break;
    case OptSpecMode:
        st->spec_mode = i & 3;
        break;
    case OptCcBand:
        st->cc_preset = i;
        app->cc1101_preset = i;
        break;
    case OptListen:
        st->listen = i % ListenCount;
        break;
    case OptSquelch:
        st->squelch = i == 0 ? 0 : (int8_t)(-125 + i * 5);
        break;
    case OptSpecAvg:
        st->spec_avg = i & 3;
        break;
    case OptSpecPeak:
        st->spec_peak = i % 3;
        break;
    case OptSpecRange:
        st->spec_range = i & 3;
        break;
    case OptWfSpeed:
        st->spec_wf_speed = i % 3;
        break;
    case OptMarkerStep:
        st->marker_step = i & 3;
        break;
    case OptScanBand:
        st->scan_hop = i;
        break;
    case OptPocsagFreq:
    case OptDmrFreq: {
        const int delta = (int)i - FREQ_CENTER;
        uint32_t* hz = id == OptPocsagFreq ? &st->pocsag_hz : &st->dmr_hz;
        const uint32_t step = id == OptPocsagFreq ? 12500u : dmr_steps[st->dmr_step % 3];
        const uint32_t next = (uint32_t)((int64_t)*hz + (int64_t)delta * step);
        if(frequency_valid(next)) *hz = next;
        break;
    }
    case OptPocsagPreset:
        if(i) st->pocsag_hz = pocsag_preset_hz(i - 1);
        break;
    case OptDmrPreset:
        if(i) {
            st->dmr_hz = dmr_preset_hz(i - 1);
            st->dmr_proto = dmr_preset_proto(i - 1);
        }
        break;
    case OptDmrProto:
        st->dmr_proto = i % SdrProtoCount;
        break;
    case OptPocsagBaud:
        st->pocsag_baud = i & 3;
        break;
    case OptPocsagTone:
        st->pocsag_tone_only = i != 0;
        break;
    case OptDmrStep:
        st->dmr_step = i % 3;
        break;
    case OptDmrCc:
        st->dmr_cc = i > 16 ? 16 : i;
        break;
    case OptDmrTs:
        st->dmr_ts = i % 3;
        break;
    case OptDmrVoice:
        st->dmr_voice = i != 0;
        break;
    case OptDmrData:
        st->dmr_data = i != 0;
        break;
    case OptDmrRaw:
        st->dmr_raw = i != 0;
        break;
    case OptMeshLink:
        st->mesh_link = i % MeshLinkCount;
        break;
    case OptMeshBaud:
        st->mesh_baud = i;
        break;
    default:
        break;
    }
    app->settings_dirty = true;
}

static void settings_build(RfSpectrumApp* app);

/* Items whose value depends on another one (frequency <-> channel). */
static void refresh_item(RfSpectrumApp* app, OptId id) {
    for(uint8_t k = 0; k < g_item_count; k++) {
        if(g_items[k] != id) continue;
        VariableItem* item = variable_item_list_get(app->settings_list, k);
        if(!item) return;
        const uint8_t i = opt_get(app, id);
        char text[32];
        opt_text(app, id, i, text, sizeof(text));
        variable_item_set_current_value_index(item, i);
        variable_item_set_current_value_text(item, text);
    }
}

static void item_changed(VariableItem* item) {
    RfSpectrumApp* app = g_app;
    const OptId id = (OptId)(uintptr_t)variable_item_get_context(item);
    const uint8_t i = variable_item_get_current_value_index(item);
    opt_set(app, id, i);
    const uint8_t now = opt_get(app, id);
    char text[32];
    opt_text(app, id, now, text, sizeof(text));
    if(now != i) variable_item_set_current_value_index(item, now); /* frequency items re-centre */
    variable_item_set_current_value_text(item, text);
    if(id == OptPocsagFreq) refresh_item(app, OptPocsagPreset);
    if(id == OptPocsagPreset) refresh_item(app, OptPocsagFreq);
    if(id == OptDmrFreq) refresh_item(app, OptDmrPreset);
    if(id == OptDmrPreset) {
        refresh_item(app, OptDmrFreq);
        refresh_item(app, OptDmrProto);
    }
}

static void add_opt(RfSpectrumApp* app, OptId id) {
    if(g_item_count >= MAX_ITEMS) return;
    VariableItem* item = variable_item_list_add(
        app->settings_list, opt_labels[id], opt_count(id), item_changed, (void*)(uintptr_t)id);
    const uint8_t i = opt_get(app, id);
    char text[32];
    opt_text(app, id, i, text, sizeof(text));
    variable_item_set_current_value_index(item, i);
    variable_item_set_current_value_text(item, text);
    g_items[g_item_count++] = id;
}

/* Text input: frequency in MHz ("439.9875") or a host. */
enum {
    TextMeshtastic,
    TextMeshcore,
    TextPocsagFreq,
    TextDmrFreq,
};

static bool parse_mhz(const char* s, uint32_t* hz) {
    uint64_t whole = 0, frac = 0, scale = 1000000;
    bool dot = false, any = false;
    for(; *s; s++) {
        if(*s == '.' || *s == ',') {
            if(dot) return false;
            dot = true;
        } else if(*s >= '0' && *s <= '9') {
            any = true;
            if(!dot) {
                whole = whole * 10 + (uint64_t)(*s - '0');
                if(whole > 10000) return false;
            } else if(scale > 1) {
                scale /= 10;
                frac += (uint64_t)(*s - '0') * scale;
            }
        } else if(*s != ' ') {
            return false;
        }
    }
    if(!any) return false;
    *hz = (uint32_t)(whole * 1000000u + frac);
    return true;
}

static void text_entered(void* context) {
    RfSpectrumApp* app = context;
    switch(app->text_mode) {
    case TextMeshtastic:
        snprintf(app->settings.meshtastic_host, SDR_HOST_LEN, "%s", app->text_buf);
        break;
    case TextMeshcore:
        snprintf(app->settings.meshcore_host, SDR_HOST_LEN, "%s", app->text_buf);
        break;
    case TextPocsagFreq:
    case TextDmrFreq: {
        uint32_t hz;
        if(parse_mhz(app->text_buf, &hz) && frequency_valid(hz)) {
            if(app->text_mode == TextPocsagFreq) {
                app->settings.pocsag_hz = hz;
            } else {
                app->settings.dmr_hz = hz;
            }
        } else {
            sdr_audio_beep(300, 200);
        }
        break;
    }
    default:
        break;
    }
    app->settings_dirty = true;
    sdr_settings_save(&app->settings);
    const uint8_t sel = variable_item_list_get_selected_item_index(app->settings_list);
    settings_build(app);
    variable_item_list_set_selected_item(app->settings_list, sel);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSettings);
}

/* DMR/dPMR channel list (OK on "Kanal"): picks frequency and mode. */
static void channel_chosen(void* context, uint32_t index) {
    RfSpectrumApp* app = context;
    if(index < dmr_preset_count()) {
        app->settings.dmr_hz = dmr_preset_hz((uint8_t)index);
        app->settings.dmr_proto = dmr_preset_proto((uint8_t)index);
        app->settings_dirty = true;
        sdr_settings_save(&app->settings);
    }
    const uint8_t sel = variable_item_list_get_selected_item_index(app->settings_list);
    settings_build(app);
    variable_item_list_set_selected_item(app->settings_list, sel);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSettings);
}

static void open_channel_list(RfSpectrumApp* app) {
    submenu_reset(app->channel_menu);
    submenu_set_header(app->channel_menu, "Kanal waehlen");
    const uint8_t n = dmr_preset_count();
    uint32_t selected = 0;
    for(uint8_t i = 0; i < n; i++) {
        char label[40], mhz[16];
        sdr_format_mhz(mhz, sizeof(mhz), dmr_preset_hz(i));
        snprintf(label, sizeof(label), "%s  %s", dmr_preset_label(i), mhz);
        submenu_add_item(app->channel_menu, label, i, channel_chosen, app);
        if(dmr_preset_hz(i) == app->settings.dmr_hz) selected = i;
    }
    submenu_set_selected_item(app->channel_menu, selected);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewChannels);
}

static void settings_enter(void* context, uint32_t index) {
    RfSpectrumApp* app = context;
    if(index >= g_item_count) return;
    const OptId id = g_items[index];
    const char* header = NULL;
    switch(id) {
    case OptDmrPreset:
        open_channel_list(app);
        return;
    case OptMeshtasticIp:
        app->text_mode = TextMeshtastic;
        snprintf(app->text_buf, sizeof(app->text_buf), "%s", app->settings.meshtastic_host);
        header = "Meshtastic-IP[:Port]";
        break;
    case OptMeshcoreIp:
        app->text_mode = TextMeshcore;
        snprintf(app->text_buf, sizeof(app->text_buf), "%s", app->settings.meshcore_host);
        header = "MeshCore-IP[:Port]";
        break;
    case OptPocsagFreq:
    case OptDmrFreq:
        app->text_mode = id == OptPocsagFreq ? TextPocsagFreq : TextDmrFreq;
        sdr_format_mhz(
            app->text_buf,
            sizeof(app->text_buf),
            id == OptPocsagFreq ? app->settings.pocsag_hz : app->settings.dmr_hz);
        header = "Frequenz in MHz";
        break;
    default:
        return;
    }
    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, header);
    text_input_set_result_callback(
        app->text_input, text_entered, app, app->text_buf, sizeof(app->text_buf), false);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewTextInput);
}

static void settings_build(RfSpectrumApp* app) {
    variable_item_list_reset(app->settings_list);
    g_item_count = 0;
    const SdrSettingsContext ctx = app->settings_ctx;

    if(ctx == SdrCtxSpectrum || ctx == SdrCtxMain) {
        const bool cc = ctx == SdrCtxMain || app->source == SourceCc1101;
        add_opt(app, OptSpecMode);
        if(cc) {
            add_opt(app, OptCcBand);
            add_opt(app, OptListen);
            add_opt(app, OptSquelch);
        }
        if(ctx == SdrCtxSpectrum) add_opt(app, OptVolume);
        add_opt(app, OptSpecAvg);
        add_opt(app, OptSpecPeak);
        add_opt(app, OptSpecRange);
        add_opt(app, OptWfSpeed);
        add_opt(app, OptMarkerStep);
    }
    if(ctx == SdrCtxScanner || ctx == SdrCtxMain) {
        add_opt(app, OptScanBand);
    }
    if((ctx == SdrCtxDecoder && app->decoder == DecoderPocsag) || ctx == SdrCtxMain) {
        add_opt(app, OptPocsagFreq);
        add_opt(app, OptPocsagPreset);
        add_opt(app, OptPocsagBaud);
        add_opt(app, OptPocsagTone);
    }
    if((ctx == SdrCtxDecoder && app->decoder == DecoderDmr) || ctx == SdrCtxMain) {
        add_opt(app, OptDmrFreq);
        add_opt(app, OptDmrPreset);
        add_opt(app, OptDmrProto);
        add_opt(app, OptDmrStep);
        add_opt(app, OptDmrCc);
        add_opt(app, OptDmrTs);
        add_opt(app, OptDmrVoice);
        add_opt(app, OptDmrData);
        if(ctx == SdrCtxDecoder) add_opt(app, OptDmrRaw);
    }
    if((ctx == SdrCtxDecoder &&
        (app->decoder == DecoderMeshtastic || app->decoder == DecoderMeshcore)) ||
       ctx == SdrCtxMain) {
        add_opt(app, OptMeshLink);
        add_opt(app, OptMeshBaud);
        if(ctx == SdrCtxMain || app->decoder == DecoderMeshtastic) add_opt(app, OptMeshtasticIp);
        if(ctx == SdrCtxMain || app->decoder == DecoderMeshcore) add_opt(app, OptMeshcoreIp);
    }
    if(ctx != SdrCtxSpectrum) add_opt(app, OptVolume);
    add_opt(app, OptBeep);
    add_opt(app, OptLog);

    variable_item_list_set_enter_callback(app->settings_list, settings_enter, app);
}

void sdr_open_settings(RfSpectrumApp* app, SdrSettingsContext ctx) {
    app->settings_ctx = ctx;
    app->resume_decoder = ctx == SdrCtxDecoder;
    /* the screen's exit callback stops its worker; leaving the menu starts it again with the new settings */
    if(ctx == SdrCtxDecoder) sdr_audio_set_volume(app->settings.volume);
    settings_build(app);
    variable_item_list_set_selected_item(app->settings_list, 0);
    view_dispatcher_switch_to_view(app->view_dispatcher, SdrViewSettings);
}

static uint32_t settings_back(void* context) {
    UNUSED(context);
    RfSpectrumApp* app = g_app;
    sdr_settings_save(&app->settings);
    switch(app->settings_ctx) {
    case SdrCtxSpectrum:
        return SdrViewSpectrum;
    case SdrCtxScanner:
        return SdrViewScanner;
    case SdrCtxDecoder:
        if(app->resume_decoder) {
            app->resume_decoder = false;
            decoder_run(app);
        }
        return SdrViewDecoder;
    default:
        return SdrViewMenu;
    }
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
        sdr_open_settings(app, SdrCtxMain);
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
    g_app = app;
    app->sdr_rate = EspSdrRate40M;
    sdr_settings_load(&app->settings);
    app->cc1101_preset = app->settings.cc_preset % cc1101_preset_count();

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
    submenu_add_item(app->menu, "DMR / dPMR (Sprache)", MENU_DECODER + DecoderDmr, menu_callback, app);
    submenu_add_item(app->menu, "BLE-Geraete (ESP32)", MENU_DECODER + DecoderBle, menu_callback, app);
    submenu_add_item(
        app->menu, "2,4 GHz Tastatur/Maus (nRF24)", MENU_DECODER + DecoderNrf24, menu_callback, app);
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
    decoder_view_set_ok_callback(app->decoder_view, decoder_ok, app);
    view_set_previous_callback(app->decoder_view, menu_previous);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewDecoder, app->decoder_view);

    app->settings_list = variable_item_list_alloc();
    View* settings_view = variable_item_list_get_view(app->settings_list);
    view_set_previous_callback(settings_view, settings_back);
    view_dispatcher_add_view(app->view_dispatcher, SdrViewSettings, settings_view);

    app->text_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text_input), settings_previous);
    view_dispatcher_add_view(
        app->view_dispatcher, SdrViewTextInput, text_input_get_view(app->text_input));

    app->channel_menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->channel_menu), settings_previous);
    view_dispatcher_add_view(
        app->view_dispatcher, SdrViewChannels, submenu_get_view(app->channel_menu));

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
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewChannels);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewHelp);
    view_dispatcher_remove_view(app->view_dispatcher, SdrViewScanner);
    scanner_view_free(app);
    submenu_free(app->menu);
    view_free(app->view);
    dialog_ex_free(app->dialog);
    decoder_view_free(app->decoder_view);
    variable_item_list_free(app->settings_list);
    text_input_free(app->text_input);
    submenu_free(app->channel_menu);
    widget_free(app->help);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    sdr_settings_save(&app->settings);
    g_app = NULL;
    free(app);
    return 0;
}
