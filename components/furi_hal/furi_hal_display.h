/**
 * @file furi_hal_display.h
 * Display HAL API (ESP32-C6, ST7789V2 via esp_lcd)
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <esp_lcd_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize display hardware (ST7789V2 via SPI + esp_lcd)
 */
void furi_hal_display_init(void);

/** Commit display buffer to screen
 *
 * Converts u8g2 mono framebuffer (128x64, 1bpp tile format) to
 * RGB565 with aspect-fit scaling and sends it to ST7789V2 via DMA.
 *
 * @param      data  pointer to u8g2 framebuffer data
 * @param      size  size of framebuffer data in bytes
 */
void furi_hal_display_commit(const uint8_t* data, uint32_t size);

/** Set display backlight brightness
 *
 * @param      brightness  brightness level [0-255]
 */
void furi_hal_display_set_backlight(uint8_t brightness);

/** Put the display panel into sleep mode (ST7789 SLPIN + display off).
 *
 * Intended for the power-off / deep-sleep path: the panel keeps drawing
 * ~10-15 mA while idle otherwise. Safe to call without holding the SPI bus
 * lock — it grabs the lock internally.
 */
void furi_hal_display_sleep(void);

/** Wake the display panel from sleep (ST7789 display on).
 *
 * Reverses furi_hal_display_sleep(). The frame buffer is retained in panel
 * RAM across sleep, so the last frame reappears with no re-init. Safe to call
 * when already awake (no-op) and without holding the SPI bus lock.
 */
void furi_hal_display_wakeup(void);

/** True if the panel is currently in display-off/sleep (i.e. the screen has
 * timed out). Used to gate idle light sleep on "screen is off". */
bool furi_hal_display_is_asleep(void);

/** Set the UI foreground color (the tint that fills the "ink" of every
 * monochrome u8g2 frame on this color port). Stored as RGB565, byte-swapped
 * for the ST7789 SPI byte order.
 *
 * Takes effect on the next frame commit (no full redraw needed).
 *
 * @param      color  RGB565 (byte-swapped) color value
 */
void furi_hal_display_set_fg_color(uint16_t color);

/** Get the current UI foreground color (RGB565 byte-swapped). Useful for
 * spectrum/animation drivers that need to derive the next frame's color.
 */
uint16_t furi_hal_display_get_fg_color(void);

/** Set/get the UI background color — fills the "set" mono pixels (the drawn
 * UI elements). Default is BOARD_LCD_BG_COLOR (typically black). Pairs with
 * fg_color to give the user full control of the bichromatic UI palette. */
void furi_hal_display_set_bg_color(uint16_t color);
uint16_t furi_hal_display_get_bg_color(void);

/** How the 128x64 framebuffer is upscaled onto a larger colour panel. */
typedef enum {
    FuriHalDisplayScaleSmooth = 0, /**< fill the panel, area-weighted (anti-aliased) */
    FuriHalDisplayScaleSharp = 1, /**< largest integer factor, crisp square pixels */
    FuriHalDisplayScaleClassic = 2, /**< fill the panel, nearest neighbour (old look) */
    FuriHalDisplayScaleHd = 3, /**< redrawn in panel resolution (HD canvas), smooth fallback */
    FuriHalDisplayScaleCount,
} FuriHalDisplayScaleMode;

/** Select the upscale mode; applied on the next frame commit. No-op on
 * displays that show the framebuffer 1:1. */
void furi_hal_display_set_scale_mode(FuriHalDisplayScaleMode mode);
FuriHalDisplayScaleMode furi_hal_display_get_scale_mode(void);

/** True when the panel can show an HD canvas frame (scale mode HD on a colour
 * panel of 320x170). */
bool furi_hal_display_hd_available(void);

/** Commit an HD canvas frame: `coverage` is a panel-sized 8-bit ink mask
 * (0 = background, 255 = ink). The background is the colour backdrop when a
 * view requested it this frame, otherwise the UI background colour. `mono` is
 * the 128x64 frame the mask was drawn from (kept for the classic fallback). */
void furi_hal_display_commit_hd(const uint8_t* coverage, const uint8_t* mono);

/** A colour picture laid over the next HD frame (panel pixels). `rgb` holds
 * byte-swapped RGB565 (panel order), `alpha` 8-bit opacity, both w*h. */
typedef struct {
    const uint16_t* rgb;
    const uint8_t* alpha;
    int16_t x, y;
    uint16_t w, h;
} FuriHalDisplayHdSprite;

#define FURI_HAL_DISPLAY_HD_SPRITES_MAX 8

/** Set the colour pictures of the next commit_hd (copied; n may be 0). */
void furi_hal_display_hd_set_sprites(const FuriHalDisplayHdSprite* sprites, size_t n);

