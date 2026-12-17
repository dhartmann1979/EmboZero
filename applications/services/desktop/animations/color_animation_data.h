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
} ColorAnimation;
