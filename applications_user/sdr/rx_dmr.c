/* DMR and dPMR receiver: CC1101 in 4-FSK (4800 baud, outer deviation ~1.98 kHz, 58 kHz filter, no sync word, infinite
 * packet length). The RX FIFO is read every few milliseconds and the raw dibits go to dmr.c, which finds the
 * syncs, separates the time slots and hands the AMBE+2 frames to the N8 vocoder (sdr_audio.c).
 *
 * Left/Right: preset frequency, long Left/Right: channel step (12.5 / 6.25 / 25 kHz, settings).
 * dPMR (dpmr.c): same FIFO path at 2400 baud. dPMR's outer deviation is +-1050 Hz, the CC1101's smallest 4-FSK
 * setting is 1.59 kHz, so outer symbols sit close to the slicer threshold (to be checked on hardware).
 *
 * Calls go to the screen and (optional) to apps_data/sdr/dmr.csv. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "dmr.h"
#include "dpmr.h"

#include <furi_hal_power.h>
#include <storage/storage.h>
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
#define CC_FREQEST  (0x32 | 0xC0)
#define CC_FSCTRL0  0x0C

#define AFC_LIMIT   40 /* FSCTRL0 steps of 1.59 kHz */
#define RAW_SECONDS 30
#define RAW_BUF     1024

typedef struct {
    const char* name;
    uint32_t hz;
    uint8_t proto;
} DmrPreset;

/* Channel list (OK menu > Kanal, Left/Right):
 *   - IARU region 1 70 cm DMR simplex channels and typical hotspot frequencies (Germany)
 *   - DMR446 (DMR Tier I licence-free): 16 channels of 12.5 kHz, 446.00625 ... 446.19375 MHz
 *   - dPMR446: 32 channels of 6.25 kHz, 446.003125 ... 446.196875 MHz (ECC/DEC(15)05; the original 16 dPMR446
 *     channels are K17 ... K32) */