/** App look for the next commit_hd (consumed by it): with `on`, text and
 *  lines use `ink`, pixels whose accent mask byte is set use `accent`, and a
 *  thin accent bar fills the left margin. Colours are byte-swapped RGB565.
 *  `mask` is HD-sized (hdc_accent_mask) and may be NULL. */
/** Opaque mask of the next HD frame (byte per pixel, bit 1 = opaque): on a
 *  colour backdrop those pixels show the field colour (popups, dialogs). */
void furi_hal_display_hd_set_opaque(const uint8_t* mask);
void furi_hal_display_hd_set_theme(const uint8_t* mask, bool on, uint16_t ink, uint16_t accent);

/** Remote view: keep a full copy of what the panel shows (RGB565, 320x170)
 * so it can be streamed. false if the panel or memory does not allow it. */
bool furi_hal_display_mirror_enable(bool enable);

/** Copy (a band of rows of) the area changed since the last call into `out`:
 * "EHD1", u16 x, y, w, h (little endian), then w*h RGB565 pixels big endian.
 * At most `cap` bytes: what does not fit stays pending for the next call.
 * Returns the length, 0 if nothing changed or `cap` is too small. */
size_t furi_hal_display_mirror_take(uint8_t* out, size_t cap);

/** true while changed pixels wait for furi_hal_display_mirror_take(). */
bool furi_hal_display_mirror_pending(void);

/** Get native panel dimensions (post swap_xy). Intended for full-screen
 * takeover apps (e.g. game emulators) that bypass the 128x64 framebuffer.
 */
uint16_t furi_hal_display_get_h_res(void);
uint16_t furi_hal_display_get_v_res(void);

/** Get the underlying esp_lcd panel handle for direct full-screen drawing.
 *
 * The returned handle must only be used while the caller holds the SPI bus
 * lock (furi_hal_spi_bus_lock) and has acquired fullscreen access via the
 * GUI service (gui_direct_draw_acquire). The Furi GUI HAL keeps rendering
 * its 128x64 framebuffer, so callers that do not pause the GUI will flicker.
 */
esp_lcd_panel_handle_t furi_hal_display_get_panel_handle(void);

/** Synchronous native RGB565 stripe. Caller owns GUI direct draw. Takes the
 * shared SPI lock and drains DMA before returning, so the buffer can be reused.
 * Pixels use the same byte-swapped RGB565 order as existing native renderers. */
bool furi_hal_display_draw_rgb565(
    uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint16_t* pixels);

/** Drain the panel's queued DMA transfers.
 *
 * Must be called while holding the shared SPI bus lock (furi_hal_spi_bus_lock)
 * and before releasing it, whenever the caller queued a bitmap directly through
 * esp_lcd_panel_draw_bitmap() or furi_hal_display_get_panel_handle(). esp_lcd
 * returns from draw_bitmap() as soon as the transfer is queued, so without this
 * the next device on the bus can start a command while the LCD command is
 * still running and trip spi_hal_setup_trans() (espressif/esp-idf#17860).
 *
 * Returns false if the drain command could not be issued.
 */
bool furi_hal_display_sync(void);


/** Colour backdrop: a full-panel (h_res x v_res) RGB565 image, byte-swapped
 * like the other native renderers, that shows through every unset pixel of
 * the 128x64 UI. Allocated in PSRAM on first call; NULL if that fails. */
uint16_t* furi_hal_display_backdrop_get(void);

/** Tell the next commit which part of the backdrop changed (end-exclusive). */
void furi_hal_display_backdrop_mark_dirty(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/** Show the backdrop under the UI for the next commit only. Call it from a view
 * draw callback on every frame that wants the backdrop (GUI thread). */
void furi_hal_display_backdrop_request(void);

/** Backdrop writers (Embo animations, native lists) share one buffer. Each
 * writer claims it with its own id before painting; returns true if someone
 * else painted since this writer's last claim, so it must redraw everything. */
bool furi_hal_display_backdrop_claim(uint32_t owner);

/** True if a view already requested the backdrop for the coming commit. */
bool furi_hal_display_backdrop_is_requested(void);

/** Native top bar (HD status bar): a strip of `h` rows x h_res pixels,
 * byte-swapped RGB565, owned by the caller and kept valid while shown. The
 * 128x64 UI then sits below it (all scale modes). h = 0 removes the bar.
 * Takes effect at the next commit (GUI thread). */
void furi_hal_display_topbar_set(const uint16_t* px, uint16_t h);
/** The strip changed: send it again with the next commit. */
void furi_hal_display_topbar_invalidate(void);
/** Rows the top bar takes (the requested value, for drawing the coming frame). */
uint16_t furi_hal_display_topbar_height(void);

#ifdef __cplusplus
}
#endif
