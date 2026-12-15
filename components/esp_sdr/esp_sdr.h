/**
 * @file esp_sdr.h
 * Receive-only SDR on the ESP32-S3's own 2.4 GHz Wi-Fi receiver.
 *
 * The capture mechanism (the receiver's undocumented "dump engine" that copies
 * baseband I/Q words into a fixed SRAM bank) comes from ESP-SDR by ESPARGOS
 * (https://github.com/ESPARGOS/esp-sdr, GPL-3.0, Florian Euchner et al.).
 * This port keeps only the S3 burst capture and tunes with the public Wi-Fi
 * channel API, so it covers the Wi-Fi channel centres 2412..2472 MHz with the
 * hardware AGC. Gain is not calibrated in dB.
 *
 * The dump engine writes into SRAM at 0x3fcd0000..0x3fcdffff. That bank is
 * reserved at boot and handed back to the heap straight away unless the
 * previous software reboot was requested with esp_sdr_arm_for_next_boot().
 * Normal boots therefore lose no memory; the SDR works until the next reboot.
 *
 * All functions are safe to call on chips without support: they report
 * EspSdrStateUnsupported and capture nothing.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EspSdrStateUnsupported, /**< chip/firmware without capture support */
    EspSdrStateNeedsReboot, /**< supported, capture memory not reserved this boot */
    EspSdrStateReady, /**< capture memory reserved, esp_sdr_start() may be called */
} EspSdrState;

typedef enum {
    EspSdrRate80M = 0, /**< 80 MS/s */
    EspSdrRate40M = 1, /**< 40 MS/s */
    EspSdrRate16M = 2, /**< 16 MS/s */
} EspSdrRate;

/** Largest burst in I/Q pairs (one 64 KiB bank minus guard words). */
#define ESP_SDR_MAX_SAMPLES 16380u

EspSdrState esp_sdr_get_state(void);

/** Remember (in RTC memory) that the next software reboot keeps the capture
 *  bank reserved. The caller then reboots, e.g. with power_reboot(). */
void esp_sdr_arm_for_next_boot(void);

/** Claim the radio exclusively (Wi-Fi survey: normal Wi-Fi and Bluetooth are
 *  suspended), switch to station mode and keep the receiver on. */
bool esp_sdr_start(void);

/** Tune to a Wi-Fi channel centre frequency in MHz (2412, 2417, ... 2472).
 *  Other values are rounded to the nearest channel. Returns the tuned MHz,
 *  or 0 on error. */
uint16_t esp_sdr_tune(uint16_t mhz);

/** Nominal sample rate in Hz. */
uint32_t esp_sdr_rate_hz(EspSdrRate rate);

/** Record one burst of `count` I/Q pairs (<= ESP_SDR_MAX_SAMPLES) into `iq`
 *  as interleaved signed 8-bit I,Q (2*count bytes, upper 8 of the 10 ADC bits).
 *  `gain` (optional) receives the AGC gain index of the first sample.
 *  Returns false on timeout or when not started. */
bool esp_sdr_capture(EspSdrRate rate, int8_t* iq, size_t count, uint8_t* gain);

/** Release the radio and resume normal Wi-Fi / Bluetooth. */
void esp_sdr_stop(void);

#ifdef __cplusplus
}
#endif
