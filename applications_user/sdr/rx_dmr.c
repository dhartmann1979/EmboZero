/* DMR receiver: CC1101 in 4-FSK (4800 baud, outer deviation ~1.98 kHz, 58 kHz filter, no sync word, infinite
 * packet length). The RX FIFO is read every few milliseconds and the raw dibits go to dmr.c, which finds the
 * syncs, separates the time slots and hands the AMBE+2 frames to the N8 vocoder (sdr_audio.c).
 *
 * Left/Right: preset frequency, long Left/Right: channel step (12.5 / 6.25 / 25 kHz, settings).
 * Calls go to the screen and (optional) to apps_data/sdr/dmr.csv. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "dmr.h"

#include <furi_hal_power.h>
#include <furi_hal_spi.h>
#include <furi_hal_subghz.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <string.h>

#define TAG "SdrDmr"

#define RSSI_FLOOR -110
#define RSSI_CEIL  -40

/* CC1101 status registers (burst bit set) and commands */
#define CC_RXBYTES  (0x3B | 0xC0)
#define CC_RXFIFO   (0x3F | 0xC0)
#define CC_SIDLE    0x36
#define CC_SFRX     0x3A
#define CC_SRX      0x34

typedef struct {
    const char* name;
    uint32_t hz;
} DmrPreset;

/* IARU region 1 70 cm DMR simplex channels and typical hotspot frequencies (Germany). */
static const DmrPreset presets[] = {
    {"Simplex S0", 433450000}, /* DMR calling channel */
    {"Simplex", 433612500},
    {"Hotspot", 433400000},
    {"Hotspot", 433500000},
    {"Hotspot", 438800000},
    {"Hotspot", 439950000},
};
#define PRESET_COUNT ((int)COUNT_OF(presets))

static const uint32_t steps_hz[3] = {12500, 6250, 25000};

/* 4-FSK, 4800 baud (DRATE_E 7, DRATE_M 131), 58 kHz filter, DEVIATN 1.98 kHz (outer symbols), FIFO mode without
 * sync word, infinite length, frequency offset compensation always on. TEST2/TEST1 for filters below 325 kHz. */
static const uint8_t dmr_regs[] = {
    0x00, 0x2E, /* IOCFG2: high impedance */
    0x02, 0x2E, /* IOCFG0: high impedance */
    0x03, 0x47, /* FIFOTHR */
    0x07, 0x00, /* PKTCTRL1: no status bytes, no address check */
    0x08, 0x02, /* PKTCTRL0: FIFO, no CRC, infinite length */
    0x0B, 0x06, /* FSCTRL1: IF 152 kHz */
    0x10, 0xF7, /* MDMCFG4: 58 kHz filter, DRATE_E 7 */
    0x11, 0x83, /* MDMCFG3: 4800 baud */
    0x12, 0x40, /* MDMCFG2: DC filter, 4-FSK, no sync */
    0x13, 0x02, /* MDMCFG1 */
    0x15, 0x02, /* DEVIATN: 1.98 kHz */
    0x17, 0x0C, /* MCSM1: stay in RX */
    0x18, 0x18, /* MCSM0: calibrate from IDLE */
    0x19, 0x16, /* FOCCFG */
    0x1A, 0x6C, /* BSCFG */
    0x1B, 0x43, /* AGCCTRL2 */
    0x1C, 0x40, /* AGCCTRL1 */
    0x1D, 0x91, /* AGCCTRL0 */
    0x21, 0x56, /* FREND1 */
    0x22, 0x10, /* FREND0 */
    0x2C, 0x81, /* TEST2 */
    0x2D, 0x35, /* TEST1 */
    0x00, 0x00, /* end of registers */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* PA table (RX only) */
};

typedef struct {
    RfSpectrumApp* app;
    const SubGhzDevice* device;
    uint32_t hz;
    DmrDecoder dec;
    uint32_t overflows;
    uint32_t call_start[2]; /* tick of the call start per slot */
    bool call_open[2];
    uint32_t call_msg[2]; /* decoder view entry of the call */
    char clock[2][8];
    bool audio;
} DmrCtx;

uint8_t dmr_preset_count(void) {
    return PRESET_COUNT;
}

uint32_t dmr_preset_hz(uint8_t i) {
    return presets[i % PRESET_COUNT].hz;
}

