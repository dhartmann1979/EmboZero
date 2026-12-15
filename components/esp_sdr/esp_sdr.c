/*
 * ESP-SDR burst capture for the ESP32-S3 (receive only).
 *
 * Adapted from ESP-SDR by ESPARGOS (https://github.com/ESPARGOS/esp-sdr),
 * main/targets/esp32s3/receiver.c and docs/how-it-works.md,
 * Copyright (C) Florian Euchner and the ESP-SDR contributors, GPL-3.0.
 *
 * What is used from ESP-SDR: the dump-engine registers (control 0x60033d5c,
 * lane select 0x60033d90), the SRAM-owner register 0x600c101c and its bank
 * bit for 0x3fcd0000, the 80/40/16 MS/s clock bits, the marker-word check for
 * truncated captures and the 32-bit I/Q word layout.
 * What is different: tuning uses the public esp_wifi_set_channel() on the
 * Wi-Fi channel centres (no PHY wraps or calibration hooks), gain is the
 * hardware AGC, and the capture bank is reserved only for a boot that asked
 * for it (see esp_sdr_arm_for_next_boot()).
 */
#include "esp_sdr.h"

#include <sdkconfig.h>
#include <string.h>

#if CONFIG_IDF_TARGET_ESP32S3

#include <esp_attr.h>
#include <esp_heap_caps_init.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <heap_memory_layout.h>
#include <soc/soc.h>
#include <wlan_hal.h>

#define TAG "EspSdr"

/* One 64 KiB SRAM bank, also listed as its own region in the S3 heap layout. */
#define ESP_SDR_BANK_BASE 0x3fcd0000u
#define ESP_SDR_BANK_END  0x3fce0000u
SOC_RESERVE_MEMORY_REGION(ESP_SDR_BANK_BASE, ESP_SDR_BANK_END, esp_sdr_dump_bank);

#define ESP_SDR_IQ_BUFFER   ((volatile uint32_t*)ESP_SDR_BANK_BASE)
#define ESP_SDR_SRAM_OWNER  0x600c101cu
#define ESP_SDR_DUMP_CTRL   0x60033d5cu
#define ESP_SDR_DUMP_LANES  0x60033d90u
#define ESP_SDR_MARKER      0xa5a0055au
#define ESP_SDR_TIMEOUT_US  20000

#define ESP_SDR_ARM_MAGIC 0x53445231u /* "SDR1" */

/* Survive a software reset (esp_restart), not a power cycle. */
static RTC_NOINIT_ATTR uint32_t s_arm_magic;
static RTC_NOINIT_ATTR uint32_t s_arm_check;

static bool s_reserved;
static volatile bool s_started;
static bool s_rx_forced;

/* ROM PHY helpers (esp32s3.rom.ld), as in ESP-SDR's prepare_rx(). Only used
 * as a fallback when a capture times out with the plain Wi-Fi receive path:
 * they force the receiver and its ADC clock on. esp_wifi_stop() at the end of
 * the survey powers the PHY down, which drops these overrides again. */
extern void rom_pbus_xpd_rx_on(unsigned);
extern void rom_set_rxclk_en(unsigned);

/* End of static DRAM / IRAM (linker script symbols). */
extern int _heap_start;
extern int _iram_end;
#define ESP_SDR_BANK_IRAM_ALIAS 0x403c0000u /* 0x3fcd0000 seen from the instruction bus */

static bool s_unsupported;

/* Runs after the heap is initialised (CORE init stage) and before any task. */
__attribute__((constructor)) static void esp_sdr_boot_init(void) {
    const bool armed = s_arm_magic == ESP_SDR_ARM_MAGIC && s_arm_check == ~ESP_SDR_ARM_MAGIC;
    s_arm_magic = 0;
    s_arm_check = 0;
    /* A build whose static data or code reaches into the bank cannot use it:
     * the dump engine would overwrite them, and the bank must not be handed
     * to the heap either. The heap init already skipped the reserved part. */
    if((uintptr_t)&_heap_start > ESP_SDR_BANK_BASE ||
       (uintptr_t)&_iram_end > ESP_SDR_BANK_IRAM_ALIAS) {
        s_unsupported = true;
        return;
    }
    if(armed) {
        s_reserved = true;
        return;
    }
    /* Normal boot: give the bank back to the heap. If that fails the bank
     * simply stays unused, which is still safe for capturing. */
    s_reserved = heap_caps_add_region(ESP_SDR_BANK_BASE, ESP_SDR_BANK_END) != ESP_OK;
}

EspSdrState esp_sdr_get_state(void) {
    if(s_unsupported) return EspSdrStateUnsupported;
    return s_reserved ? EspSdrStateReady : EspSdrStateNeedsReboot;
}

void esp_sdr_arm_for_next_boot(void) {
    s_arm_magic = ESP_SDR_ARM_MAGIC;
    s_arm_check = ~ESP_SDR_ARM_MAGIC;
}

static void esp_sdr_radio_setup(void* arg) {
    bool* ok = arg;
    /* The survey brings the radio up as APSTA; the SoftAP would beacon into
     * our own captures, so receive as a bare station. */
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if(err == ESP_OK) err = esp_wifi_set_ps(WIFI_PS_NONE);
    if(err == ESP_OK) err = esp_wifi_set_promiscuous(true);
    if(err == ESP_OK) err = esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    if(err != ESP_OK) ESP_LOGE(TAG, "radio setup: %s", esp_err_to_name(err));
    *ok = err == ESP_OK;
}

static void esp_sdr_radio_release(void* arg) {
    (void)arg;
    esp_wifi_set_promiscuous(false);
}

