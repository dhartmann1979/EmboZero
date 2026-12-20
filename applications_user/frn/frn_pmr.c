/* FRN for Embo Zero: PMR446 analog channel through the CC1101 (see frn_pmr.h, DSP in frn_fm.c).
 *
 * One thread owns the CC1101 and the GDO0 bit stream (I2S1, furi_hal_subghz_bits):
 *   RX  2-FSK async, slicer on GDO0 -> bit stream -> frn_fm_demod -> callback; RSSI every 32 ms for the squelch;
 *       software AFC: the mean bit density during a carrier says on which side of the channel we sit.
 *   TX  queued 8 kHz audio -> frn_fm_mod (sigma-delta) -> GDO0 -> CC1101 modulator (+-2.6 kHz).
 * The CC1101 registers are written directly over the shared SPI bus, like the SDR app does. */
#include "frn_pmr.h"

#include <furi.h>
#include <furi_hal_spi.h>
#include <furi_hal_subghz.h>
#include <furi_hal_subghz_bits.h>
#include <furi_hal_power.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TAG "FrnPmr"

#define CC_IOCFG0    0x02
#define CC_PKTCTRL0  0x08
#define CC_FSCTRL1   0x0B
#define CC_FREQ2     0x0D
#define CC_MDMCFG4   0x10
#define CC_MDMCFG3   0x11
#define CC_MDMCFG2   0x12
#define CC_DEVIATN   0x15
#define CC_MCSM0     0x18
#define CC_FOCCFG    0x19
#define CC_AGCCTRL2  0x1B
#define CC_AGCCTRL1  0x1C
#define CC_AGCCTRL0  0x1D
#define CC_FREND1    0x21
#define CC_FREND0    0x22
#define CC_PATABLE   0x3E
#define CC_SRX       0x34
#define CC_STX       0x35
#define CC_SIDLE     0x36
#define CC_SFRX      0x3A
#define CC_SFTX      0x3B
#define CC_MARCSTATE 0x35
#define CC_BURST     0x40
#define CC_READ      0x80

#define CC_STATE_IDLE 0x01
#define CC_STATE_RX   0x0D
#define CC_STATE_TX   0x13

#define BLOCK_SAMPLES 128 /* 16 ms at 8 kHz */
#define BLOCK_WORDS   (BLOCK_SAMPLES * FRN_FM_WORDS_PER_SAMPLE)
#define TX_RING       (8000 * 3 / 2) /* 1.5 s */

static const uint8_t pa_levels[4] = {0x34, 0x60, 0x84, 0xC0};

struct FrnPmr {
    FrnPmrConfig cfg;
    volatile bool cfg_dirty;
    FrnPmrAudioCb cb;
    void* ctx;

    volatile bool run;
    volatile bool want_tx;
    volatile bool tx;
    volatile bool cos;
    volatile float rssi;
    volatile float level_db;
    volatile bool tone_ok;
    volatile int32_t afc_hz;

    FuriMutex* lock;
    int16_t* ring;
    size_t r_head, r_count;

    FrnFmDemod* dem;
    FrnFmMod* mod;
    uint32_t* words;
    int16_t* pcm;
    FuriThread* thread;
};

/* ------------------------------------------------------------------ CC1101 */

static FuriHalSpiBusHandle* const cc_spi = &furi_hal_spi_bus_handle_subghz;

static void cc_strobe(uint8_t cmd) {
    uint8_t rx = 0;
    furi_hal_spi_bus_trx(cc_spi, &cmd, &rx, 1, 50);
}

static void cc_write(uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {reg, value}, rx[2];
    furi_hal_spi_bus_trx(cc_spi, tx, rx, 2, 50);
}

