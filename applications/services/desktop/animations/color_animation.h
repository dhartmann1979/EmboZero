/**
 * @file color_animation.h
 * Embo colour animations: full-panel RGB565 frames (T-Embed 320x170).
 *
 * File format "TCA2" (little-endian), stored as frames.tca next to meta.txt:
 *   char     magic[4] = "TCA2"
 *   uint16_t width, height     must match the panel
 *   uint16_t frame_count
 *   uint16_t reserved
 *   uint32_t base_offset, base_size      RLE of the full base image
 *   frame_count x { uint32_t offset, size, reserved[2] }
 * A frame block at offset holds the areas where the frame differs from the
 * base image: uint16_t count, count x { uint16_t x, y, w, h; uint32_t len },
 * then the RLE data of each area in the same order.
 * RLE stream of uint16 pixels (byte-swapped RGB565, i.e. panel byte order):
 *   c < 0x80 : c + 1 literal pixels follow
 *   c >= 0x80: next pixel repeated (c - 0x80) + 3 times
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <storage/storage.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ColorAnimation {
    const uint8_t* data;
    size_t size;
    uint32_t id; /* assigned on first use, identifies what the backdrop shows */
    bool owned; /* data was loaded from SD and is freed with the animation */
} ColorAnimation;

/** Load frames.tca from SD into PSRAM. NULL on any error. */
ColorAnimation* color_animation_load_file(Storage* storage, const char* path);

/** Release an animation returned by color_animation_load_file(). */
void color_animation_free(ColorAnimation* animation);

/** Number of frames, 0 if the data is invalid for this panel. */
uint16_t color_animation_frame_count(ColorAnimation* animation);

/** Decode frame into the display backdrop and request it for the next commit.
 * Must be called from a GUI draw callback. Returns false if colour output is
 * not available (no PSRAM, other panel size). */
bool color_animation_show(ColorAnimation* animation, uint8_t frame);

#ifdef __cplusplus
}
#endif
