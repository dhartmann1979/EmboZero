/* 2.4 GHz device sniffer with the nRF24L01+ (receive only): finds Enhanced ShockBurst devices such as wireless
 * keyboards, mice and presenters (Logitech Unifying, Microsoft, generic nRF24 links).
 *
 * Promiscuous trick (Travis Goodspeed): 2-byte address (SETUP_AW = 0) equal to the preamble 0x00AA / 0x0055,
 * CRC off, 32-byte payloads at 2 Mbps. Every capture is searched for a CRC-valid ESB packet (esb.c). The receiver
 * hops channels 2..84; on a hit it stays on the channel for a while. One line per device address. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "esb.h"

#include <furi_hal_gpio.h>
#include <furi_hal_spi.h>
#include <string.h>

#define NRF_W_REGISTER 0x20
#define NRF_R_RX_PAYLOAD 0x61
#define NRF_FLUSH_RX   0xE2
#define NRF_CONFIG     0x00
#define NRF_EN_AA      0x01
#define NRF_EN_RXADDR  0x02
#define NRF_SETUP_AW   0x03
#define NRF_RF_CH      0x05
#define NRF_RF_SETUP   0x06
#define NRF_STATUS     0x07
#define NRF_RX_ADDR_P0 0x0A
#define NRF_RX_PW_P0   0x11
#define NRF_FIFO_STATUS 0x17
#define NRF_DYNPD      0x1C
#define NRF_FEATURE    0x1D

#define CH_FIRST 2
#define CH_LAST  84
#define DWELL_MS 40 /* per channel while hopping */
#define STAY_MS  1500 /* after a hit */
#define MAX_DEVICES 24

static const GpioPin nrf_ce = {.port = NULL, .pin = 43};
static FuriHalSpiBusHandle* const nrf_spi = &furi_hal_spi_bus_handle_nrf24;

typedef struct {
    uint8_t addr[ESB_ADDR_LEN];
    uint32_t serial;
    uint32_t count;
    uint8_t channel;
} Dev;

typedef struct {
    Dev dev[MAX_DEVICES];
    uint8_t n;
    uint32_t packets;
} SniffCtx;

bool rf_nrf24_begin(char* err, size_t err_len);
void rf_nrf24_end(void);

static void nrf_write(uint8_t reg, uint8_t value) {
    uint8_t tx[2] = {NRF_W_REGISTER | (reg & 0x1F), value}, rx[2];
    furi_hal_spi_bus_trx(nrf_spi, tx, rx, 2, 50);
}