static uint8_t cc_marcstate(void) {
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

/* Narrow FM in asynchronous serial mode: GDO0 = slicer out (RX) / modulator in (TX). FOC off: the software AFC
 * corrects the crystal offset, the hardware loop would follow (and cancel) the voice. */
static void cc_config(bool tx, uint8_t power) {
    cc_write(CC_IOCFG0, 0x0D);
    cc_write(CC_PKTCTRL0, 0x32);
    cc_write(CC_FSCTRL1, 0x06);
    cc_write(CC_MDMCFG4, tx ? 0xFD : 0xFC); /* 58 kHz filter; TX samples GDO0 at 8x 250 kBaud */
    cc_write(CC_MDMCFG3, tx ? 0x3B : 0x93);
    cc_write(CC_MDMCFG2, 0x00); /* 2-FSK, no sync word */
    cc_write(CC_DEVIATN, 0x05); /* 2.58 kHz: PMR446 peak deviation */
    cc_write(CC_MCSM0, 0x08);
    cc_write(CC_FOCCFG, 0x00);
    cc_write(CC_AGCCTRL2, 0x43);
    cc_write(CC_AGCCTRL1, 0x40);
    cc_write(CC_AGCCTRL0, 0x91);
    cc_write(CC_FREND1, 0x56);
    cc_write(CC_FREND0, 0x10);
    uint8_t t[9] = {CC_PATABLE | CC_BURST, pa_levels[power & 3], 0, 0, 0, 0, 0, 0, 0}, r[9];
    furi_hal_spi_bus_trx(cc_spi, t, r, sizeof(t), 50);
}

static void radio_tune(FrnPmr* p, bool tx) {
    const uint32_t hz = (uint32_t)((int32_t)p->cfg.freq_hz + p->afc_hz);
    furi_hal_subghz_idle();
    furi_hal_subghz_set_frequency_and_path(hz); /* band switch, FREQ, calibration */
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    cc_wait(CC_STATE_IDLE, 2000);
    cc_config(tx, p->cfg.power);
    if(!tx) {
        cc_strobe(CC_SFRX);
        cc_strobe(CC_SRX);
        cc_wait(CC_STATE_RX, 2000);
    }
    furi_hal_spi_release(cc_spi);
}

/* ------------------------------------------------------------------ thread */

static void rx_start(FrnPmr* p) {
    radio_tune(p, false);
    furi_hal_subghz_bits_start(false, FRN_FM_FRAME_RATE);
    frn_fm_demod_init(p->dem, p->cfg.tone_hz, true);
    p->tx = false;
}

static void tx_start(FrnPmr* p) {
    furi_hal_subghz_bits_stop();
    radio_tune(p, true);
    frn_fm_mod_init(p->mod, p->cfg.tone_hz, p->cfg.tx_gain_db);
    if(!furi_hal_subghz_bits_start(true, FRN_FM_FRAME_RATE)) {
        rx_start(p);
        return;
    }
    /* pre-fill: carrier with tone before the strobe, so the modulator never sees an idle pin */
    frn_fm_mod_run(p->mod, NULL, BLOCK_SAMPLES, p->words);
    furi_hal_subghz_bits_write(p->words, BLOCK_WORDS, 50);
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SFTX);
    cc_strobe(CC_STX);
    const bool ok = cc_wait(CC_STATE_TX, 2000);
    furi_hal_spi_release(cc_spi);
    if(!ok) FURI_LOG_W(TAG, "no TX state");
    p->tx = true;
}

static void tx_stop(FrnPmr* p) {
    /* short tail of silence (and tone) so the last syllable leaves the DMA */
    for(int i = 0; i < 2; i++) {
        frn_fm_mod_run(p->mod, NULL, BLOCK_SAMPLES, p->words);
        furi_hal_subghz_bits_write(p->words, BLOCK_WORDS, 50);
    }
    furi_delay_ms(40);
    furi_hal_spi_acquire(cc_spi);
    cc_strobe(CC_SIDLE);
    cc_wait(CC_STATE_IDLE, 2000);
    furi_hal_spi_release(cc_spi);
    furi_hal_subghz_bits_stop();
    rx_start(p);
}

static size_t ring_pop(FrnPmr* p, int16_t* out, size_t n) {
    furi_mutex_acquire(p->lock, FuriWaitForever);
    size_t got = 0;
    while(got < n && p->r_count) {
        out[got++] = p->ring[p->r_head];
        p->r_head = (p->r_head + 1) % TX_RING;
        p->r_count--;
    }
    furi_mutex_release(p->lock);
    return got;
}

static float peak_db(float peak) {
    return peak > 0.00003f ? 20.f * log10f(peak) : -90.f;
}

static int32_t pmr_thread(void* ctx) {
    FrnPmr* p = ctx;
    rx_start(p);
    uint32_t rssi_at = 0, afc_at = 0;
    while(p->run) {
        if(p->cfg_dirty) {
            p->cfg_dirty = false;
            if(!p->tx) {
                furi_hal_subghz_bits_stop();
                rx_start(p);
            }
        }
        if(p->want_tx && !p->tx) tx_start(p);
        if(!p->want_tx && p->tx) tx_stop(p);

        if(p->tx) {
            const size_t got = ring_pop(p, p->pcm, BLOCK_SAMPLES);
            if(got < BLOCK_SAMPLES) memset(p->pcm + got, 0, (BLOCK_SAMPLES - got) * sizeof(int16_t));
            frn_fm_mod_run(p->mod, p->pcm, BLOCK_SAMPLES, p->words);
            p->level_db = peak_db(p->mod->peak);
            furi_hal_subghz_bits_write(p->words, BLOCK_WORDS, 100); /* paced by the DMA */
            continue;
        }

        const size_t w = furi_hal_subghz_bits_read(p->words, BLOCK_WORDS, 100);
        if(w < BLOCK_WORDS) {
            furi_delay_ms(5);
            continue;
        }
        const size_t n = frn_fm_demod_run(p->dem, p->words, w, p->pcm);
        const uint32_t now = furi_get_tick();
        if(now - rssi_at >= 32) {
            rssi_at = now;
            p->rssi = furi_hal_subghz_get_rssi();
        }
        const bool carrier = p->rssi >= (float)p->cfg.squelch_dbm;
        p->tone_ok = p->dem->tone_ok;
        p->cos = carrier && (!p->cfg.tone_squelch || p->cfg.tone_hz <= 0 || p->dem->tone_ok);
        p->level_db = p->cos ? peak_db(p->dem->peak) : -90.f;
        if(p->cb) p->cb(p->ctx, p->pcm, n);

        /* software AFC: bias > 0 = more time above the centre = the signal sits higher than we listen */
        if(p->cfg.afc && carrier && now - afc_at > 1500) {
            const float b = p->dem->bias;
            if(b > 0.08f || b < -0.08f) {
                afc_at = now;
                int32_t a = p->afc_hz + (b > 0 ? 400 : -400);
                if(a > 15000) a = 15000;
                if(a < -15000) a = -15000;
                p->afc_hz = a;
                furi_hal_subghz_bits_stop();
                rx_start(p);
                FURI_LOG_I(TAG, "AFC %ld Hz (bias %.2f)", (long)a, (double)b);
            }
        }
    }
    if(p->tx) {
        furi_hal_spi_acquire(cc_spi);
        cc_strobe(CC_SIDLE);
        furi_hal_spi_release(cc_spi);
    }
    furi_hal_subghz_bits_stop();
    return 0;
}