static const DmrPreset presets[] = {
    {"DMR S0 Simplex", 433450000, SdrProtoDmr},
    {"DMR Simplex", 433612500, SdrProtoDmr},
    {"DMR Hotspot", 433400000, SdrProtoDmr},
    {"DMR Hotspot", 433500000, SdrProtoDmr},
    {"DMR Hotspot", 438800000, SdrProtoDmr},
    {"DMR Hotspot", 439950000, SdrProtoDmr},
    {"DMR446 K1", 446006250, SdrProtoDmr},
    {"DMR446 K2", 446018750, SdrProtoDmr},
    {"DMR446 K3", 446031250, SdrProtoDmr},
    {"DMR446 K4", 446043750, SdrProtoDmr},
    {"DMR446 K5", 446056250, SdrProtoDmr},
    {"DMR446 K6", 446068750, SdrProtoDmr},
    {"DMR446 K7", 446081250, SdrProtoDmr},
    {"DMR446 K8", 446093750, SdrProtoDmr},
    {"DMR446 K9", 446106250, SdrProtoDmr},
    {"DMR446 K10", 446118750, SdrProtoDmr},
    {"DMR446 K11", 446131250, SdrProtoDmr},
    {"DMR446 K12", 446143750, SdrProtoDmr},
    {"DMR446 K13", 446156250, SdrProtoDmr},
    {"DMR446 K14", 446168750, SdrProtoDmr},
    {"DMR446 K15", 446181250, SdrProtoDmr},
    {"DMR446 K16", 446193750, SdrProtoDmr},
    {"dPMR446 K1", 446003125, SdrProtoDpmr},
    {"dPMR446 K2", 446009375, SdrProtoDpmr},
    {"dPMR446 K3", 446015625, SdrProtoDpmr},
    {"dPMR446 K4", 446021875, SdrProtoDpmr},
    {"dPMR446 K5", 446028125, SdrProtoDpmr},
    {"dPMR446 K6", 446034375, SdrProtoDpmr},
    {"dPMR446 K7", 446040625, SdrProtoDpmr},
    {"dPMR446 K8", 446046875, SdrProtoDpmr},
    {"dPMR446 K9", 446053125, SdrProtoDpmr},
    {"dPMR446 K10", 446059375, SdrProtoDpmr},
    {"dPMR446 K11", 446065625, SdrProtoDpmr},
    {"dPMR446 K12", 446071875, SdrProtoDpmr},
    {"dPMR446 K13", 446078125, SdrProtoDpmr},
    {"dPMR446 K14", 446084375, SdrProtoDpmr},
    {"dPMR446 K15", 446090625, SdrProtoDpmr},
    {"dPMR446 K16", 446096875, SdrProtoDpmr},
    {"dPMR446 K17", 446103125, SdrProtoDpmr},
    {"dPMR446 K18", 446109375, SdrProtoDpmr},
    {"dPMR446 K19", 446115625, SdrProtoDpmr},
    {"dPMR446 K20", 446121875, SdrProtoDpmr},
    {"dPMR446 K21", 446128125, SdrProtoDpmr},
    {"dPMR446 K22", 446134375, SdrProtoDpmr},
    {"dPMR446 K23", 446140625, SdrProtoDpmr},
    {"dPMR446 K24", 446146875, SdrProtoDpmr},
    {"dPMR446 K25", 446153125, SdrProtoDpmr},
    {"dPMR446 K26", 446159375, SdrProtoDpmr},
    {"dPMR446 K27", 446165625, SdrProtoDpmr},
    {"dPMR446 K28", 446171875, SdrProtoDpmr},
    {"dPMR446 K29", 446178125, SdrProtoDpmr},
    {"dPMR446 K30", 446184375, SdrProtoDpmr},
    {"dPMR446 K31", 446190625, SdrProtoDpmr},
    {"dPMR446 K32", 446196875, SdrProtoDpmr},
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

/* dPMR: 2400 baud (DRATE_E 6), smallest deviation (DEVIATN 0x00 = 1.59 kHz), otherwise as DMR. */
static const uint8_t dpmr_regs[] = {
    0x00, 0x2E, /* IOCFG2: high impedance */
    0x02, 0x2E, /* IOCFG0: high impedance */
    0x03, 0x47, /* FIFOTHR */
    0x07, 0x00, /* PKTCTRL1: no status bytes, no address check */
    0x08, 0x02, /* PKTCTRL0: FIFO, no CRC, infinite length */
    0x0B, 0x06, /* FSCTRL1: IF 152 kHz */
    0x10, 0xF6, /* MDMCFG4: 58 kHz filter, DRATE_E 6 */
    0x11, 0x83, /* MDMCFG3: 2400 baud */
    0x12, 0x40, /* MDMCFG2: DC filter, 4-FSK, no sync */
    0x13, 0x02, /* MDMCFG1 */
    0x15, 0x00, /* DEVIATN: 1.59 kHz (minimum) */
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
    DpmrDecoder dpmr;
    uint8_t proto; /* SdrProto */
    uint32_t overflows;
    uint32_t call_start[2]; /* tick of the call start per slot */
    bool call_open[2];
    uint32_t call_msg[2]; /* decoder view entry of the call */
    char clock[2][8];
    bool audio;
    /* last call per slot (cards on the HD screen) */
    DmrEvent last[2];
    bool have_last[2];
    uint32_t last_end[2];
    /* software AFC: FSCTRL0 follows the CC1101's frequency estimate while a signal is locked */
    int8_t afc;
    uint32_t afc_tick;
    /* raw capture for diagnosis (OK menu > Rohdaten) */
    File* raw;
    uint32_t raw_until;
    uint32_t raw_total;
    uint16_t raw_n;
    uint8_t raw_buf[RAW_BUF];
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

const char* dmr_preset_label(uint8_t i) {
    return presets[i % PRESET_COUNT].name;
}

uint8_t dmr_preset_proto(uint8_t i) {
    return presets[i % PRESET_COUNT].proto;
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

static uint8_t cc_status(uint8_t addr) {
    uint8_t tx[2] = {addr, 0}, rx[2] = {0};
    furi_hal_spi_acquire(cc_spi);
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
    furi_hal_spi_release(cc_spi);
    return rx[1];
}

static void cc_write(uint8_t addr, uint8_t value) {
    uint8_t tx[2] = {addr, value}, rx[2];
    furi_hal_spi_acquire(cc_spi);
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
    furi_hal_spi_release(cc_spi);
}

/* Moves the receiver towards the signal: the CC1101 crystal is often 5-10 kHz off at 433 MHz, more than the 2 kHz
 * between the DMR symbols. FREQEST is the offset the demodulator measured; FSCTRL0 shifts the synthesizer. */
static void afc_step(DmrCtx* c, bool signal) {
    const uint32_t now = furi_get_tick();
    if(!signal || now - c->afc_tick < 300) return;
    c->afc_tick = now;
    const int8_t est = (int8_t)cc_status(CC_FREQEST);
    if(est == 0) return;
    int step = est > 0 ? (est + 1) / 2 : (est - 1) / 2;
    int next = c->afc + step;
    if(next > AFC_LIMIT) next = AFC_LIMIT;
    if(next < -AFC_LIMIT) next = -AFC_LIMIT;
    if(next == c->afc) return;
    c->afc = (int8_t)next;
    cc_write(CC_FSCTRL0, (uint8_t)c->afc);
}

static int afc_hz(const DmrCtx* c) {
    return (int)c->afc * 1587;
}

/* ---------------------------------------------------------------- raw capture */

static void raw_flush(DmrCtx* c) {
    if(c->raw && c->raw_n) {
        storage_file_write(c->raw, c->raw_buf, c->raw_n);
        c->raw_total += c->raw_n;
    }
    c->raw_n = 0;
}

static void raw_stop(DmrCtx* c) {
    if(!c->raw) return;
    raw_flush(c);
    storage_file_close(c->raw);
    storage_file_free(c->raw);
    furi_record_close(RECORD_STORAGE);
    c->raw = NULL;
    char meta[DEC_META_LEN], text[DEC_TEXT_LEN], clock[8];
    sdr_clock(clock, sizeof(clock));
    snprintf(meta, sizeof(meta), "%s Rohdaten", clock);
    snprintf(
        text,
        sizeof(text),
        "%lu Bytes in apps_data/sdr/raw_%s_%lu.bin (bitte zur Auswertung schicken)",
        (unsigned long)c->raw_total,
        c->proto == SdrProtoDpmr ? "dpmr" : "dmr",
        (unsigned long)c->hz);
    decoder_view_add(c->app->decoder_view, meta, text);
    c->app->settings.dmr_raw = false;
    sdr_settings_save(&c->app->settings);
}

static void raw_start(DmrCtx* c) {
    if(c->raw) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("apps_data/sdr"));
    char path[72];
    snprintf(
        path,
        sizeof(path),
        EXT_PATH("apps_data/sdr/raw_%s_%lu.bin"),
        c->proto == SdrProtoDpmr ? "dpmr" : "dmr",
        (unsigned long)c->hz);
    c->raw = storage_file_alloc(storage);
    if(!storage_file_open(c->raw, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(c->raw);
        furi_record_close(RECORD_STORAGE);
        c->raw = NULL;
        c->app->settings.dmr_raw = false;
        decoder_view_set_status(c->app->decoder_view, "SD-Karte nicht beschreibbar");
        return;
    }
    c->raw_total = 0;
    c->raw_n = 0;
    c->raw_until = furi_get_tick() + RAW_SECONDS * 1000;
}

static void raw_put(DmrCtx* c, const uint8_t* data, int n) {
    if(!c->raw) return;
    while(n > 0) {
        int k = RAW_BUF - c->raw_n;
        if(k > n) k = n;
        memcpy(c->raw_buf + c->raw_n, data, (size_t)k);
        c->raw_n += (uint16_t)k;
        data += k;
        n -= k;
        if(c->raw_n == RAW_BUF) raw_flush(c);
    }
    if((int32_t)(furi_get_tick() - c->raw_until) >= 0) raw_stop(c);
}

static void show_tuning(DmrCtx* c) {
    char title[24], mhz[16];
    sdr_format_mhz(mhz, sizeof(mhz), c->hz);
    snprintf(title, sizeof(title), "%s %s", c->proto == SdrProtoDpmr ? "dPMR" : "DMR", mhz);
    decoder_view_set_title(c->app->decoder_view, title);
}

static void tune(DmrCtx* c) {
    subghz_devices_idle(c->device);
    subghz_devices_reset(c->device);
    subghz_devices_load_preset(
        c->device,
        FuriHalSubGhzPresetCustom,
        (uint8_t*)(c->proto == SdrProtoDpmr ? dpmr_regs : dmr_regs));
    /* keep the nominal frequency (channel list, display); the synthesizer rounds to ~400 Hz steps */
    subghz_devices_set_frequency(c->device, c->hz);
    if(c->afc) cc_write(CC_FSCTRL0, (uint8_t)c->afc);
    subghz_devices_flush_rx(c->device);
    subghz_devices_set_rx(c->device);
    dmr_reset(&c->dec);
    dpmr_reset(&c->dpmr);
    show_tuning(c);
}

static void apply_settings(DmrCtx* c) {
    const SdrSettings* s = &c->app->settings;
    c->dec.cc_filter = s->dmr_cc > 15 ? DMR_CC_ANY : s->dmr_cc;
    c->dec.ts_filter = s->dmr_ts;
    c->dec.voice_enabled = s->dmr_voice && c->audio;
    c->dpmr.voice_enabled = s->dmr_voice && c->audio;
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
        c->last[si] = *ev;
        c->have_last[si] = true;
        c->call_start[si] = furi_get_tick();
        c->call_open[si] = true;
        sdr_clock(c->clock[si], sizeof(c->clock[si]));
        format_call(c, ev, si, true, meta, text);
        c->call_msg[si] = decoder_view_add(app->decoder_view, meta, text);
        if(app->settings.beep && !app->settings.dmr_voice) sdr_audio_beep(1400, 60);
        break;
    case DmrEventCallInfo:
        c->last[si] = *ev;
        if(!c->call_open[si]) break;
        format_call(c, ev, si, true, meta, text);
        decoder_view_update(app->decoder_view, c->call_msg[si], meta, text);
        break;
    case DmrEventCallEnd:
        if(ev->ids_valid || !c->last[si].ids_valid) c->last[si] = *ev;
        c->last[si].voice_frames = ev->voice_frames;
        c->last[si].ber_permille = ev->ber_permille;
        c->last_end[si] = furi_get_tick();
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

/* ---------------------------------------------------------------- dPMR */

static void format_dpmr(DmrCtx* c, const DpmrEvent* ev, bool live, char* meta, char* text) {
    char cc[8] = "";
    if(ev->cc >= 0) snprintf(cc, sizeof(cc), " CC%d", ev->cc);
    char id[8];
    if(ev->dst_valid) {
        dpmr_id_string(ev->dst, id);
        snprintf(meta, DEC_META_LEN, "%s dPMR%s an %s", c->clock[0], cc, id);
    } else {
        snprintf(meta, DEC_META_LEN, "%s dPMR%s Sprache", c->clock[0], cc);
    }
    char who[16];
    if(ev->src_valid) {
        dpmr_id_string(ev->src, id);
        snprintf(who, sizeof(who), "ID %s", id);
    } else {
        snprintf(who, sizeof(who), "ID unbekannt");
    }
    const char* opts = ev->emergency ? " NOTRUF" : (ev->version == 3 ? " verschl." : "");
    const uint32_t secs = (furi_get_tick() - c->call_start[0]) / 1000u;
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

static void on_dpmr_event(const DpmrEvent* ev, void* context) {
    DmrCtx* c = context;
    RfSpectrumApp* app = c->app;
    char meta[DEC_META_LEN], text[DEC_TEXT_LEN];
    switch(ev->type) {
    case DpmrEventCallStart:
        c->call_start[0] = furi_get_tick();
        c->have_last[0] = true;
        c->call_open[0] = true;
        sdr_clock(c->clock[0], sizeof(c->clock[0]));
        format_dpmr(c, ev, true, meta, text);
        c->call_msg[0] = decoder_view_add(app->decoder_view, meta, text);
        if(app->settings.beep && !app->settings.dmr_voice) sdr_audio_beep(1400, 60);
        break;
    case DpmrEventCallInfo:
        if(!c->call_open[0]) break;
        format_dpmr(c, ev, true, meta, text);
        decoder_view_update(app->decoder_view, c->call_msg[0], meta, text);
        break;
    case DpmrEventCallEnd:
        c->last_end[0] = furi_get_tick();
        if(!c->call_open[0]) break;
        c->call_open[0] = false;
        format_dpmr(c, ev, false, meta, text);
        decoder_view_update(app->decoder_view, c->call_msg[0], meta, text);
        if(app->settings.log_to_sd) {
            char line[96], dst[8] = "", src[8] = "";
            if(ev->dst_valid) dpmr_id_string(ev->dst, dst);
            if(ev->src_valid) dpmr_id_string(ev->src, src);
            snprintf(
                line,
                sizeof(line),
                "%lu;dpmr;%d;%s;%s;%lu;%u",
                (unsigned long)c->hz,
                ev->cc,
                dst,
                src,
                (unsigned long)((furi_get_tick() - c->call_start[0]) / 1000u),
                ev->ber_permille);
            sdr_log(app, "dmr.csv", line);
        }
        break;
    }
}

static void on_dpmr_voice(const uint8_t frame[DPMR_AMBE_BYTES], void* context) {
    UNUSED(context);
    sdr_audio_voice(frame);
}

/* ---------------------------------------------------------------- HD cards and statistics */

static void ago(char* out, size_t len, uint32_t since) {
    const uint32_t s = (furi_get_tick() - since) / 1000u;
    if(s < 3600) {
        snprintf(out, len, "vor %lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    } else {
        snprintf(out, len, "vor %lu h", (unsigned long)(s / 3600));
    }
}

static void dmr_cards(DmrCtx* c) {
    const bool two = c->dec.source_bs || c->dec.lock_ts;
    for(int si = 0; si < 2; si++) {
        DecCard card;
        memset(&card, 0, sizeof(card));
        if(si == 1 && !two) {
            decoder_view_set_card(c->app->decoder_view, 1, &card);
            continue;
        }
        card.used = true;
        snprintf(card.label, sizeof(card.label), two ? "TS%d" : "Direkt", si + 1);
        const bool live = c->call_open[si] && c->dec.slot[si].active;
        card.live = live;
        if(!c->have_last[si]) {
            snprintf(card.head, sizeof(card.head), "-");
            snprintf(card.line1, sizeof(card.line1), "kein Ruf");
            snprintf(card.line2, sizeof(card.line2), "%s", c->dec.locked ? "Sync" : "warte");
        } else {
            const DmrEvent* ev = &c->last[si];
            const bool ids = live ? c->dec.slot[si].ids_valid || ev->ids_valid : ev->ids_valid;
            const DmrEvent* info = live && c->dec.slot[si].ids_valid ? &c->dec.slot[si].info : ev;
            if(ids) {
                snprintf(card.head, sizeof(card.head), "%s %lu", info->group ? "TG" : "Privat", (unsigned long)info->dst);
                snprintf(card.line1, sizeof(card.line1), "ID %lu", (unsigned long)info->src);
            } else {
                snprintf(card.head, sizeof(card.head), "Sprache");
                snprintf(card.line1, sizeof(card.line1), "ID ...");
            }
            const uint8_t cc = live ? c->dec.slot[si].cc : ev->cc;
            char ccs[6] = "CC?";
            if(cc <= 15) snprintf(ccs, sizeof(ccs), "CC%u", cc);
            if(live) {
                snprintf(
                    card.line2,
                    sizeof(card.line2),
                    "%s  %lu s",
                    ccs,
                    (unsigned long)((furi_get_tick() - c->call_start[si]) / 1000u));
            } else {
                char a[16];
                ago(a, sizeof(a), c->last_end[si]);
                snprintf(
                    card.line2,
                    sizeof(card.line2),
                    "%s  %s  BER %u.%u %%",
                    ccs,
                    a,
                    ev->ber_permille / 10,
                    ev->ber_permille % 10);
            }
            if(ids && (info->service & 0x80)) snprintf(card.flag, sizeof(card.flag), "NOTRUF");
            else if(ids && (info->service & 0x40)) snprintf(card.flag, sizeof(card.flag), "verschl.");
        }
        decoder_view_set_card(c->app->decoder_view, (uint8_t)si, &card);
    }
    const uint32_t emb = c->dec.emb_ok + c->dec.emb_bad;
    char stats[48];
    const int af = afc_hz(c);
    snprintf(
        stats,
        sizeof(stats),
        "Sync %lu  EMB %lu%%  AFC %c%d.%d kHz%s",
        (unsigned long)c->dec.syncs,
        (unsigned long)(emb ? c->dec.emb_ok * 100u / emb : 0),
        af < 0 ? '-' : '+',
        (af < 0 ? -af : af) / 1000,
        ((af < 0 ? -af : af) % 1000) / 100,
        c->raw ? "  REC" : "");
    decoder_view_set_stats(c->app->decoder_view, stats);
}

static void dpmr_cards(DmrCtx* c) {
    DecCard card;
    memset(&card, 0, sizeof(card));
    card.used = true;
    snprintf(card.label, sizeof(card.label), "dPMR");
    const DpmrEvent* ev = &c->dpmr.call;
    card.live = c->call_open[0] && c->dpmr.active;
    char id[8];
    if(!c->have_last[0]) {
        snprintf(card.head, sizeof(card.head), "-");
        snprintf(card.line1, sizeof(card.line1), "kein Ruf");
        snprintf(card.line2, sizeof(card.line2), "%s", c->dpmr.locked ? "Sync" : "warte");
    } else {
        if(ev->dst_valid) {
            dpmr_id_string(ev->dst, id);
            snprintf(card.head, sizeof(card.head), "an %s", id);
        } else {
            snprintf(card.head, sizeof(card.head), "Sprache");
        }
        if(ev->src_valid) {
            dpmr_id_string(ev->src, id);
            snprintf(card.line1, sizeof(card.line1), "ID %s", id);
        } else {
            snprintf(card.line1, sizeof(card.line1), "ID ...");
        }
        char ccs[6] = "CC?";
        if(ev->cc >= 0) snprintf(ccs, sizeof(ccs), "CC%d", ev->cc);
        if(card.live) {
            snprintf(
                card.line2,
                sizeof(card.line2),
                "%s  %lu s",
                ccs,
                (unsigned long)((furi_get_tick() - c->call_start[0]) / 1000u));
        } else {
            char a[16];
            ago(a, sizeof(a), c->last_end[0]);
            snprintf(card.line2, sizeof(card.line2), "%s  %s", ccs, a);
        }
        if(ev->emergency) snprintf(card.flag, sizeof(card.flag), "NOTRUF");
        else if(ev->version == 3) snprintf(card.flag, sizeof(card.flag), "verschl.");
    }
    decoder_view_set_card(c->app->decoder_view, 0, &card);
    DecCard none;
    memset(&none, 0, sizeof(none));
    decoder_view_set_card(c->app->decoder_view, 1, &none);
    const uint32_t cch = c->dpmr.cch_ok + c->dpmr.cch_bad;
    char stats[48];
    const int af = afc_hz(c);
    snprintf(
        stats,
        sizeof(stats),
        "Sync %lu  CCH %lu%%  AFC %c%d.%d kHz%s",
        (unsigned long)c->dpmr.syncs,
        (unsigned long)(cch ? c->dpmr.cch_ok * 100u / cch : 0),
        af < 0 ? '-' : '+',
        (af < 0 ? -af : af) / 1000,
        ((af < 0 ? -af : af) % 1000) / 100,
        c->raw ? "  REC" : "");
    decoder_view_set_stats(c->app->decoder_view, stats);
}

static void handle_key(DmrCtx* c, int8_t key) {
    if(key == 1 || key == -1) {
        int idx = -1;
        for(int i = 0; i < PRESET_COUNT; i++) {
            if(presets[i].hz == c->hz) idx = i;
        }
        idx = idx < 0 ? 0 : (idx + PRESET_COUNT + key) % PRESET_COUNT;
        c->hz = presets[idx].hz;
        c->proto = presets[idx].proto;
    } else {
        const uint8_t si = c->app->settings.dmr_step < 3 ? c->app->settings.dmr_step : 0;
        const uint32_t step = c->proto == SdrProtoDpmr ? 6250 : steps_hz[si];
        const uint32_t next = key > 0 ? c->hz + step : c->hz - step;
        if(subghz_devices_is_frequency_valid(c->device, next)) c->hz = next;
    }
    c->app->settings.dmr_hz = c->hz;
    c->app->settings.dmr_proto = c->proto;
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
    dpmr_init(&c->dpmr, on_dpmr_event, on_dpmr_voice, c);
    c->audio = true; /* sdr_app.c starts the audio thread with every decoder */
    apply_settings(c);

    subghz_devices_init();
    c->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    c->hz = app->settings.dmr_hz;
    c->proto = app->settings.dmr_proto < SdrProtoCount ? app->settings.dmr_proto : SdrProtoDmr;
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
            if(app->settings.dmr_hz != c->hz || app->settings.dmr_proto != c->proto) {
                if(c->call_open[0] || c->call_open[1]) {
                    dmr_signal_lost(&c->dec);
                    dpmr_signal_lost(&c->dpmr);
                }
                c->hz = app->settings.dmr_hz;
                c->proto = app->settings.dmr_proto < SdrProtoCount ? app->settings.dmr_proto : SdrProtoDmr;
                tune(c);
            }
        }

        /* 1200 bytes/s: the 64-byte FIFO lasts ~50 ms, poll every 8 ms */
        const int n = cc_read_fifo(buf, sizeof(buf));
        const bool dpmr = c->proto == SdrProtoDpmr;
        if(n < 0) {
            c->overflows++;
            if(dpmr) {
                dpmr_signal_lost(&c->dpmr);
            } else {
                dmr_signal_lost(&c->dec);
            }
        } else if(n > 0) {
            raw_put(c, buf, n);
            if(dpmr) {
                dpmr_feed_bytes(&c->dpmr, buf, (size_t)n);
            } else {
                dmr_feed_bytes(&c->dec, buf, (size_t)n);
            }
        }
        if(n < 16) furi_delay_ms(8);
        afc_step(c, dpmr ? c->dpmr.locked : c->dec.locked);
        if(app->settings.dmr_raw && !c->raw) raw_start(c);
        if(!app->settings.dmr_raw && c->raw) raw_stop(c);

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
            if(dpmr && c->call_open[0] && c->dpmr.active) {
                char meta[DEC_META_LEN], text[DEC_TEXT_LEN];
                format_dpmr(c, &c->dpmr.call, true, meta, text);
                decoder_view_update(app->decoder_view, c->call_msg[0], meta, text);
            }
            for(int si = 0; si < 2 && !dpmr; si++) {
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
            if(dpmr) {
                dpmr_cards(c);
            } else {
                dmr_cards(c);
            }
            char info[24];
            if(dpmr) {
                if(c->dpmr.active) {
                    snprintf(info, sizeof(info), "Ruf");
                } else if(c->dpmr.locked) {
                    snprintf(info, sizeof(info), "Sync");
                } else if(c->overflows) {
                    snprintf(info, sizeof(info), "Ueberlauf");
                    c->overflows = 0;
                } else {
                    snprintf(info, sizeof(info), "%s", dmr_preset_name(c->hz));
                }
            } else if(c->dec.slot[0].active || c->dec.slot[1].active) {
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
    dpmr_signal_lost(&c->dpmr);
    raw_stop(c);
    subghz_devices_idle(c->device);
    subghz_devices_sleep(c->device);
    furi_hal_power_insomnia_exit();

done:
    subghz_devices_deinit();
    free(c);
    return 0;
}
