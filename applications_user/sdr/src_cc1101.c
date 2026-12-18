/* Sub-GHz sweep with the built-in CC1101.
 *
 * Same method as the firmware's Sub-GHz spectrum worker: per column the
 * synthesizer is calibrated once (FREQ + FSCAL cached), later sweeps only
 * retune, switch to RX, wait for the RSSI to settle and read it. Register
 * access goes straight over the shared SPI bus. */
#include "rf_spectrum.h"

#include <furi_hal_spi.h>
#include <furi_hal_subghz.h>
#include <furi_hal_power.h>
#include <string.h>

#define CC_IOCFG0    0x02
#define CC_PKTCTRL0  0x08
#define CC_FSCTRL1   0x0B
#define CC_DEVIATN   0x15
#define CC_FREQ2     0x0D
#define CC_MDMCFG4   0x10
#define CC_MDMCFG3   0x11
#define CC_MDMCFG2   0x12
#define CC_AGCCTRL2  0x1B
#define CC_AGCCTRL1  0x1C
#define CC_AGCCTRL0  0x1D
#define CC_FSCAL3    0x23
#define CC_MARCSTATE 0x35
#define CC_SCAL      0x33
#define CC_SRX       0x34
#define CC_SIDLE     0x36
#define CC_BURST     0x40
#define CC_READ      0x80

#define CC_STATE_IDLE 0x01
#define CC_STATE_RX   0x0D

#define CC_QUARTZ 26000000ULL

typedef struct {
    const char* name;
    uint32_t start_khz;
    uint32_t span_khz;
} Cc1101Window;

static const Cc1101Window cc_windows[] = {
    {"433.92 +-1", 432920, 2000},
    {"433.92 +-5", 428920, 10000},
    {"387-464", 387000, 77000},
    {"315 +-1", 314000, 2000},
    {"300-348", 300000, 48000},
    {"868.3 +-1", 867300, 2000},
    {"868 +-5", 863000, 10000},
    {"LoRa 869.4-869.7", 869350, 400}, /* Meshtastic 869.525, MeshCore 869.618 */
    {"POCSAG 466", 465900, 500}, /* e*Message 466.075 / 466.230 */
    {"DAPNET 439.99", 439900, 200},
    {"915 +-4", 911000, 8000},
    {"779-928", 779000, 149000},
};

uint8_t cc1101_preset_count(void) {
    return COUNT_OF(cc_windows);
}

const char* cc1101_preset_label(uint8_t preset) {
    return preset < COUNT_OF(cc_windows) ? cc_windows[preset].name : "?";
}

/* CC1101 channel filters, ascending, with the MDMCFG4 upper nibble. */
static const struct {
    uint32_t bw;
    uint8_t nibble;
} cc_bw[] = {
    {58000, 0xF},
    {68000, 0xE},
    {81000, 0xD},
    {102000, 0xC},
    {116000, 0xB},
    {135000, 0xA},
    {162000, 0x9},
    {203000, 0x8},
    {232000, 0x7},
    {270000, 0x6},
    {325000, 0x5},
    {406000, 0x4},
    {464000, 0x3},
    {541000, 0x2},
    {650000, 0x1},
    {812000, 0x0},
};

typedef struct {
    uint8_t freq[3];
    uint8_t fscal[3];
    bool valid;
    bool tried;
} CcPoint;

typedef struct {
    int active; /* preset whose cache is loaded, -1 = none */
    uint32_t settle_us;
    CcPoint points[SPEC_W];
    /* listening on the marker */
    uint32_t listen_hz;
    uint8_t listen_mode; /* ListenMode, ListenOff = sweeping */
    bool listen_open; /* squelch open: demodulator on the speaker */
    float last[SPEC_W]; /* last sweep, shown frozen while listening */
    SpecWindow last_win;
} CcCtx;

static FuriHalSpiBusHandle* const cc_spi = &furi_hal_spi_bus_handle_subghz;

static void cc_strobe(uint8_t cmd) {
    uint8_t rx = 0;
    furi_hal_spi_bus_trx(cc_spi, &cmd, &rx, 1, 50);
}

static void cc_write(uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {reg, value}, rx[2];
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
}

static void cc_write3(uint8_t reg, const uint8_t* data) {
    uint8_t tx[4] = {reg | CC_BURST, data[0], data[1], data[2]}, rx[4];
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 4, 50);
}

static void cc_read3(uint8_t reg, uint8_t* data) {
    uint8_t tx[4] = {reg | CC_BURST | CC_READ, 0, 0, 0}, rx[4] = {0};
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 4, 50);
    memcpy(data, &rx[1], 3);
}

static uint8_t cc_marcstate(void) {
    /* Status registers need the burst bit. */
    uint8_t tx[2] = {CC_MARCSTATE | CC_BURST | CC_READ, 0}, rx[2] = {0};
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
    return rx[1] & 0x1F;
}

static bool cc_wait(uint8_t state, uint32_t timeout_us) {
    for(uint32_t t = 0; t < timeout_us; t += 20) {
        if(cc_marcstate() == state) return true;
        furi_delay_us(20);
    }
    return false;
}

