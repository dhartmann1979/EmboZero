/* 2.4 GHz activity with the built-in nRF24L01+.
 *
 * The nRF24 has no RSSI; its RPD bit says "more than about -64 dBm on this
 * 1 MHz channel" after a short RX dwell. Several passes per sweep give an
 * occupancy in percent per channel (2400..2525 MHz), smoothed over sweeps.
 *
 * T-Embed wiring (as in the firmware's nRF24 app): shared SPI2 bus,
 * CSN = GPIO44 (handled by the SPI driver), CE = GPIO43. */
#include "rf_spectrum.h"

#include <furi_hal_gpio.h>
#include <furi_hal_spi.h>
#include <furi_hal_resources.h>
#include <furi_hal_spi_bus.h>
#include <furi_hal_board_info.h>
#include <string.h>

#define NRF_W_REGISTER 0x20
#define NRF_CONFIG     0x00
#define NRF_EN_AA      0x01
#define NRF_EN_RXADDR  0x02
#define NRF_SETUP_AW   0x03
#define NRF_RF_CH      0x05
#define NRF_RF_SETUP   0x06
#define NRF_STATUS     0x07
#define NRF_RPD        0x09
#define NRF_FLUSH_RX   0xE2

#define NRF_CHANNELS 126
#define NRF_PASSES   4
#define NRF_DWELL_US 170

static const GpioPin nrf_ce = {.port = NULL, .pin = 43};
static FuriHalSpiBusHandle* const nrf_spi = &furi_hal_spi_bus_handle_nrf24;

typedef struct {
    float avg[NRF_CHANNELS];
} NrfCtx;

static void nrf_write(uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {NRF_W_REGISTER | (reg & 0x1F), value}, rx[2];
    furi_hal_spi_bus_trx(nrf_spi, tx, rx, 2, 50);
}

static uint8_t nrf_read(uint8_t reg) {
    uint8_t tx[2] = {reg & 0x1F, 0xFF}, rx[2] = {0};
    furi_hal_spi_bus_trx(nrf_spi, tx, rx, 2, 50);
    return rx[1];
}

static void nrf_cmd(uint8_t cmd) {
    uint8_t rx;
    furi_hal_spi_bus_trx(nrf_spi, &cmd, &rx, 1, 50);
}

void rf_nrf24_end(void);

bool rf_nrf24_begin(char* err, size_t err_len) {
    /* CE/CSN below are the T-Embed's on-board nRF24 (GPIO43/44). Other boards
     * route these pins elsewhere: do not drive them there. */
    if(strcmp(furi_hal_board_get_name(), "LilyGo T-Embed CC1101") != 0) {
        snprintf(err, err_len, "nRF24 nur auf T-Embed");
        return false;
    }
    furi_hal_gpio_init(&nrf_ce, GpioModeOutputPushPull, GpioPullUp, GpioSpeedVeryHigh);
    furi_hal_gpio_write(&nrf_ce, false);

    furi_hal_spi_acquire(nrf_spi);
    nrf_write(NRF_CONFIG, 0x02); /* power up */
    furi_delay_ms(5);
    nrf_write(NRF_RF_CH, 0x55);
    bool ok = nrf_read(NRF_RF_CH) == 0x55;
    nrf_write(NRF_RF_CH, 0x2A);
    ok = ok && nrf_read(NRF_RF_CH) == 0x2A;
    if(ok) {
        nrf_write(NRF_EN_AA, 0x00);
        nrf_write(NRF_EN_RXADDR, 0x01);
        nrf_write(NRF_SETUP_AW, 0x03);
        nrf_write(NRF_RF_SETUP, 0x0E); /* 2 Mbps */
        nrf_write(NRF_STATUS, 0x70);
        nrf_cmd(NRF_FLUSH_RX);
        nrf_write(NRF_CONFIG, 0x03); /* power up, PRIM_RX */
    }
    furi_hal_spi_release(nrf_spi);
    if(!ok) {
        snprintf(err, err_len, "nRF24 nicht gefunden");
        rf_nrf24_end();
    }
    return ok;
}

