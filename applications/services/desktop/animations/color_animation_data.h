/** Embo colour animation data (see color_animation.h). Kept free of other
 * includes so the built-in asset tables can use it. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct ColorAnimation {
    const uint8_t* data;
    size_t size;
    uint32_t id; /* assigned on first use, identifies what the backdrop shows */
    bool owned; /* data was loaded from SD and is freed with the animation */
    /* Streamed from SD (owned only): data holds just header + frame index,
     * frame blocks are read into buf on demand. Keeps multi-MB animations
     * out of PSRAM, which is shared with code/rodata on the T-Embed. */
    void* file; /* File* */
    uint8_t* buf;
    size_t buf_cap;
} ColorAnimation;
