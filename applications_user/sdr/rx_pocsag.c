/* POCSAG receiver: CC1101 in 2-FSK asynchronous mode, demodulated data on
 * GDO0, runs sliced and decoded by pocsag.c.
 *
 * Left/Right: preset frequency, long Left/Right: -/+ 12.5 kHz.
 * Messages go to the screen and (optional) to apps_data/sdr/pocsag.csv. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "pocsag.h"

#include <furi_hal_power.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <string.h>

#define TAG "SdrPocsag"

#define EDGE_QUEUE   1024
#define STEP_HZ      12500u
#define RSSI_FLOOR   -110
#define RSSI_CEIL    -40

typedef struct {
    const char* name;
    uint32_t hz;
} PocsagPreset;

/* Germany: DAPNET (amateur radio paging) and e*Message. 466 MHz is above the
 * CC1101's specified 464 MHz but inside the firmware's 378-481 MHz range. */
static const PocsagPreset presets[] = {
    {"DAPNET", 439987500},
    {"e*Msg", 466075000},
    {"e*Msg", 466230000},
};
#define PRESET_COUNT ((int)COUNT_OF(presets))

/* 2-FSK, deviation 4.76 kHz, RX filter 58 kHz, ~2.4 kBaud, asynchronous
 * serial output on GDO0, no sync word, no packet handling. */
static const uint8_t pocsag_regs[] = {
    0x02, 0x0D, /* IOCFG0: async serial data out */
    0x03, 0x47, /* FIFOTHR */
    0x08, 0x32, /* PKTCTRL0: async serial, infinite length */
    0x0B, 0x06, /* FSCTRL1: IF 152 kHz */
    0x10, 0xF6, /* MDMCFG4: 58 kHz filter, DRATE_E 6 */
    0x11, 0x83, /* MDMCFG3: ~2.4 kBaud */
    0x12, 0x00, /* MDMCFG2: 2-FSK, DC filter on, no sync */
    0x13, 0x02, /* MDMCFG1 */
    0x15, 0x14, /* DEVIATN: 4.76 kHz */
    0x18, 0x18, /* MCSM0: calibrate from IDLE */
    0x19, 0x16, /* FOCCFG: frequency offset compensation */
    0x1B, 0x43, /* AGCCTRL2 */
    0x1C, 0x40, /* AGCCTRL1 */
    0x1D, 0x91, /* AGCCTRL0 */
    0x21, 0x56, /* FREND1 */
    0x22, 0x10, /* FREND0 */
    0x00, 0x00, /* end of registers */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* PA table (RX only) */
};

typedef struct {
    uint32_t duration; /* bit 31: level */
} Edge;

typedef struct {
    RfSpectrumApp* app;
    FuriMessageQueue* edges;
    const SubGhzDevice* device;
    uint32_t hz;
    volatile uint32_t drops;
    PocsagDecoder dec;
} PocsagCtx;

uint8_t pocsag_preset_count(void) {
    return PRESET_COUNT;
}

uint32_t pocsag_preset_hz(uint8_t i) {
    return presets[i % PRESET_COUNT].hz;
}

const char* pocsag_preset_name(uint32_t hz) {
    for(int i = 0; i < PRESET_COUNT; i++) {
        if(presets[i].hz == hz) return presets[i].name;
    }
    return "Frei";
}

static void rx_edge(bool level, uint32_t duration, void* context) {
    PocsagCtx* c = context;
    Edge e = {(duration & 0x7FFFFFFFu) | (level ? 0x80000000u : 0)};
    if(furi_message_queue_put(c->edges, &e, 0) != FuriStatusOk) c->drops++;
}

static void show_tuning(PocsagCtx* c) {
    char title[24];
    snprintf(
        title,
        sizeof(title),
        "POCSAG %lu.%04lu",
        (unsigned long)(c->hz / 1000000u),
        (unsigned long)((c->hz % 1000000u) / 100u));
    decoder_view_set_title(c->app->decoder_view, title);
}

static bool tune(PocsagCtx* c, bool running) {
    if(running) subghz_devices_stop_async_rx(c->device);
    subghz_devices_idle(c->device);
    subghz_devices_reset(c->device);
    subghz_devices_load_preset(c->device, FuriHalSubGhzPresetCustom, (uint8_t*)pocsag_regs);
    /* keep the nominal frequency (channel list, display); the synthesizer rounds to ~400 Hz steps */
    subghz_devices_set_frequency(c->device, c->hz);
    subghz_devices_flush_rx(c->device);
    Edge e;
    while(furi_message_queue_get(c->edges, &e, 0) == FuriStatusOk) {
    }
    pocsag_flush(&c->dec);
    pocsag_reset(&c->dec);
    show_tuning(c);
    return subghz_devices_start_async_rx(c->device, rx_edge, c);
}