const char* dmr_preset_name(uint32_t hz) {
    for(int i = 0; i < PRESET_COUNT; i++) {
        if(presets[i].hz == hz) return presets[i].name;
    }
    return "Frei";
}

static FuriHalSpiBusHandle* const cc_spi = &furi_hal_spi_bus_handle_subghz;

static uint8_t cc_rxbytes(void) {
    /* read twice until equal (CC1101 errata: status reads while the FIFO changes) */
    uint8_t tx[2] = {CC_RXBYTES, 0}, rx[2] = {0}, last = 0xFF;
    for(int i = 0; i < 4; i++) {
        furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
        if(rx[1] == last) break;
        last = rx[1];
    }
    return rx[1];
}

static void cc_strobe(uint8_t cmd) {
    uint8_t rx = 0;
    furi_hal_spi_bus_trx(cc_spi, &cmd, &rx, 1, 50);
}

/* Reads what the FIFO holds (minus one byte, errata). Returns bytes read, -1 on overflow (FIFO flushed). */
static int cc_read_fifo(uint8_t* buf, int max) {
    furi_hal_spi_acquire(cc_spi);
    const uint8_t st = cc_rxbytes();
    int n = st & 0x7F;
    if(st & 0x80) {
        cc_strobe(CC_SIDLE);
        cc_strobe(CC_SFRX);
        cc_strobe(CC_SRX);
        furi_hal_spi_release(cc_spi);
        return -1;
    }
    n -= 1;
    if(n > max) n = max;
    if(n > 0) {
        uint8_t tx[65], rx[65];
        memset(tx, 0, sizeof(tx));
        tx[0] = CC_RXFIFO;
        furi_hal_spi_bus_trx(cc_spi, tx, rx, (size_t)n + 1, 50);
        memcpy(buf, &rx[1], (size_t)n);
    } else {
        n = 0;
    }
    furi_hal_spi_release(cc_spi);
    return n;
}

static void show_tuning(DmrCtx* c) {
    char title[24];
    snprintf(
        title,
        sizeof(title),
        "DMR %lu.%04lu",
        (unsigned long)(c->hz / 1000000u),
        (unsigned long)((c->hz % 1000000u) / 100u));
    decoder_view_set_title(c->app->decoder_view, title);
}

static void tune(DmrCtx* c) {
    subghz_devices_idle(c->device);
    subghz_devices_reset(c->device);
    subghz_devices_load_preset(c->device, FuriHalSubGhzPresetCustom, (uint8_t*)dmr_regs);
    c->hz = subghz_devices_set_frequency(c->device, c->hz);
    subghz_devices_flush_rx(c->device);
    subghz_devices_set_rx(c->device);
    dmr_reset(&c->dec);
    show_tuning(c);
}

static void apply_settings(DmrCtx* c) {
    const SdrSettings* s = &c->app->settings;
    c->dec.cc_filter = s->dmr_cc > 15 ? DMR_CC_ANY : s->dmr_cc;
    c->dec.ts_filter = s->dmr_ts;
    c->dec.voice_enabled = s->dmr_voice && c->audio;
    sdr_audio_set_volume(s->volume);
}

static void format_call(DmrCtx* c, const DmrEvent* ev, int si, bool live, char* meta, char* text) {
    char ts[6] = "TS-";
    if(ev->ts) snprintf(ts, sizeof(ts), "TS%u", ev->ts);
    char cc[6] = "";
    if(ev->cc <= 15) snprintf(cc, sizeof(cc), " CC%u", ev->cc);
    if(ev->ids_valid) {
        snprintf(
            meta,
            DEC_META_LEN,
            "%s %s%s %s %lu",
            c->clock[si],
            ts,
            cc,
            ev->group ? "TG" : "PC",
            (unsigned long)ev->dst);
    } else {
        snprintf(meta, DEC_META_LEN, "%s %s%s Sprache", c->clock[si], ts, cc);
    }
    const uint32_t secs = (furi_get_tick() - c->call_start[si]) / 1000u;
    char who[24];
    if(ev->ids_valid) {
        snprintf(who, sizeof(who), "ID %lu", (unsigned long)ev->src);
    } else {
        snprintf(who, sizeof(who), "ID unbekannt");
    }
    const char* opts = "";
    if(ev->ids_valid && (ev->service & 0x80)) opts = " NOTRUF";
    if(ev->ids_valid && (ev->service & 0x40)) opts = " verschl.";
    if(live) {
        snprintf(text, DEC_TEXT_LEN, "%s spricht ... %lus%s", who, (unsigned long)secs, opts);
    } else {
        snprintf(
            text,
            DEC_TEXT_LEN,
            "%s, %lus, BER %u.%u%%%s",
            who,
            (unsigned long)secs,
            ev->ber_permille / 10,
            ev->ber_permille % 10,
            opts);
    }
}

