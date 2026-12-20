/**
 * @file furi_hal_mic.h
 * Microphone HAL — PDM microphone on the T-Embed CC1101 (I2S0 RX in PDM mode,
 * CLK IO39 / DATA IO42), no-op stubs on boards without a microphone.
 *
 * The ESP32-S3 converts PDM to PCM in hardware. The speaker keeps I2S0 TX in
 * standard mode; TX and RX of one controller run on independent clocks, so
 * both can be active at the same time.
 *
 * Exclusive like the speaker: acquire() before start(), release() when done.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Called once by furi_hal_init. */
void furi_hal_mic_init(void);

/** True when the board has a microphone. */
bool furi_hal_mic_is_available(void);

/** Take the microphone for the calling thread. */
bool furi_hal_mic_acquire(uint32_t timeout_ms);

/** Give the microphone back (stops it if still running). */
void furi_hal_mic_release(void);

/** Start recording 16-bit mono PCM at sample_rate (8000..48000, 16000 recommended). */
bool furi_hal_mic_start(uint32_t sample_rate);

/** Read up to count samples, waiting at most timeout_ms. Returns samples read. */
size_t furi_hal_mic_read(int16_t* samples, size_t count, uint32_t timeout_ms);

/** Stop recording (the RX channel is freed, the pins go back to idle). */
void furi_hal_mic_stop(void);

#ifdef __cplusplus
}
#endif