static void on_message(const PocsagMessage* m, void* context) {
    PocsagCtx* c = context;
    RfSpectrumApp* app = c->app;
    if(m->tone_only && !app->settings.pocsag_tone_only) return;
    char clock[8], meta[DEC_META_LEN];
    sdr_clock(clock, sizeof(clock));
    static const char fn[4] = {'A', 'B', 'C', 'D'};
    snprintf(
        meta,
        sizeof(meta),
        "%s RIC %lu %c %s",
        clock,
        (unsigned long)m->address,
        fn[m->function & 3],
        m->tone_only ? "Ton" : (m->alpha ? "Text" : "Num"));
    const char* text = m->tone_only ? "(Nur Ton, keine Nachricht)" : m->text;
    char shown[DEC_TEXT_LEN];
    if(m->broken) {
        snprintf(shown, sizeof(shown), "%s [%u Fehler]", text, m->broken);
    } else {
        snprintf(shown, sizeof(shown), "%s", text);
    }
    decoder_view_add(app->decoder_view, meta, shown);
    if(app->settings.beep) sdr_audio_beep(m->tone_only ? 880 : 1760, m->tone_only ? 120 : 60);

    if(app->settings.log_to_sd) {
        char line[POCSAG_TEXT + 64];
        snprintf(
            line,
            sizeof(line),
            "%lu;%u;%lu;%c;%s;%s",
            (unsigned long)c->hz,
            m->baud,
            (unsigned long)m->address,
            fn[m->function & 3],
            m->tone_only ? "tone" : (m->alpha ? "alpha" : "numeric"),
            m->tone_only ? "" : m->text);
        sdr_log(app, "pocsag.csv", line);
    }
}

static void handle_key(PocsagCtx* c, int8_t key) {
    if(key == 1 || key == -1) {
        /* next / previous preset; from a free frequency start at the first */
        int idx = -1;
        for(int i = 0; i < PRESET_COUNT; i++) {
            if(presets[i].hz == c->hz) idx = i;
        }
        idx = idx < 0 ? 0 : (idx + PRESET_COUNT + key) % PRESET_COUNT;
        c->hz = presets[idx].hz;
    } else {
        const uint32_t next = key > 0 ? c->hz + STEP_HZ : c->hz - STEP_HZ;
        if(subghz_devices_is_frequency_valid(c->device, next)) c->hz = next;
    }
    c->app->settings.pocsag_hz = c->hz;
}

int32_t pocsag_worker(void* context) {
    RfSpectrumApp* app = context;
    PocsagCtx* c = calloc(1, sizeof(PocsagCtx));
    if(!c) {
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        return 0;
    }
    c->app = app;
    c->edges = furi_message_queue_alloc(EDGE_QUEUE, sizeof(Edge));
    pocsag_init(&c->dec, on_message, c);
    c->dec.lane_mask = app->settings.pocsag_baud ? (uint8_t)(1u << (app->settings.pocsag_baud - 1)) : 0;

    subghz_devices_init();
    c->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    c->hz = app->settings.pocsag_hz;
    if(!c->device || !c->edges) {
        decoder_view_set_status(app->decoder_view, "CC1101 nicht verfuegbar");
        goto done;
    }
    if(!subghz_devices_is_frequency_valid(c->device, c->hz)) c->hz = presets[0].hz;

    furi_hal_power_insomnia_enter();
    if(!tune(c, false)) {
        decoder_view_set_status(app->decoder_view, "Empfang startet nicht");
        furi_hal_power_insomnia_exit();
        goto done;
    }

    uint32_t last_level = furi_get_tick();
    uint32_t last_info = 0;
    while(app->dec_run) {
        const int8_t key = app->dec_key;
        if(key) {
            app->dec_key = 0;
            handle_key(c, key);
            tune(c, true);
        }
        if(app->settings_dirty) {
            app->settings_dirty = false;
            c->dec.lane_mask =
                app->settings.pocsag_baud ? (uint8_t)(1u << (app->settings.pocsag_baud - 1)) : 0;
            if(app->settings.pocsag_hz != c->hz &&
               subghz_devices_is_frequency_valid(c->device, app->settings.pocsag_hz)) {
                c->hz = app->settings.pocsag_hz;
                tune(c, true);
            }
        }

        /* drain the demodulator runs */
        Edge e;
        unsigned n = 0;
        while(n < 512 && furi_message_queue_get(c->edges, &e, n ? 0 : 20) == FuriStatusOk) {
            pocsag_feed(&c->dec, (e.duration & 0x80000000u) != 0, e.duration & 0x7FFFFFFFu);
            n++;
        }

        const uint32_t now = furi_get_tick();
        if(now - last_level >= 80) {
            last_level = now;
            int dbm = (int)subghz_devices_get_rssi(c->device);
            int lv = (dbm - RSSI_FLOOR) * 100 / (RSSI_CEIL - RSSI_FLOOR);
            if(lv < 0) lv = 0;
            decoder_view_push_level(app->decoder_view, (uint8_t)lv);
        }
        if(now - last_info >= 500) {
            last_info = now;
            char info[24];
            const int lane = c->dec.active_lane;
            if(lane >= 0) {
                snprintf(info, sizeof(info), "%uBd", c->dec.lane[lane].baud);
            } else if(c->drops) {
                snprintf(info, sizeof(info), "Ueberlauf");
                c->drops = 0;
            } else {
                snprintf(info, sizeof(info), "%s", pocsag_preset_name(c->hz));
            }
            decoder_view_set_info(app->decoder_view, info);
        }
    }

    subghz_devices_stop_async_rx(c->device);
    pocsag_flush(&c->dec);
    subghz_devices_idle(c->device);
    subghz_devices_sleep(c->device);
    furi_hal_power_insomnia_exit();

done:
    subghz_devices_deinit();
    if(c->edges) furi_message_queue_free(c->edges);
    free(c);
    return 0;
}