static void on_event(const DmrEvent* ev, void* context) {
    DmrCtx* c = context;
    RfSpectrumApp* app = c->app;
    const int si = ev->ts == 2 ? 1 : 0;
    char meta[DEC_META_LEN], text[DEC_TEXT_LEN];

    switch(ev->type) {
    case DmrEventCallStart:
        c->call_start[si] = furi_get_tick();
        c->call_open[si] = true;
        sdr_clock(c->clock[si], sizeof(c->clock[si]));
        format_call(c, ev, si, true, meta, text);
        c->call_msg[si] = decoder_view_add(app->decoder_view, meta, text);
        if(app->settings.beep && !app->settings.dmr_voice) sdr_audio_beep(1400, 60);
        break;
    case DmrEventCallInfo:
        if(!c->call_open[si]) break;
        format_call(c, ev, si, true, meta, text);
        decoder_view_update(app->decoder_view, c->call_msg[si], meta, text);
        break;
    case DmrEventCallEnd:
        if(!c->call_open[si]) break;
        c->call_open[si] = false;
        format_call(c, ev, si, false, meta, text);
        decoder_view_update(app->decoder_view, c->call_msg[si], meta, text);
        if(app->settings.log_to_sd) {
            char line[96];
            snprintf(
                line,
                sizeof(line),
                "%lu;%u;%u;%s;%lu;%lu;%lu;%u",
                (unsigned long)c->hz,
                ev->ts,
                ev->cc,
                ev->ids_valid ? (ev->group ? "group" : "private") : "unknown",
                (unsigned long)(ev->ids_valid ? ev->dst : 0),
                (unsigned long)(ev->ids_valid ? ev->src : 0),
                (unsigned long)((furi_get_tick() - c->call_start[si]) / 1000u),
                ev->ber_permille);
            sdr_log(app, "dmr.csv", line);
        }
        break;
    case DmrEventCsbk:
    case DmrEventData:
        if(!app->settings.dmr_data) break;
        {
            char clock[8];
            sdr_clock(clock, sizeof(clock));
            if(ev->type == DmrEventCsbk) {
                snprintf(meta, sizeof(meta), "%s TS%u CC%u CSBK", clock, ev->ts, ev->cc);
                snprintf(
                    text,
                    sizeof(text),
                    "Opcode %u (FID %u) %lu -> %lu",
                    ev->csbk_opcode,
                    ev->fid,
                    (unsigned long)ev->src,
                    (unsigned long)ev->dst);
            } else {
                snprintf(meta, sizeof(meta), "%s TS%u CC%u Daten", clock, ev->ts, ev->cc);
                snprintf(
                    text,
                    sizeof(text),
                    "%s %lu <- %lu",
                    ev->group ? "TG" : "PC",
                    (unsigned long)ev->dst,
                    (unsigned long)ev->src);
            }
            decoder_view_add(app->decoder_view, meta, text);
            if(app->settings.beep) sdr_audio_beep(1800, 40);
        }
        break;
    }
}

static void on_voice(uint8_t ts, const uint8_t frame[DMR_AMBE_BYTES], void* context) {
    UNUSED(ts);
    UNUSED(context);
    sdr_audio_voice(frame);
}

static void handle_key(DmrCtx* c, int8_t key) {
    if(key == 1 || key == -1) {
        int idx = -1;
        for(int i = 0; i < PRESET_COUNT; i++) {
            if(presets[i].hz == c->hz) idx = i;
        }
        idx = idx < 0 ? 0 : (idx + PRESET_COUNT + key) % PRESET_COUNT;
        c->hz = presets[idx].hz;
    } else {
        const uint8_t si = c->app->settings.dmr_step < 3 ? c->app->settings.dmr_step : 0;
        const uint32_t step = steps_hz[si];
        const uint32_t next = key > 0 ? c->hz + step : c->hz - step;
        if(subghz_devices_is_frequency_valid(c->device, next)) c->hz = next;
    }
    c->app->settings.dmr_hz = c->hz;
}

