#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef enum { FuriHalDisplayScaleSmooth, FuriHalDisplayScaleSharp, FuriHalDisplayScaleClassic, FuriHalDisplayScaleHd, FuriHalDisplayScaleCount } FuriHalDisplayScaleMode;
bool furi_hal_display_backdrop_is_requested(void);
void furi_hal_display_commit(const uint8_t* data, uint32_t size);
bool furi_hal_display_hd_available(void);
void furi_hal_display_commit_hd(const uint8_t* cov, const uint8_t* mono);