static void nrf_write_buf(uint8_t reg, const uint8_t* data, size_t n) {
    uint8_t tx[6], rx[6];
    tx[0] = NRF_W_REGISTER | (reg & 0x1F);
    memcpy(&tx[1], data, n);
    furi_hal_spi_bus_trx(nrf_spi, tx, rx, n + 1, 50);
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

static void promiscuous(uint8_t pattern) {
    furi_hal_gpio_write(&nrf_ce, false);
    furi_hal_spi_acquire(nrf_spi);
    nrf_write(NRF_CONFIG, 0x00); /* power down to reconfigure */
    nrf_write(NRF_EN_AA, 0x00);
    nrf_write(NRF_EN_RXADDR, 0x01);
    nrf_write(NRF_SETUP_AW, 0x00); /* "illegal" 2-byte address */
    const uint8_t addr[2] = {pattern, 0x00}; /* LSB first: 0x00AA or 0x0055 after the preamble */
    nrf_write_buf(NRF_RX_ADDR_P0, addr, 2);
    nrf_write(NRF_RX_PW_P0, 32);
    nrf_write(NRF_DYNPD, 0x00);
    nrf_write(NRF_FEATURE, 0x00);
    nrf_write(NRF_RF_SETUP, 0x0F); /* 2 Mbps, max LNA gain */
    nrf_write(NRF_STATUS, 0x70);
    nrf_cmd(NRF_FLUSH_RX);
    nrf_write(NRF_CONFIG, 0x03); /* power up, PRIM_RX, CRC off */
    furi_hal_spi_release(nrf_spi);
    furi_delay_ms(2);
}

static void set_channel(uint8_t ch) {
    furi_hal_gpio_write(&nrf_ce, false);
    furi_hal_spi_acquire(nrf_spi);
    nrf_write(NRF_RF_CH, ch);
    nrf_write(NRF_STATUS, 0x70);
    nrf_cmd(NRF_FLUSH_RX);
    furi_hal_spi_release(nrf_spi);
    furi_hal_gpio_write(&nrf_ce, true);
}

/* One capture if the RX FIFO holds one. */
static bool read_capture(uint8_t* out) {
    furi_hal_spi_acquire(nrf_spi);
    const bool empty = (nrf_read(NRF_FIFO_STATUS) & 0x01) != 0;
    if(!empty) {
        uint8_t tx[33], rx[33];
        memset(tx, 0xFF, sizeof(tx));
        tx[0] = NRF_R_RX_PAYLOAD;
        furi_hal_spi_bus_trx(nrf_spi, tx, rx, sizeof(tx), 50);
        memcpy(out, &rx[1], 32);
        nrf_write(NRF_STATUS, 0x40);
    }
    furi_hal_spi_release(nrf_spi);
    return !empty;
}

static void on_packet(RfSpectrumApp* app, SniffCtx* c, const EsbPacket* p, uint8_t ch) {
    c->packets++;
    Dev* d = NULL;
    for(uint8_t i = 0; i < c->n; i++)
        if(!memcmp(c->dev[i].addr, p->addr, ESB_ADDR_LEN)) d = &c->dev[i];
    const bool fresh = d == NULL;
    if(fresh) {
        if(c->n < MAX_DEVICES) {
            d = &c->dev[c->n++];
        } else {
            d = &c->dev[0]; /* oldest */
        }
        memset(d, 0, sizeof(*d));
        memcpy(d->addr, p->addr, ESB_ADDR_LEN);
    }
    d->count++;
    d->channel = ch;
    char detail[48], meta[DEC_META_LEN], text[DEC_TEXT_LEN], clock[8];
    const char* kind = esb_classify(p, detail, sizeof(detail));
    sdr_clock(clock, sizeof(clock));
    snprintf(
        meta,
        sizeof(meta),
        "%s %02X:%02X:%02X:%02X:%02X",
        clock,
        p->addr[0],
        p->addr[1],
        p->addr[2],
        p->addr[3],
        p->addr[4]);
    snprintf(
        text,
        sizeof(text),
        "%s: %s, Kanal %u (%u MHz), %lu Pakete",
        kind,
        detail,
        ch,
        2400u + ch,
        (unsigned long)d->count);
    if(fresh) {
        d->serial = decoder_view_add(app->decoder_view, meta, text);
        if(app->settings.beep) sdr_audio_beep(1900, 60);
        if(app->settings.log_to_sd) {
            char line[DEC_META_LEN + DEC_TEXT_LEN + 8];
            snprintf(line, sizeof(line), "%s;%s", meta, text);
            sdr_log(app, "nrf24.csv", line);
        }
    } else {
        decoder_view_update(app->decoder_view, d->serial, meta, text);
    }
}

int32_t nrf24_sniff_worker(void* context) {
    RfSpectrumApp* app = context;
    char err[32];
    if(!rf_nrf24_begin(err, sizeof(err))) {
        decoder_view_set_status(app->decoder_view, err);
        return 0;
    }
    SniffCtx* c = calloc(1, sizeof(SniffCtx));
    if(!c) {
        rf_nrf24_end();
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        return 0;
    }
    uint8_t ch = CH_FIRST;
    uint8_t pattern = 0xAA;
    promiscuous(pattern);
    set_channel(ch);
    uint32_t hop_at = furi_get_tick() + DWELL_MS;
    uint32_t last_info = 0;
    uint32_t sweeps = 0;
    uint8_t buf[32];

    while(app->dec_run) {
        bool any = false;
        for(int k = 0; k < 8 && read_capture(buf); k++) {
            any = true;
            EsbPacket p;
            if(esb_find(buf, sizeof(buf), &p)) {
                on_packet(app, c, &p, ch);
                hop_at = furi_get_tick() + STAY_MS;
            }
        }
        const uint32_t now = furi_get_tick();
        if((int32_t)(now - hop_at) >= 0) {
            ch++;
            if(ch > CH_LAST) {
                ch = CH_FIRST;
                sweeps++;
                /* alternate the preamble polarity every sweep (0xAA / 0x55 start bits) */
                pattern = pattern == 0xAA ? 0x55 : 0xAA;
                promiscuous(pattern);
            }
            set_channel(ch);
            hop_at = now + DWELL_MS;
        }
        if(now - last_info >= 300) {
            last_info = now;
            char info[24];
            snprintf(info, sizeof(info), "K%u %u Ger.", ch, c->n);
            decoder_view_set_info(app->decoder_view, info);
            decoder_view_push_level(app->decoder_view, (uint8_t)((ch - CH_FIRST) * 100 / (CH_LAST - CH_FIRST)));
        }
        if(!any) furi_delay_ms(2);
    }
    UNUSED(sweeps);
    rf_nrf24_end();
    free(c);
    return 0;
}