bool esp_sdr_start(void) {
    if(!s_reserved) return false;
    if(s_started) return true;
    if(!wlan_hal_survey_begin(true)) return false;
    bool ok = false;
    if(!wlan_hal_survey_run(esp_sdr_radio_setup, &ok) || !ok) {
        wlan_hal_survey_end();
        return false;
    }
    s_started = true;
    return true;
}

typedef struct {
    uint8_t channel;
    bool ok;
} EspSdrTune;

static void esp_sdr_radio_tune(void* arg) {
    EspSdrTune* tune = arg;
    tune->ok = esp_wifi_set_channel(tune->channel, WIFI_SECOND_CHAN_NONE) == ESP_OK;
}

uint16_t esp_sdr_tune(uint16_t mhz) {
    if(!s_started) return 0;
    int channel = ((int)mhz - 2412 + 2) / 5 + 1;
    if(channel < 1) channel = 1;
    if(channel > 13) channel = 13;
    EspSdrTune tune = {.channel = (uint8_t)channel, .ok = false};
    if(!wlan_hal_survey_run(esp_sdr_radio_tune, &tune) || !tune.ok) return 0;
    return (uint16_t)(2407 + 5 * channel);
}

uint32_t esp_sdr_rate_hz(EspSdrRate rate) {
    switch(rate) {
    case EspSdrRate40M:
        return 40000000u;
    case EspSdrRate16M:
        return 16000000u;
    default:
        return 80000000u;
    }
}

static bool esp_sdr_capture_once(EspSdrRate rate, int8_t* iq, size_t count, uint8_t* gain);

bool esp_sdr_capture(EspSdrRate rate, int8_t* iq, size_t count, uint8_t* gain) {
    if(!s_started || !iq || count == 0 || count > ESP_SDR_MAX_SAMPLES) return false;
    if(esp_sdr_capture_once(rate, iq, count, gain)) return true;
    if(s_rx_forced) return false;
    ESP_LOGW(TAG, "capture timed out, forcing RX path on");
    rom_set_rxclk_en(1);
    rom_pbus_xpd_rx_on(1);
    esp_rom_delay_us(3000);
    s_rx_forced = true;
    return esp_sdr_capture_once(rate, iq, count, gain);
}

static bool esp_sdr_capture_once(EspSdrRate rate, int8_t* iq, size_t count, uint8_t* gain) {
    for(size_t j = 0; j < count; j++) ESP_SDR_IQ_BUFFER[j] = ESP_SDR_MARKER;

    /* Native dump clocks (ESP-SDR, verified with a B210): bit 15 halves
     * 80 to 40 MS/s, bit 16 selects the 16 MS/s path. */
    const uint32_t rate_bits = rate == EspSdrRate40M ? (1u << 15) :
                               rate == EspSdrRate16M ? (1u << 16) :
                                                       0u;
    const uint32_t ctrl = 0x80000000u | rate_bits | (uint32_t)count;

    const uint32_t owner = REG_READ(ESP_SDR_SRAM_OWNER);
    const int64_t start = esp_timer_get_time();
    REG_WRITE(ESP_SDR_DUMP_CTRL, 0);
    /* Lanes 0..3 = receiver I/Q outputs. */
    REG_WRITE(ESP_SDR_DUMP_LANES, (0u << 0) | (1u << 6) | (2u << 12) | (3u << 18));
    /* Bit 2 hands the 0x3fcd0000 bank to the dump engine. */
    REG_WRITE(ESP_SDR_SRAM_OWNER, (owner & ~15u) | 4u);
    REG_WRITE(ESP_SDR_DUMP_CTRL, ctrl);
    REG_WRITE(ESP_SDR_DUMP_CTRL, ctrl | (1u << 19));
    REG_WRITE(ESP_SDR_DUMP_CTRL, ctrl);
    while(!(REG_READ(ESP_SDR_DUMP_CTRL) & (1u << 18)) &&
          esp_timer_get_time() - start < ESP_SDR_TIMEOUT_US) {
    }
    const bool done = (REG_READ(ESP_SDR_DUMP_CTRL) & (1u << 18)) != 0;
    REG_WRITE(ESP_SDR_DUMP_CTRL, 0);
    REG_WRITE(ESP_SDR_SRAM_OWNER, owner);
    if(!done) return false;

    for(size_t j = 0; j < count; j++) {
        const uint32_t word = ESP_SDR_IQ_BUFFER[j];
        if(word == ESP_SDR_MARKER) return false; /* truncated capture */
        /* bits 0-9: I, 10-19: Q (10-bit two's complement), 20-27: gain index */
        int32_t i = (int32_t)(word << 22) >> 22;
        int32_t q = (int32_t)(word << 12) >> 22;
        iq[2 * j] = (int8_t)(i >> 2);
        iq[2 * j + 1] = (int8_t)(q >> 2);
        if(j == 0 && gain) *gain = (uint8_t)(word >> 20);
    }
    return true;
}

void esp_sdr_stop(void) {
    if(!s_started) return;
    wlan_hal_survey_run(esp_sdr_radio_release, NULL);
    wlan_hal_survey_end();
    s_started = false;
    s_rx_forced = false;
}

#else /* other chips: not supported */

EspSdrState esp_sdr_get_state(void) {
    return EspSdrStateUnsupported;
}

void esp_sdr_arm_for_next_boot(void) {
}

bool esp_sdr_start(void) {
    return false;
}

uint16_t esp_sdr_tune(uint16_t mhz) {
    (void)mhz;
    return 0;
}

uint32_t esp_sdr_rate_hz(EspSdrRate rate) {
    (void)rate;
    return 0;
}

bool esp_sdr_capture(EspSdrRate rate, int8_t* iq, size_t count, uint8_t* gain) {
    (void)rate;
    (void)iq;
    (void)count;
    (void)gain;
    return false;
}

void esp_sdr_stop(void) {
}

#endif