static bool cc_calibrate(uint32_t hz, CcPoint* p) {
    const uint64_t word = ((uint64_t)hz << 16) / CC_QUARTZ;
    p->freq[0] = (word >> 16) & 0xFF;
    p->freq[1] = (word >> 8) & 0xFF;
    p->freq[2] = word & 0xFF;
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    bool ok = cc_wait(CC_STATE_IDLE, 1000);
    if(ok) {
        cc_write3(CC_FREQ2, p->freq);
        cc_strobe(CC_SCAL);
        furi_delay_us(100);
        ok = cc_wait(CC_STATE_IDLE, 10000);
    }
    if(ok) cc_read3(CC_FSCAL3, p->fscal);
    furi_hal_spi_release(cc_spi);
    p->valid = ok;
    return ok;
}

static bool cc_tune(const CcPoint* p) {
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    bool ok = cc_wait(CC_STATE_IDLE, 1000);
    if(ok) {
        cc_write3(CC_FREQ2, p->freq);
        cc_write3(CC_FSCAL3, p->fscal);
        cc_strobe(CC_SRX);
        ok = cc_wait(CC_STATE_RX, 2000);
    }
    furi_hal_spi_release(cc_spi);
    return ok;
}

/* Registers of the RSSI sweep (also restored after listening). */
static bool cc_sweep_regs(void) {
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    cc_wait(CC_STATE_IDLE, 1000);
    cc_write(CC_IOCFG0, 0x2E); /* GDO0 high impedance */
    cc_write(CC_PKTCTRL0, 0x32); /* async serial, infinite (no FIFO use while sweeping) */
    cc_write(CC_FSCTRL1, 0x06); /* IF 152 kHz */
    cc_write(CC_MDMCFG2, 0x30); /* OOK, no sync word */
    cc_write(CC_MDMCFG3, 0x7F);
    cc_write(CC_AGCCTRL2, 0x07); /* all gain settings, max LNA */
    cc_write(CC_AGCCTRL1, 0x08);
    cc_write(CC_AGCCTRL0, 0x30);
    const bool alive = cc_marcstate() == CC_STATE_IDLE;
    furi_hal_spi_release(cc_spi);
    return alive;
}

static bool cc1101_start(RfSpectrumApp* app, char* err, size_t err_len) {
    CcCtx* ctx = calloc(1, sizeof(CcCtx));
    if(!ctx) {
        snprintf(err, err_len, "Kein Speicher");
        return false;
    }
    ctx->active = -1;
    app->source_ctx = ctx;

    furi_hal_power_insomnia_enter();
    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    const bool alive = cc_sweep_regs();
    if(!alive) {
        snprintf(err, err_len, "CC1101 antwortet nicht");
        return false;
    }
    return true;
}

static void cc1101_load_window(CcCtx* ctx, int preset) {
    const Cc1101Window* w = &cc_windows[preset];
    const uint32_t step = (w->span_khz * 1000u) / SPEC_W;
    uint32_t bw = cc_bw[COUNT_OF(cc_bw) - 1].bw;
    uint8_t nibble = cc_bw[COUNT_OF(cc_bw) - 1].nibble;
    for(size_t i = 0; i < COUNT_OF(cc_bw); i++) {
        if(cc_bw[i].bw >= step) {
            bw = cc_bw[i].bw;
            nibble = cc_bw[i].nibble;
            break;
        }
    }
    /* RF band switch (T-Embed) for the window centre; also sets FREQ. */
    furi_hal_subghz_idle();
    furi_hal_subghz_set_frequency_and_path((w->start_khz + w->span_khz / 2) * 1000u);
    furi_hal_spi_acquire(cc_spi);
    cc_write(CC_MDMCFG4, (uint8_t)((nibble << 4) | 0x07));
    furi_hal_spi_release(cc_spi);

    uint32_t settle = 60000000u / bw; /* ~ a few filter time constants */
    if(settle < 300) settle = 300;
    if(settle > 1200) settle = 1200;
    ctx->settle_us = settle;
    memset(ctx->points, 0, sizeof(ctx->points));
    ctx->active = preset;
}

static bool cc1101_sweep(
    RfSpectrumApp* app,
    float* level,
    uint8_t* overlay,
    SpecWindow* win,
    char* info) {
    UNUSED(overlay);
    CcCtx* ctx = app->source_ctx;
    int preset = app->cc1101_preset;
    if(preset != ctx->active) cc1101_load_window(ctx, preset);

    const Cc1101Window* w = &cc_windows[preset];
    const uint32_t step = (w->span_khz * 1000u) / SPEC_W;
    win->f_start_khz = w->start_khz;
    win->f_step_hz = step;
    win->db_min = -110.0f;
    win->db_max = -30.0f;
    win->unit = "dBm";
    snprintf(win->title, sizeof(win->title), "CC1101 %s", w->name);
    snprintf(info, 16, "%u/%u", (unsigned)(preset + 1), (unsigned)COUNT_OF(cc_windows));

    for(int i = 0; i < SPEC_W && app->worker_run; i++) {
        if(app->cc1101_preset != preset) return false; /* window changed */
        const uint32_t hz = w->start_khz * 1000u + step * (uint32_t)i + step / 2;
        CcPoint* p = &ctx->points[i];
        if(!furi_hal_subghz_is_frequency_valid(hz)) {
            level[i] = SPEC_NONE;
            continue;
        }
        if(!p->valid) {
            if(p->tried || !cc_calibrate(hz, p)) {
                p->tried = true;
                level[i] = SPEC_NONE;
                continue;
            }
        }
        if(!cc_tune(p)) {
            p->valid = false;
            level[i] = SPEC_NONE;
            continue;
        }
        furi_delay_us(ctx->settle_us);
        float rssi = furi_hal_subghz_get_rssi();
        const float again = furi_hal_subghz_get_rssi();
        if(again > rssi) rssi = again;
        level[i] = rssi;
        if((i & 15) == 15) furi_thread_yield();
    }
    memcpy(ctx->last, level, sizeof(ctx->last));
    ctx->last_win = *win;
    return true;
}

