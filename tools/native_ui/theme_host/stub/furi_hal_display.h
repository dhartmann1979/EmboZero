#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef enum { FuriHalDisplayScaleSmooth, FuriHalDisplayScaleSharp, FuriHalDisplayScaleClassic, FuriHalDisplayScaleHd, FuriHalDisplayScaleCount } FuriHalDisplayScaleMode;
bool furi_hal_display_backdrop_is_requested(void);
void furi_hal_display_commit(const uint8_t* data, uint32_t size);
bool furi_hal_display_hd_available(void);
void furi_hal_display_commit_hd(const uint8_t* cov, const uint8_t* mono);
#include <stddef.h>
typedef struct { const uint16_t* rgb; const uint8_t* alpha; int16_t x, y; uint16_t w, h; } FuriHalDisplayHdSprite;
#define FURI_HAL_DISPLAY_HD_SPRITES_MAX 8
void furi_hal_display_hd_set_sprites(const FuriHalDisplayHdSprite* sprites, size_t n);
void furi_hal_display_hd_set_theme(const uint8_t* mask, bool on, uint16_t ink, uint16_t accent);
uint16_t furi_hal_display_get_fg_color(void);
uint16_t furi_hal_display_get_bg_color(void);