/* ------------------------------------------------------------------ public */

bool frn_pmr_tx_allowed(uint32_t hz) {
    return furi_hal_subghz_is_frequency_valid(hz) && furi_hal_subghz_is_tx_allowed(hz);
}

FrnPmr* frn_pmr_alloc(const FrnPmrConfig* cfg, FrnPmrAudioCb cb, void* ctx, char* err, size_t err_len) {
    if(!furi_hal_subghz_is_frequency_valid(cfg->freq_hz)) {
        snprintf(err, err_len, "Frequenz nicht erlaubt");
        return NULL;
    }
    furi_hal_power_insomnia_enter();
    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_spi_acquire(cc_spi);
    const bool alive = cc_wait(CC_STATE_IDLE, 5000);
    furi_hal_spi_release(cc_spi);
    if(!alive) {
        furi_hal_power_insomnia_exit();
        snprintf(err, err_len, "CC1101 antwortet nicht");
        return NULL;
    }
    FrnPmr* p = calloc(1, sizeof(FrnPmr));
    p->cfg = *cfg;
    p->afc_hz = cfg->afc_hz;
    p->cb = cb;
    p->ctx = ctx;
    p->rssi = -130.f;
    p->level_db = -90.f;
    p->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    p->ring = malloc(TX_RING * sizeof(int16_t));
    p->dem = malloc(sizeof(FrnFmDemod));
    p->mod = malloc(sizeof(FrnFmMod));
    p->words = malloc(BLOCK_WORDS * sizeof(uint32_t));
    p->pcm = malloc(BLOCK_SAMPLES * sizeof(int16_t));
    p->run = true;
    p->thread = furi_thread_alloc_ex("FrnPmr", 8 * 1024, pmr_thread, p);
    furi_thread_set_priority(p->thread, FuriThreadPriorityHigh);
    furi_thread_start(p->thread);
    return p;
}

void frn_pmr_free(FrnPmr* p) {
    if(!p) return;
    p->run = false;
    furi_thread_join(p->thread);
    furi_thread_free(p->thread);
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    furi_hal_power_insomnia_exit();
    furi_mutex_free(p->lock);
    free(p->ring);
    free(p->dem);
    free(p->mod);
    free(p->words);
    free(p->pcm);
    free(p);
}

void frn_pmr_set_config(FrnPmr* p, const FrnPmrConfig* cfg) {
    const bool retune = cfg->freq_hz != p->cfg.freq_hz || cfg->tone_hz != p->cfg.tone_hz ||
                        cfg->power != p->cfg.power; /* afc_hz only counts at start, then it is learned */
    p->cfg = *cfg;
    if(retune) p->cfg_dirty = true;
}

bool frn_pmr_raw_cos(FrnPmr* p) {
    return p->cos && !p->tx;
}

void frn_pmr_key(FrnPmr* p, bool on) {
    if(on && !frn_pmr_tx_allowed(p->cfg.freq_hz)) on = false;
    if(on && !p->want_tx) {
        furi_mutex_acquire(p->lock, FuriWaitForever);
        p->r_count = 0;
        furi_mutex_release(p->lock);
    }
    p->want_tx = on;
}

void frn_pmr_tx_push(FrnPmr* p, const int16_t* pcm, size_t n) {
    furi_mutex_acquire(p->lock, FuriWaitForever);
    for(size_t i = 0; i < n; i++) {
        if(p->r_count == TX_RING) { /* drop the oldest */
            p->r_head = (p->r_head + 1) % TX_RING;
            p->r_count--;
        }
        p->ring[(p->r_head + p->r_count) % TX_RING] = pcm[i];
        p->r_count++;
    }
    furi_mutex_release(p->lock);
}

bool frn_pmr_transmitting(FrnPmr* p) {
    return p->tx;
}

float frn_pmr_rssi(FrnPmr* p) {
    return p->rssi;
}

float frn_pmr_level_db(FrnPmr* p) {
    return p->level_db;
}

bool frn_pmr_tone_ok(FrnPmr* p) {
    return p->tone_ok;
}

int32_t frn_pmr_afc_hz(FrnPmr* p) {
    return p->afc_hz;
}