/* Listening: the CC1101 sits on the marker frequency, its demodulator output (GDO0, asynchronous) goes to the
 * speaker. FM: 2-FSK slicer (hard-limited audio, intelligible for narrow FM voice); AM: OOK slicer. The squelch
 * mutes below its level. The screen keeps the last sweep, the marker column shows the live level. */
static void listen_tune(CcCtx* ctx, uint32_t hz, uint8_t mode) {
    furi_hal_subghz_idle();
    furi_hal_subghz_set_frequency_and_path(hz);
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    cc_wait(CC_STATE_IDLE, 1000);
    cc_write(CC_IOCFG0, 0x0D); /* GDO0: asynchronous serial data out */
    cc_write(CC_PKTCTRL0, 0x32);
    cc_write(CC_MDMCFG4, 0xFC); /* 58 kHz filter, high data rate: no extra smoothing of the audio */
    cc_write(CC_MDMCFG3, 0x93);
    cc_write(CC_MDMCFG2, mode == ListenAm ? 0x30 : 0x00); /* OOK / 2-FSK, no sync */
    cc_write(CC_DEVIATN, 0x15); /* ~5 kHz (narrow FM) */
    cc_write(CC_AGCCTRL2, 0x43);
    cc_write(CC_AGCCTRL1, 0x40);
    cc_write(CC_AGCCTRL0, 0x91);
    cc_strobe(CC_SRX);
    cc_wait(CC_STATE_RX, 2000);
    furi_hal_spi_release(cc_spi);
    ctx->listen_hz = hz;
    ctx->listen_mode = mode;
    ctx->listen_open = false;
    ctx->active = -1; /* the sweep must reload its window afterwards */
}

static void listen_stop(CcCtx* ctx) {
    if(ctx->listen_mode == ListenOff) return;
    sdr_audio_mirror(false);
    ctx->listen_mode = ListenOff;
    ctx->listen_open = false;
    cc_sweep_regs();
}

bool cc1101_listen(RfSpectrumApp* app, uint8_t marker, float* level, SpecWindow* win, char* info) {
    CcCtx* ctx = app->source_ctx;
    const uint8_t mode = app->settings.listen;
    if(!ctx) return false;
    if(mode == ListenOff || !ctx->last_win.f_step_hz) {
        listen_stop(ctx);
        return false; /* sweep instead */
    }
    const SpecWindow* lw = &ctx->last_win;
    const uint32_t hz = lw->f_start_khz * 1000u + lw->f_step_hz * marker + lw->f_step_hz / 2;
    if(!furi_hal_subghz_is_frequency_valid(hz)) {
        listen_stop(ctx);
        return false;
    }
    if(hz != ctx->listen_hz || mode != ctx->listen_mode) listen_tune(ctx, hz, mode);

    furi_delay_ms(40);
    const float rssi = furi_hal_subghz_get_rssi();
    const bool open = app->settings.squelch == 0 || rssi >= (float)app->settings.squelch;
    if(open != ctx->listen_open) {
        ctx->listen_open = open;
        sdr_audio_mirror(open);
    }

    memcpy(level, ctx->last, sizeof(ctx->last));
    for(int d = -1; d <= 1; d++) {
        const int x = (int)marker + d;
        if(x >= 0 && x < SPEC_W) level[x] = rssi;
    }
    *win = *lw;
    snprintf(win->title, sizeof(win->title), "%s %lu.%03lu", mode == ListenAm ? "AM" : "FM",
             (unsigned long)(hz / 1000000u), (unsigned long)((hz / 1000u) % 1000u));
    snprintf(info, 16, "%s", open ? "Ton" : "Squelch");
    return true;
}

static void cc1101_stop(RfSpectrumApp* app) {
    if(!app->source_ctx) return; /* start failed before touching the radio */
    listen_stop(app->source_ctx);
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    furi_hal_power_insomnia_exit();
    free(app->source_ctx);
    app->source_ctx = NULL;
}

const SourceDriver source_cc1101 = {
    .name = "Sub-GHz (CC1101)",
    .start = cc1101_start,
    .sweep = cc1101_sweep,
    .stop = cc1101_stop,
};