void rf_nrf24_end(void) {
    furi_hal_gpio_write(&nrf_ce, false);
    furi_hal_spi_acquire(nrf_spi);
    nrf_write(NRF_CONFIG, 0x00);
    furi_hal_spi_release(nrf_spi);
    /* T-Embed: CSN/CE double as UART1 pins. Free CSN from the SPI CS signal
     * and leave it pulled up (deselected), CE back to high impedance - the
     * same teardown as the firmware's nRF24 app. */
    furi_hal_spi_bus_lock();
    furi_hal_spi_bus_handle_deinit(nrf_spi);
    furi_hal_spi_bus_unlock();
    furi_hal_gpio_init(&gpio_nrf24_cs, GpioModeInput, GpioPullUp, GpioSpeedLow);
    furi_hal_gpio_init(&nrf_ce, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}

/* One pass over all channels; hits[ch] += RPD. Holds the bus ~25 ms. */
static void nrf_pass(uint8_t* hits) {
    furi_hal_spi_acquire(nrf_spi);
    for(uint8_t ch = 0; ch < NRF_CHANNELS; ch++) {
        nrf_write(NRF_RF_CH, ch);
        furi_hal_gpio_write(&nrf_ce, true);
        furi_delay_us(NRF_DWELL_US);
        furi_hal_gpio_write(&nrf_ce, false);
        hits[ch] += nrf_read(NRF_RPD) & 0x01;
    }
    furi_hal_spi_release(nrf_spi);
}

/* Occupancy sweep shared with the combined view: out[x] for x = MHz - 2400. */
void rf_nrf24_measure(float* avg, uint8_t* out, volatile bool* run) {
    uint8_t hits[NRF_CHANNELS];
    memset(hits, 0, sizeof(hits));
    for(int p = 0; p < NRF_PASSES && *run; p++) {
        nrf_pass(hits);
        furi_thread_yield();
    }
    for(int ch = 0; ch < NRF_CHANNELS; ch++) {
        const float now = (float)hits[ch] * 100.0f / NRF_PASSES;
        /* rise fast, decay slowly, so short bursts stay visible */
        avg[ch] = now > avg[ch] ? now : avg[ch] * 0.7f + now * 0.3f;
        out[ch] = (uint8_t)(avg[ch] + 0.5f);
    }
    for(int x = NRF_CHANNELS; x < SPEC_SRC_W; x++) out[x] = 0;
}

static bool nrf24_start(RfSpectrumApp* app, char* err, size_t err_len) {
    NrfCtx* ctx = calloc(1, sizeof(NrfCtx));
    if(!ctx) {
        snprintf(err, err_len, "Kein Speicher");
        return false;
    }
    if(!rf_nrf24_begin(err, err_len)) {
        free(ctx);
        return false;
    }
    app->source_ctx = ctx;
    return true;
}

static bool nrf24_sweep(
    RfSpectrumApp* app,
    float* level,
    uint8_t* overlay,
    SpecWindow* win,
    char* info) {
    UNUSED(overlay);
    NrfCtx* ctx = app->source_ctx;
    uint8_t occ[SPEC_SRC_W];
    rf_nrf24_measure(ctx->avg, occ, &app->worker_run);
    for(int x = 0; x < SPEC_SRC_W; x++) level[x] = x < NRF_CHANNELS ? (float)occ[x] : SPEC_NONE;
    win->f_start_khz = 2400000;
    win->f_step_hz = 1000000;
    win->db_min = 0.0f;
    win->db_max = 100.0f;
    win->unit = "%";
    snprintf(win->title, sizeof(win->title), "nRF24 2.4 GHz");
    snprintf(info, 16, "RPD");
    return true;
}

static void nrf24_stop(RfSpectrumApp* app) {
    if(!app->source_ctx) return;
    rf_nrf24_end();
    free(app->source_ctx);
    app->source_ctx = NULL;
}

const SourceDriver source_nrf24 = {
    .name = "2.4 GHz (nRF24)",
    .start = nrf24_start,
    .sweep = nrf24_sweep,
    .stop = nrf24_stop,
};