int32_t dmr_worker(void* context) {
    RfSpectrumApp* app = context;
    DmrCtx* c = calloc(1, sizeof(DmrCtx));
    if(!c) {
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        return 0;
    }
    c->app = app;
    dmr_init(&c->dec, on_event, on_voice, c);
    c->audio = true; /* sdr_app.c starts the audio thread with every decoder */
    apply_settings(c);

    subghz_devices_init();
    c->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    c->hz = app->settings.dmr_hz;
    if(!c->device) {
        decoder_view_set_status(app->decoder_view, "CC1101 nicht verfuegbar");
        goto done;
    }
    if(!subghz_devices_is_frequency_valid(c->device, c->hz)) c->hz = presets[0].hz;

    furi_hal_power_insomnia_enter();
    tune(c);

    uint8_t buf[64];
    uint32_t last_level = furi_get_tick();
    uint32_t last_info = 0;
    uint32_t last_live = 0;
    while(app->dec_run) {
        const int8_t key = app->dec_key;
        if(key) {
            app->dec_key = 0;
            handle_key(c, key);
            tune(c);
        }
        if(app->settings_dirty) {
            app->settings_dirty = false;
            apply_settings(c);
            if(app->settings.dmr_hz != c->hz) {
                c->hz = app->settings.dmr_hz;
                tune(c);
            }
        }

        /* 1200 bytes/s: the 64-byte FIFO lasts ~50 ms, poll every 8 ms */
        const int n = cc_read_fifo(buf, sizeof(buf));
        if(n < 0) {
            c->overflows++;
            dmr_signal_lost(&c->dec);
        } else if(n > 0) {
            dmr_feed_bytes(&c->dec, buf, (size_t)n);
        }
        if(n < 16) furi_delay_ms(8);

        const uint32_t now = furi_get_tick();
        if(now - last_level >= 80) {
            last_level = now;
            int dbm = (int)subghz_devices_get_rssi(c->device);
            int lv = (dbm - RSSI_FLOOR) * 100 / (RSSI_CEIL - RSSI_FLOOR);
            if(lv < 0) lv = 0;
            decoder_view_push_level(app->decoder_view, (uint8_t)lv);
        }
        if(now - last_live >= 1000) {
            /* running time of open calls */
            last_live = now;
            for(int si = 0; si < 2; si++) {
                if(!c->call_open[si] || !c->dec.slot[si].active) continue;
                DmrEvent ev = c->dec.slot[si].info;
                ev.ts = c->dec.source_bs || c->dec.lock_ts ? (uint8_t)(si + 1) : 0;
                ev.cc = c->dec.slot[si].cc;
                ev.ids_valid = c->dec.slot[si].ids_valid;
                char meta[DEC_META_LEN], text[DEC_TEXT_LEN];
                format_call(c, &ev, si, true, meta, text);
                decoder_view_update(app->decoder_view, c->call_msg[si], meta, text);
            }
        }
        if(now - last_info >= 500) {
            last_info = now;
            char info[24];
            if(c->dec.slot[0].active || c->dec.slot[1].active) {
                snprintf(
                    info,
                    sizeof(info),
                    "Ruf %s",
                    c->dec.slot[0].active && c->dec.slot[1].active ? "TS1+2" :
                    c->dec.slot[1].active                          ? "TS2" :
                                                                     "TS1");
            } else if(c->dec.locked) {
                snprintf(info, sizeof(info), "Sync %s", c->dec.source_bs ? "BS" : "MS");
            } else if(c->overflows) {
                snprintf(info, sizeof(info), "Ueberlauf");
                c->overflows = 0;
            } else {
                snprintf(info, sizeof(info), "%s", dmr_preset_name(c->hz));
            }
            decoder_view_set_info(app->decoder_view, info);
        }
    }

    dmr_signal_lost(&c->dec);
    subghz_devices_idle(c->device);
    subghz_devices_sleep(c->device);
    furi_hal_power_insomnia_exit();

done:
    subghz_devices_deinit();
    free(c);
    return 0;
}
