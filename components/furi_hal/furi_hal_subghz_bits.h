/**
 * @file furi_hal_subghz_bits.h
 * Raw bit stream on the CC1101 GDO0 pin through I2S1 (DMA, no CPU per bit).
 *
 * Used for analog FM through the CC1101 in asynchronous serial mode:
 *  - RX: GDO0 carries the 2-FSK slicer output. Sampling it at ~1 MHz and
 *    counting ones per word gives the demodulated audio (bit density).
 *  - TX: a sigma-delta bit stream on GDO0 keys the modulator between
 *    +dev and -dev so fast that the receiver sees the average: true analog FM.
 *
 * The bit rate is 64 * frame_rate (32-bit stereo frames), e.g. 16000 frames/s
 * = 1.024 MHz. Words are 32 bits, MSB first in time.
 * Only one direction at a time. GDO0 goes back to a plain input on stop().
 * Stubs return false on boards without a CC1101.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Start the stream. tx=false: sample GDO0, tx=true: drive GDO0. */
bool furi_hal_subghz_bits_start(bool tx, uint32_t frame_rate);

/** RX: read up to count 32-bit words, returns words read. */
size_t furi_hal_subghz_bits_read(uint32_t* words, size_t count, uint32_t timeout_ms);

/** TX: write count 32-bit words (blocks on the DMA), returns words written. */
size_t furi_hal_subghz_bits_write(const uint32_t* words, size_t count, uint32_t timeout_ms);

/** True while a stream runs. */
bool furi_hal_subghz_bits_is_running(void);

/** Stop the stream and release GDO0. */
void furi_hal_subghz_bits_stop(void);

#ifdef __cplusplus
}
#endif
