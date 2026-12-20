/**
 * @file furi_hal_display.c
 * Display HAL — board-driven configuration via boards/board.h
 *
 * Flipper GUI: 128x64 mono → aspect-fit scaled and centered on display
 */

#include "furi_hal_display.h"
#include "furi_hal_light.h"
#include "furi_hal_power.h"
#include "furi_hal_resources.h"
#include "furi_hal_spi_bus.h"
#include "boards/board.h"

#include <string.h>
#include <esp_log.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_lcd_panel_ops.h>
#include <freertos/semphr.h>

static const char* TAG = "FuriHalDisplay";

/* How long a redraw is willing to wait for the shared SPI bus. If another
 * driver keeps it longer than this (a slow SD read, NFC acquisition) the frame
 * is dropped and retried on the next call: better a skipped frame than a GUI
 * that stops responding to buttons entirely. */
#define DISPLAY_BUS_LOCK_TIMEOUT_MS 30

/* Display dimensions from board config */
#define LCD_H_RES BOARD_LCD_H_RES
#define LCD_V_RES BOARD_LCD_V_RES

/* Flipper framebuffer dimensions */
#define FB_WIDTH  128
#define FB_HEIGHT 64

/* Always-on left/right inset (in physical LCD pixels) kept as plain background
 * color so the UI never sits flush against the screen's left/right edges. A
 * board may override this in its board.h; otherwise this default applies
 * everywhere. Set to 0 to disable. */
#ifndef BOARD_LCD_SIDE_MARGIN
#define BOARD_LCD_SIDE_MARGIN 4
#endif
#define DISPLAY_SIDE_MARGIN BOARD_LCD_SIDE_MARGIN

/* Horizontal resolution actually available to the UI after reserving the
 * left/right margins. The aspect-fit below scales into this, then the result
 * is centered across the full LCD resolution — so the leftover on each side
 * is always >= the margin and is painted with the background color. */
#define USABLE_H_RES (LCD_H_RES - 2 * DISPLAY_SIDE_MARGIN)

/* Scale the 128x64 framebuffer to the largest centered size that keeps aspect ratio. */
#if (USABLE_H_RES * FB_HEIGHT) <= (LCD_V_RES * FB_WIDTH)
#define SCALED_WIDTH  USABLE_H_RES
#define SCALED_HEIGHT ((USABLE_H_RES * FB_HEIGHT) / FB_WIDTH)
#else
#define SCALED_HEIGHT LCD_V_RES
#define SCALED_WIDTH  ((LCD_V_RES * FB_WIDTH) / FB_HEIGHT)
#endif

/* SCALED_WIDTH/HEIGHT are the largest (fill) geometry and size the LUTs. The
 * geometry actually in use depends on the scale mode and lives in scaled_w/h
 * and margin_x/y below. */

/* Integer upscale factor for the "sharp" mode (every mono pixel becomes an
 * exact k x k block). */
#define SHARP_FACTOR_X (USABLE_H_RES / FB_WIDTH)
#define SHARP_FACTOR_Y (LCD_V_RES / FB_HEIGHT)
#define SHARP_FACTOR   (SHARP_FACTOR_X < SHARP_FACTOR_Y ? SHARP_FACTOR_X : SHARP_FACTOR_Y)

static FuriHalDisplayScaleMode scale_mode = FuriHalDisplayScaleSmooth;
/* Requested mode; applied by the GUI thread at the start of the next commit so
 * the geometry never changes underneath a frame being rendered. */
static volatile FuriHalDisplayScaleMode scale_mode_pending = FuriHalDisplayScaleSmooth;
static size_t scaled_w = SCALED_WIDTH;
static size_t scaled_h = SCALED_HEIGHT;
static size_t margin_x = (LCD_H_RES - SCALED_WIDTH) / 2;
static size_t margin_y = (LCD_V_RES - SCALED_HEIGHT) / 2;

/* Native top bar (HD status bar, see furi_hal_display_topbar_set). The UI area
 * starts below it; every commit path leaves rows [0, topbar_h) alone and the
 * strip is sent on its own when it changed. */
static const uint16_t* volatile topbar_px_pending = NULL;
static volatile uint16_t topbar_h_pending = 0;
static const uint16_t* topbar_px = NULL;
static size_t topbar_h = 0;
static volatile bool topbar_dirty = false;
#define MARGIN_X margin_x
#define MARGIN_Y margin_y

/* Colors from board config — both are set at runtime so the user can pick
 * UI Background (fg_color, the field that fills "unset" mono pixels) and
 * UI Foreground (bg_color, what fills "set" pixels = drawn UI elements). */
static uint16_t fg_color;
static uint16_t bg_color;

/* SPI configuration from board config */
#define LCD_SPI_HOST   BOARD_LCD_SPI_HOST
#define LCD_SPI_FREQ   BOARD_LCD_SPI_FREQ_HZ
#define LCD_CMD_BITS   BOARD_LCD_CMD_BITS
#define LCD_PARAM_BITS BOARD_LCD_PARAM_BITS

/* Stripe-based rendering: render & DMA-send N lines at a time.
 * Reduces DMA buffer from full-frame (~110KB) to a small stripe. Larger stripes
 * mean fewer CASET/RASET/RAMWR round trips per frame; 32 lines keeps the buffer
 * at ~20KB of internal DMA RAM while cutting the transaction count from 20 to 5
 * for the Flipper UI area. */
#define STRIPE_HEIGHT 32

static esp_lcd_panel_handle_t panel_handle = NULL;
static esp_lcd_panel_io_handle_t io_handle = NULL;
static bool panel_is_asleep = false; /* guards the sleep/wake pair */
static uint16_t* rgb565_buf = NULL; // STRIPE_HEIGHT lines only
static esp_err_t display_draw_bitmap(
    esp_lcd_panel_handle_t panel, int x0, int y0, int x1, int y1, const void* px);
static SemaphoreHandle_t lcd_flush_done = NULL;
static uint8_t x_scale_lut[SCALED_WIDTH];
static uint8_t y_scale_lut[SCALED_HEIGHT];
/* Smooth mode: an upscaled LCD pixel overlaps at most two mono pixels per
 * axis — the one in the LUT above and the next one. *_w holds the share of
 * the first one in 1/16 (16 = entirely inside it). */
static uint8_t x_scale_w[SCALED_WIDTH];
static uint8_t y_scale_w[SCALED_HEIGHT];
/* 17 blend steps between field colour (0) and ink colour (16), byte-swapped
 * RGB565 like fg_color/bg_color. Rebuilt when either colour changes. */
static uint16_t blend_lut[17];
static uint16_t blend_lut_fg;
static uint16_t blend_lut_bg;
static bool blend_lut_valid = false;

/* Frame de-duplication: the GUI re-commits the same 1KB mono framebuffer for
 * events that did not change a single pixel (status bar timers, view port
 * bookkeeping, repeated redraw requests). Pushing 110KB over SPI for those is
 * pure waste, so the previous buffer is kept and identical frames are dropped. */
static uint8_t fb_shadow[FB_WIDTH * FB_HEIGHT / 8];
static bool fb_shadow_valid = false;
/* Colours the shadow frame was drawn with. A colour change (profile switch,
 * Spectrum tick) must repaint the whole UI area even when the mono frame is
 * identical, otherwise the new colours only showed up where pixels changed. */
static uint16_t fb_shadow_fg;
static uint16_t fb_shadow_bg;

/* Inverse of the scale LUTs: for each mono row/column, the first scaled
 * row/column that samples it and one past the last. Used to turn the changed
 * mono rectangle into the LCD window to refresh. */
static uint16_t y_mono_first[FB_HEIGHT + 1];
static uint16_t x_mono_first[FB_WIDTH + 1];

/* Margin strips only depend on the background colour (and the fixed geometry),
 * not on the frame contents. Repainting them every frame used to cost ~40 tiny
 * SPI transactions per frame; now it happens once per colour change. */
static uint16_t margin_painted_color;
static bool margin_painted = false;

/* Lightweight frame timing, logged once per second, to keep the commit path
 * measurable on real hardware without a scope. */
static uint32_t dbg_frame_count;
static uint32_t dbg_frame_us_sum;
static uint32_t dbg_frame_us_max;
static uint32_t dbg_logged_frames;

/* Colour backdrop (Embo colour animations). A full-panel RGB565 image that
 * shows through every "unset" mono pixel while it is requested. The desktop
 * animation view decodes its frames into this buffer from its draw callback
 * and calls furi_hal_display_backdrop_request() for every frame it wants the
 * backdrop on; both run on the GUI thread right before the commit, so there is
 * no tearing and no lock. A frame without a request (menus, apps) falls back
 * to the plain two-colour UI. The buffer lives in PSRAM (~106 KB). */
static uint16_t* backdrop_buf = NULL;
static bool backdrop_requested = false;
static bool backdrop_active = false;
static bool backdrop_dirty = false;
static uint16_t bd_x0, bd_y0, bd_x1, bd_y1;

static bool furi_hal_display_flush_done_callback(
    esp_lcd_panel_io_handle_t panel_io,
    esp_lcd_panel_io_event_data_t* edata,
    void* user_ctx) {
    UNUSED(panel_io);
    UNUSED(edata);
    UNUSED(user_ctx);

    BaseType_t yield = pdFALSE;
    if(lcd_flush_done) {
        xSemaphoreGiveFromISR(lcd_flush_done, &yield);
    }

    return yield == pdTRUE;
}

bool furi_hal_display_draw_rgb565(
    uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint16_t* pixels) {
    if(!panel_handle || !io_handle || !pixels || !width || !height ||
       (uint32_t)x + width > LCD_H_RES || (uint32_t)y + height > LCD_V_RES) return false;
    if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) return false;
    esp_err_t result = display_draw_bitmap(panel_handle, x, y, x + width, y + height, pixels);
    /* Keep the bus lock until the DMA queue is empty; see furi_hal_display_sync(). */
    bool drained = furi_hal_display_sync();
    furi_hal_spi_bus_unlock();

    /* This raw panel write overwrote pixels the GUI commit path caches
     * assumptions about: the margin strips (painted once, only repainted on a
     * colour change) and the de-dup shadow of the last mono frame. Invalidate
     * both so the next furi_hal_display_commit() repaints the margins and does
     * not skip the frame as "unchanged". Without this, leaving a direct-draw
     * full-screen app (Sub-GHz spectrum, streaming) left its pixels in the
     * margins and the UI looked inset/smaller. */
    margin_painted = false;
    fb_shadow_valid = false;
    if(y < topbar_h) topbar_dirty = true;

    return result == ESP_OK && drained;
}

static void furi_hal_display_prepare_flush(void) {
    if(!lcd_flush_done) return;

    xSemaphoreTake(lcd_flush_done, 0);
}

static void furi_hal_display_wait_flush(void) {
    if(!lcd_flush_done) return;

    if(xSemaphoreTake(lcd_flush_done, pdMS_TO_TICKS(250)) != pdTRUE) {
        ESP_LOGW(TAG, "Timed out waiting for LCD flush");
    }
}

bool furi_hal_display_sync(void) {
    if(!io_handle) return false;

    /* ST7789 NOP: a parameter-only command with no payload. esp_lcd's SPI panel
     * IO drains every in-flight colour transaction before issuing it, so when
     * this returns the panel's DMA queue is empty and the SPI command register
     * is idle again.
     *
     * The caller must already hold the shared SPI bus mutex (furi_hal_spi_bus_lock),
     * otherwise another device can slip in between the drain and its own
     * transaction. That is exactly the espressif/esp-idf#17860 window. */
    esp_err_t err = esp_lcd_panel_io_tx_param(io_handle, 0x00, NULL, 0);
    if(err != ESP_OK) {
        ESP_LOGW(TAG, "LCD drain (NOP) failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

static void furi_hal_display_init_scale_lut(void) {
    if(scale_mode == FuriHalDisplayScaleSharp && SHARP_FACTOR >= 1) {
        scaled_w = FB_WIDTH * SHARP_FACTOR;
        scaled_h = FB_HEIGHT * SHARP_FACTOR;
    } else {
        scaled_w = SCALED_WIDTH;
        scaled_h = SCALED_HEIGHT;
    }
    /* With the HD top bar the classic image must fit below it: shrink it
     * (keeping 2:1) instead of letting it overwrite the bar rows. */
    const size_t avail = LCD_V_RES > topbar_h ? LCD_V_RES - topbar_h : 0;
    if(topbar_h && scaled_h > avail && avail >= FB_HEIGHT) {
        scaled_h = avail;
        scaled_w = (avail * FB_WIDTH) / FB_HEIGHT;
    }
    margin_x = (LCD_H_RES - scaled_w) / 2;
    margin_y = scaled_h <= avail ? topbar_h + (avail - scaled_h) / 2 : (LCD_V_RES - scaled_h) / 2;

    for(size_t x = 0; x < scaled_w; x++) {
        x_scale_lut[x] = (x * FB_WIDTH) / scaled_w;
        /* Coverage of LCD column x = [x*128, (x+1)*128) in units of 1/scaled_w
         * mono pixel; the boundary to the next mono column sits at (a+1)*w. */
        const size_t start = x * FB_WIDTH, end = start + FB_WIDTH;
        const size_t boundary = ((size_t)x_scale_lut[x] + 1) * scaled_w;
        x_scale_w[x] = (end <= boundary || x_scale_lut[x] + 1 >= FB_WIDTH) ?
                           16 :
                           (uint8_t)(((boundary - start) * 16 + FB_WIDTH / 2) / FB_WIDTH);
    }

    for(size_t y = 0; y < scaled_h; y++) {
        y_scale_lut[y] = (y * FB_HEIGHT) / scaled_h;
        const size_t start = y * FB_HEIGHT, end = start + FB_HEIGHT;
        const size_t boundary = ((size_t)y_scale_lut[y] + 1) * scaled_h;
        y_scale_w[y] = (end <= boundary || y_scale_lut[y] + 1 >= FB_HEIGHT) ?
                           16 :
                           (uint8_t)(((boundary - start) * 16 + FB_HEIGHT / 2) / FB_HEIGHT);
    }

    /* Inverse LUTs (the forward LUTs are monotonic). */
    size_t sx = 0;
    for(size_t x = 0; x <= FB_WIDTH; x++) {
        while(sx < scaled_w && x_scale_lut[sx] < x) sx++;
        x_mono_first[x] = sx;
    }
    size_t sy = 0;
    for(size_t y = 0; y <= FB_HEIGHT; y++) {
        while(sy < scaled_h && y_scale_lut[sy] < y) sy++;
        y_mono_first[y] = sy;
    }
}

/* fg_color/bg_color are RGB565 with the bytes swapped for the SPI DMA. */
static void display_update_blend_lut(uint16_t field, uint16_t ink) {
    if(blend_lut_valid && blend_lut_fg == field && blend_lut_bg == ink) return;
    const uint16_t f = (uint16_t)((field << 8) | (field >> 8));
    const uint16_t k = (uint16_t)((ink << 8) | (ink >> 8));
    const int fr = f >> 11, fg = (f >> 5) & 0x3F, fb = f & 0x1F;
    const int kr = k >> 11, kg = (k >> 5) & 0x3F, kb = k & 0x1F;
    for(int i = 0; i <= 16; i++) {
        const int r = fr + ((kr - fr) * i + 8) / 16;
        const int g = fg + ((kg - fg) * i + 8) / 16;
        const int b = fb + ((kb - fb) * i + 8) / 16;
        const uint16_t v = (uint16_t)((r << 11) | (g << 5) | b);
        blend_lut[i] = (uint16_t)((v << 8) | (v >> 8));
    }
    blend_lut_fg = field;
    blend_lut_bg = ink;
    blend_lut_valid = true;
}

static inline uint8_t mono_bit(const uint8_t* data, size_t x, size_t y) {
    return (data[(y >> 3) * FB_WIDTH + x] >> (y & 7)) & 1U;
}

/* Find the bounding box of mono pixels that differ from the shadow frame.
 * Returns false when nothing changed. Rows are in mono pixels, end-exclusive. */
static bool display_dirty_rect(
    const uint8_t* data, size_t* x0, size_t* x1, size_t* y0, size_t* y1) {
    size_t min_x = FB_WIDTH, max_x = 0;
    size_t min_y = FB_HEIGHT, max_y = 0;
    for(size_t page = 0; page < FB_HEIGHT / 8; page++) {
        const uint8_t* a = &data[page * FB_WIDTH];
        const uint8_t* b = &fb_shadow[page * FB_WIDTH];
        uint8_t rows = 0;
        for(size_t x = 0; x < FB_WIDTH; x++) {
            const uint8_t d = a[x] ^ b[x];
            if(d) {
                rows |= d;
                if(x < min_x) min_x = x;
                if(x > max_x) max_x = x;
            }
        }
        if(rows) {
            const size_t first = page * 8 + (size_t)__builtin_ctz(rows);
            const size_t last = page * 8 + 7 - ((size_t)__builtin_clz((uint32_t)rows) - 24);
            if(first < min_y) min_y = first;
            if(last > max_y) max_y = last;
        }
    }
    if(min_x > max_x) return false;
    *x0 = min_x;
    *x1 = max_x + 1;
    *y0 = min_y;
    *y1 = max_y + 1;
    return true;
}

static void display_fill_color(uint16_t color) {
    uint16_t* line = heap_caps_malloc(LCD_H_RES * sizeof(uint16_t), MALLOC_CAP_DMA);
    if(!line) return;
    for(int i = 0; i < LCD_H_RES; i++) line[i] = color;
    furi_hal_spi_bus_lock();
    for(int y = 0; y < LCD_V_RES; y++) {
        furi_hal_display_prepare_flush();
        display_draw_bitmap(panel_handle, 0, y, LCD_H_RES, y + 1, line);
        furi_hal_display_wait_flush();
    }
    furi_hal_spi_bus_unlock();
    free(line);
}


void furi_hal_display_init(void) {
    ESP_LOGI(TAG, "Initializing display for %s", BOARD_NAME);
    furi_hal_spi_bus_init();
    if(!lcd_flush_done) {
        lcd_flush_done = xSemaphoreCreateBinary();
        ESP_ERROR_CHECK(lcd_flush_done ? ESP_OK : ESP_ERR_NO_MEM);
    }

    /* Initialize SPI bus */
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = gpio_lcd_din.pin,
        .miso_io_num = gpio_sdcard_miso.pin,
        .sclk_io_num = gpio_lcd_clk.pin,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        /* Must cover the largest single transfer the panel driver queues:
         * one stripe of SCALED_WIDTH pixels, or a full-width margin strip
         * painted through the same scratch buffer. */
        .max_transfer_sz = LCD_H_RES * STRIPE_HEIGHT * sizeof(uint16_t),
    };
    esp_err_t spi_err = spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    /* ESP_ERR_INVALID_STATE is OK — bus may already be initialized by SubGHz on shared-bus boards */
    if(spi_err != ESP_OK && spi_err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(spi_err);
    }

    /* Create panel IO (SPI) */
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = gpio_lcd_dc.pin,
        .cs_gpio_num = gpio_lcd_cs.pin,
        .pclk_hz = LCD_SPI_FREQ,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .spi_mode = 0,
        .trans_queue_depth = 1,
        .on_color_trans_done = furi_hal_display_flush_done_callback,
        .user_ctx = NULL,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_SPI_HOST, &io_config, &io_handle));

    /* Create ST7789 panel */
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = gpio_lcd_rst.pin,
#if defined(BOARD_LCD_COLOR_ORDER_BGR) && BOARD_LCD_COLOR_ORDER_BGR
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
#else
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
#endif
        .bits_per_pixel = 16,
    };
    /* --- Bring the ST7789 to a known-clean state, every boot --------------
     * A software reset (esp_restart) does NOT power-cycle the display: the
     * ST7789 keeps every register — MADCTL/colour-order, COLMOD, inversion,
     * rotation. That happens after an `esptool` flash *and* after any other
     * firmware that configured the panel differently ran before us. If any of
     * that lingers the R/B channels end up swapped — Flipper orange shows up as
     * blue — until the user pulls the battery (a real cold boot). So we do what
     * a thorough driver (TFT_eSPI) does on every init: hardware-reset pulse →
     * SWRESET command → full panel init → re-assert COLMOD. After that the panel
     * is in *our* configuration regardless of what ran before. */

    /* 1) Hardware reset pulse on RESX (HIGH → LOW → HIGH, generous timing). */
    gpio_config_t rst_cfg = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << gpio_lcd_rst.pin,
    };
    gpio_config(&rst_cfg);
    gpio_set_level((gpio_num_t)gpio_lcd_rst.pin, 1);   /* ensure a clean falling edge */
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t)gpio_lcd_rst.pin, 0);   /* assert reset (active low) */
    vTaskDelay(pdMS_TO_TICKS(20));                      /* RESX min low is 10us; be generous */
    gpio_set_level((gpio_num_t)gpio_lcd_rst.pin, 1);   /* release reset */
    vTaskDelay(pdMS_TO_TICKS(150));                     /* ST7789: wait ≥120ms after reset */

    /* 2) Software reset (0x01) — re-loads all registers to factory defaults
     *    even if the RESX pulse above didn't fully take (e.g. a glitch on the
     *    line right after the ESP32 digital reset). The display still draws
     *    pixels in that case, so this command reaches it just fine. */
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io_handle, 0x01 /* SWRESET */, NULL, 0));
    vTaskDelay(pdMS_TO_TICKS(150));

    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_handle));

    /* 3) esp_lcd does another RESX pulse, then SLPOUT + COLMOD + MADCTL. */
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));

    /* Display orientation and corrections from board config (these (re)write
     * MADCTL with our colour order + mirror/swap bits, and INVON/INVOFF). */
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_handle, BOARD_LCD_INVERT_COLOR));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_handle, BOARD_LCD_SWAP_XY));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_handle, BOARD_LCD_MIRROR_X, BOARD_LCD_MIRROR_Y));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel_handle, BOARD_LCD_GAP_X, BOARD_LCD_GAP_Y));

    /* 4) Belt-and-suspenders: pin down pixel format + normal display mode.
     *    COLMOD 0x55 = 16 bits/pixel (RGB565) — matches bits_per_pixel=16 above;
     *    NORON (0x13) = normal display mode (not partial/idle). Both are no-ops
     *    when the state is already right and cost nothing. */
    {
        const uint8_t colmod = 0x55;
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io_handle, 0x3A /* COLMOD */, &colmod, 1));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io_handle, 0x13 /* NORON */, NULL, 0));

    /* Turn on display */
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));

    fg_color = BOARD_LCD_FG_COLOR;
    bg_color = BOARD_LCD_BG_COLOR;
    margin_painted = false;
    fb_shadow_valid = false;

    furi_hal_display_init_scale_lut();

    /* Allocate DMA-capable RGB565 stripe buffer (STRIPE_HEIGHT lines only).
     * Sized to the full LCD width so the same scratch buffer can paint the
     * full-width top/bottom margin strips as well as the scaled UI stripes. */
    size_t stripe_bytes = LCD_H_RES * STRIPE_HEIGHT * sizeof(uint16_t);
    rgb565_buf = heap_caps_malloc(stripe_bytes, MALLOC_CAP_DMA);
    if(!rgb565_buf) {
        ESP_LOGE(TAG, "Failed to allocate RGB565 stripe buffer (%d bytes)",
                 (int)stripe_bytes);
        return;
    }

    /* Clear entire screen to background (unset pixels = FG) */
    display_fill_color(fg_color);
    topbar_dirty = true;

    ESP_LOGI(TAG, "Display initialized (%dx%d, scaled %dx%d, stripe=%d lines, buf=%d bytes)",
             FB_WIDTH, FB_HEIGHT, SCALED_WIDTH, SCALED_HEIGHT, STRIPE_HEIGHT, (int)stripe_bytes);
}

/* Send one solid-color rectangle. The global bus lock is taken only for the
 * actual SPI transaction and released while waiting for DMA, so other devices
 * (SD, NFC, CC1101) can make progress between flushes. Returns false if the bus
 * could not be taken in time (the caller aborts the frame rather than blocking
 * the UI forever). */
static bool display_paint_rect_unlocked(
    size_t x, size_t y, size_t w, size_t h, uint16_t color) {
    if(w == 0 || h == 0 || w > LCD_H_RES) return true;

    for(size_t y_off = 0; y_off < h; y_off += STRIPE_HEIGHT) {
        size_t chunk_h = h - y_off;
        if(chunk_h > STRIPE_HEIGHT) chunk_h = STRIPE_HEIGHT;

        const size_t px_count = w * chunk_h;
        for(size_t i = 0; i < px_count; i++) rgb565_buf[i] = color;

        if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) return false;
        furi_hal_display_prepare_flush();
        display_draw_bitmap(
            panel_handle, x, y + y_off, x + w, y + y_off + chunk_h, rgb565_buf);
        /* Drain the panel's DMA queue while the shared-bus mutex is still held.
         * esp_lcd releases the SPI bus as soon as it has queued the transfer,
         * so unlocking earlier would let CC1101/nRF24/NFC start a command on a
         * busy peripheral (espressif/esp-idf#17860). */
        furi_hal_display_wait_flush();
        furi_hal_display_sync();
        furi_hal_spi_bus_unlock();
    }

    return true;
}

uint16_t* furi_hal_display_backdrop_get(void) {
    if(!backdrop_buf) {
        backdrop_buf = heap_caps_calloc(
            (size_t)LCD_H_RES * LCD_V_RES, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if(!backdrop_buf) ESP_LOGW(TAG, "No PSRAM for the colour backdrop");
    }
    return backdrop_buf;
}

void furi_hal_display_backdrop_mark_dirty(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    if(x1 > LCD_H_RES) x1 = LCD_H_RES;
    if(y1 > LCD_V_RES) y1 = LCD_V_RES;
    if(x0 >= x1 || y0 >= y1) return;
    if(!backdrop_dirty) {
        bd_x0 = x0, bd_y0 = y0, bd_x1 = x1, bd_y1 = y1;
        backdrop_dirty = true;
        return;
    }
    if(x0 < bd_x0) bd_x0 = x0;
    if(y0 < bd_y0) bd_y0 = y0;
    if(x1 > bd_x1) bd_x1 = x1;
    if(y1 > bd_y1) bd_y1 = y1;
}

static uint32_t backdrop_owner = 0;

bool furi_hal_display_backdrop_claim(uint32_t owner) {
    const bool changed = backdrop_owner != owner;
    backdrop_owner = owner;
    return changed;
}

void furi_hal_display_backdrop_request(void) {
    if(backdrop_buf) backdrop_requested = true;
}

bool furi_hal_display_backdrop_is_requested(void) {
    return backdrop_requested;
}

static inline uint16_t display_blend_swapped(uint16_t px, int kr, int kg, int kb, int v) {
    const uint16_t p = (uint16_t)((px << 8) | (px >> 8));
    const int pr = p >> 11, pg = (p >> 5) & 0x3F, pb = p & 0x1F;
    const int r = pr + ((kr - pr) * v + 8) / 16;
    const int g = pg + ((kg - pg) * v + 8) / 16;
    const int b = pb + ((kb - pb) * v + 8) / 16;
    const uint16_t o = (uint16_t)((r << 11) | (g << 5) | b);
    return (uint16_t)((o << 8) | (o >> 8));
}

/* Commit with the colour backdrop: every LCD pixel is the backdrop pixel mixed
 * with the UI ink by the mono coverage (same area weighting as the smooth
 * scaler). Only the union of the changed mono area and the changed backdrop
 * area is sent. */
static void display_commit_backdrop(const uint8_t* data) {
    const uint16_t fg = fg_color;
    const uint16_t ink = bg_color;
    const bool smooth = (scale_mode == FuriHalDisplayScaleSmooth || scale_mode == FuriHalDisplayScaleHd);

    size_t x0 = 0, x1 = LCD_H_RES, y0 = topbar_h, y1 = LCD_V_RES;
    const bool full = !backdrop_active || !fb_shadow_valid || fb_shadow_bg != ink;
    if(!full) {
        bool any = false;
        size_t ax0 = LCD_H_RES, ax1 = 0, ay0 = LCD_V_RES, ay1 = 0;
        size_t mx0, mx1, my0, my1;
        if(display_dirty_rect(data, &mx0, &mx1, &my0, &my1)) {
            size_t sx0 = x_mono_first[mx0], sx1 = x_mono_first[mx1];
            size_t sy0 = y_mono_first[my0], sy1 = y_mono_first[my1];
            if(sx0 > 0) sx0--;
            if(sy0 > 0) sy0--;
            ax0 = MARGIN_X + sx0, ax1 = MARGIN_X + sx1;
            ay0 = MARGIN_Y + sy0, ay1 = MARGIN_Y + sy1;
            any = true;
        }
        if(backdrop_dirty) {
            if(bd_x0 < ax0) ax0 = bd_x0;
            if(bd_x1 > ax1) ax1 = bd_x1;
            if(bd_y0 < ay0) ay0 = bd_y0;
            if(bd_y1 > ay1) ay1 = bd_y1;
            any = true;
        }
        if(ay0 < topbar_h) ay0 = topbar_h;
        if(!any || ax0 >= ax1 || ay0 >= ay1) return;
        x0 = ax0, x1 = ax1, y0 = ay0, y1 = ay1;
    }

    const uint16_t k = (uint16_t)((ink << 8) | (ink >> 8));
    const int kr = k >> 11, kg = (k >> 5) & 0x3F, kb = k & 0x1F;
    const size_t win_w = x1 - x0;
    size_t rows_per_stripe = (LCD_H_RES * STRIPE_HEIGHT) / win_w;
    if(rows_per_stripe > y1 - y0) rows_per_stripe = y1 - y0;
    const size_t ui_x0 = MARGIN_X, ui_x1 = MARGIN_X + scaled_w;
    const size_t ui_y0 = MARGIN_Y, ui_y1 = MARGIN_Y + scaled_h;

    bool frame_sent = true;
    uint8_t colv[FB_WIDTH];
    for(size_t stripe_y = y0; stripe_y < y1; stripe_y += rows_per_stripe) {
        size_t stripe_h = rows_per_stripe;
        if(stripe_y + stripe_h > y1) stripe_h = y1 - stripe_y;

        for(size_t row = 0; row < stripe_h; row++) {
            const size_t y = stripe_y + row;
            uint16_t* dst = &rgb565_buf[row * win_w];
            const uint16_t* src = &backdrop_buf[y * LCD_H_RES + x0];
            if(y < ui_y0 || y >= ui_y1) {
                memcpy(dst, src, win_w * sizeof(uint16_t));
                continue;
            }
            const size_t sy = y - ui_y0;
            const size_t mono_y = y_scale_lut[sy];
            const size_t ny = (mono_y + 1 < FB_HEIGHT) ? mono_y + 1 : mono_y;
            const int row_w = smooth ? y_scale_w[sy] : 16;
            for(size_t x = 0; x < FB_WIDTH; x++) {
                colv[x] = (uint8_t)(row_w * mono_bit(data, x, mono_y) +
                                    (16 - row_w) * mono_bit(data, x, ny));
            }
            for(size_t i = 0; i < win_w; i++) {
                const size_t x = x0 + i;
                if(x < ui_x0 || x >= ui_x1) {
                    dst[i] = src[i];
                    continue;
                }
                const size_t sx = x - ui_x0;
                const size_t a = x_scale_lut[sx];
                int v;
                if(smooth) {
                    const int wx = x_scale_w[sx];
                    const int va = colv[a];
                    const int vb = (wx < 16 && a + 1 < FB_WIDTH) ? colv[a + 1] : 0;
                    v = (wx * va + (16 - wx) * vb + 8) >> 4;
                } else {
                    v = colv[a];
                }
                if(v <= 0) {
                    dst[i] = src[i];
                } else if(v >= 16) {
                    dst[i] = ink;
                } else {
                    dst[i] = display_blend_swapped(src[i], kr, kg, kb, v);
                }
            }
        }

        if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) {
            frame_sent = false;
            break;
        }
        furi_hal_display_prepare_flush();
        display_draw_bitmap(
            panel_handle, x0, stripe_y, x1, stripe_y + stripe_h, rgb565_buf);
        furi_hal_display_wait_flush();
        furi_hal_display_sync();
        furi_hal_spi_bus_unlock();
    }

    if(frame_sent) {
        memcpy(fb_shadow, data, sizeof(fb_shadow));
        fb_shadow_fg = fg;
        fb_shadow_bg = ink;
        fb_shadow_valid = true;
        backdrop_dirty = false;
        backdrop_active = true;
        /* The margins now show backdrop pixels; repaint them when leaving. */
        margin_painted = false;
    } else {
        fb_shadow_valid = false;
    }
}

/* ---- HD canvas commit -------------------------------------------------- */

/* Last HD coverage mask the panel shows (PSRAM), for partial updates. */
static uint8_t* hd_shadow = NULL;
static bool hd_shadow_valid = false;
static bool hd_active = false;
static bool hd_shadow_backdrop = false;
static uint16_t hd_shadow_fg, hd_shadow_ink;
/* 256-step field->ink ramp for frames without backdrop. */
static uint16_t hd_lut[256];
static uint16_t hd_lut_fg, hd_lut_ink;
static bool hd_lut_valid = false;

static void hd_build_lut(uint16_t* lut, uint16_t field, uint16_t ink) {
    const uint16_t f = (uint16_t)((field << 8) | (field >> 8));
    const uint16_t k = (uint16_t)((ink << 8) | (ink >> 8));
    const int fr = f >> 11, fg_ = (f >> 5) & 0x3F, fb = f & 0x1F;
    const int kr = k >> 11, kg = (k >> 5) & 0x3F, kb = k & 0x1F;
    for(int a = 0; a < 256; a++) {
        const int r = fr + ((kr - fr) * a + 127) / 255;
        const int g = fg_ + ((kg - fg_) * a + 127) / 255;
        const int b = fb + ((kb - fb) * a + 127) / 255;
        const uint16_t o = (uint16_t)((r << 11) | (g << 5) | b);
        lut[a] = (uint16_t)((o << 8) | (o >> 8));
    }
}

static void hd_update_lut(uint16_t field, uint16_t ink) {
    if(hd_lut_valid && hd_lut_fg == field && hd_lut_ink == ink) return;
    hd_build_lut(hd_lut, field, ink);
    hd_lut_fg = field;
    hd_lut_ink = ink;
    hd_lut_valid = true;
}

/* App look (hdc_app): plain ink for text and lines, the app's accent colour
 * where the accent mask says a filled box laid the ink, and a thin accent bar
 * in the left margin. Set before every commit_hd; consumed by it. */
static const uint8_t* hd_theme_mask = NULL;
static bool hd_theme_on = false;
static uint16_t hd_theme_ink = 0, hd_theme_accent = 0;
static uint8_t* hd_mask_shadow = NULL;
static bool hd_shadow_theme = false;
static uint16_t hd_shadow_accent = 0;
static uint16_t hd_lut_acc[256];
static uint16_t hd_lut_acc_fg, hd_lut_acc_ink;
static bool hd_lut_acc_valid = false;
#define HD_THEME_BAR_W 3

/* Opaque areas of the frame (bit 1 of the HD canvas accent mask): popups and
 * dialogs drawn over a colour backdrop get the field colour behind them. */
static const uint8_t* hd_opaque_mask = NULL;
static bool hd_shadow_masked = false;

void furi_hal_display_hd_set_opaque(const uint8_t* mask) {
    hd_opaque_mask = mask;
}

void furi_hal_display_hd_set_theme(const uint8_t* mask, bool on, uint16_t ink, uint16_t accent) {
    hd_theme_on = on;
    hd_theme_mask = on ? mask : NULL;
    hd_theme_ink = ink;
    hd_theme_accent = accent;
}

static inline uint16_t hd_mix(uint16_t px, int kr, int kg, int kb, int a) {
    const uint16_t p = (uint16_t)((px << 8) | (px >> 8));
    const int pr = p >> 11, pg = (p >> 5) & 0x3F, pb = p & 0x1F;
    const int r = pr + ((kr - pr) * a + 127) / 255;
    const int g = pg + ((kg - pg) * a + 127) / 255;
    const int b = pb + ((kb - pb) * a + 127) / 255;
    const uint16_t o = (uint16_t)((r << 11) | (g << 5) | b);
    return (uint16_t)((o << 8) | (o >> 8));
}

/* Colour pictures over the HD frame: the ones for the next commit and the
 * ones the panel shows now (to repaint their area when they move or go). */
static FuriHalDisplayHdSprite hd_spr[FURI_HAL_DISPLAY_HD_SPRITES_MAX];
static size_t hd_spr_n = 0;
static FuriHalDisplayHdSprite hd_spr_shown[FURI_HAL_DISPLAY_HD_SPRITES_MAX];
static size_t hd_spr_shown_n = 0;

void furi_hal_display_hd_set_sprites(const FuriHalDisplayHdSprite* sprites, size_t n) {
    if(n > FURI_HAL_DISPLAY_HD_SPRITES_MAX) n = FURI_HAL_DISPLAY_HD_SPRITES_MAX;
    if(n) memcpy(hd_spr, sprites, n * sizeof(*sprites));
    hd_spr_n = n;
}

static void hd_spr_union(
    const FuriHalDisplayHdSprite* s,
    size_t* x0,
    size_t* x1,
    size_t* y0,
    size_t* y1) {
    int l = s->x, t = s->y, r = s->x + s->w, b = s->y + s->h;
    if(l < 0) l = 0;
    if(t < 0) t = 0;
    if(r > LCD_H_RES) r = LCD_H_RES;
    if(b > LCD_V_RES) b = LCD_V_RES;
    if(l >= r || t >= b) return;
    if((size_t)l < *x0) *x0 = l;
    if((size_t)r > *x1) *x1 = r;
    if((size_t)t < *y0) *y0 = t;
    if((size_t)b > *y1) *y1 = b;
}

static inline uint16_t hd_over(uint16_t dst, uint16_t src, int a) {
    const uint16_t d = (uint16_t)((dst << 8) | (dst >> 8));
    const uint16_t s = (uint16_t)((src << 8) | (src >> 8));
    const int dr = d >> 11, dg = (d >> 5) & 0x3F, db = d & 0x1F;
    const int sr = s >> 11, sg = (s >> 5) & 0x3F, sb = s & 0x1F;
    const int r = dr + ((sr - dr) * a + 127) / 255;
    const int g = dg + ((sg - dg) * a + 127) / 255;
    const int b = db + ((sb - db) * a + 127) / 255;
    const uint16_t o = (uint16_t)((r << 11) | (g << 5) | b);
    return (uint16_t)((o << 8) | (o >> 8));
}

/* Lay the sprites over one output row (panel row y, columns x0..x0+w). */
static void hd_spr_row(uint16_t* dst, size_t y, size_t x0, size_t w) {
    for(size_t k = 0; k < hd_spr_n; k++) {
        const FuriHalDisplayHdSprite* s = &hd_spr[k];
        const int sy = (int)y - s->y;
        if(sy < 0 || sy >= s->h) continue;
        int l = s->x > (int)x0 ? s->x : (int)x0;
        int r = s->x + s->w < (int)(x0 + w) ? s->x + s->w : (int)(x0 + w);
        const uint16_t* srgb = &s->rgb[(size_t)sy * s->w];
        const uint8_t* sa = &s->alpha[(size_t)sy * s->w];
        for(int x = l; x < r; x++) {
            const int a = sa[x - s->x];
            if(!a) continue;
            uint16_t* p = &dst[x - (int)x0];
            *p = a == 255 ? srgb[x - s->x] : hd_over(*p, srgb[x - s->x], a);
        }
    }
}

static bool hd_spr_same(void) {
    return hd_spr_n == hd_spr_shown_n &&
           (hd_spr_n == 0 || memcmp(hd_spr, hd_spr_shown, hd_spr_n * sizeof(*hd_spr)) == 0);
}


/* ---- panel mirror for remote viewing (Studio live view in HD) ----------- */
/* When enabled, every block sent to the panel is also copied into a full
 * 320x170 RGB565 copy (PSRAM, panel byte order); the changed area since the
 * last take is tracked so a remote viewer only gets what changed. */
static uint16_t* mirror_buf = NULL;
static SemaphoreHandle_t mirror_lock = NULL;
static volatile bool mirror_on = false;
static int mirror_x0, mirror_y0, mirror_x1, mirror_y1; /* dirty, x1/y1 exclusive */
static bool mirror_full = true;

static void mirror_copy(int x0, int y0, int x1, int y1, const uint16_t* px) {
    if(!mirror_on || !mirror_buf || !px) return;
    if(x0 < 0 || y0 < 0 || x1 > LCD_H_RES || y1 > LCD_V_RES || x0 >= x1 || y0 >= y1) return;
    xSemaphoreTake(mirror_lock, portMAX_DELAY);
    const int w = x1 - x0;
    for(int y = y0; y < y1; y++)
        memcpy(&mirror_buf[(size_t)y * LCD_H_RES + x0], &px[(size_t)(y - y0) * w], (size_t)w * 2);
    if(mirror_x0 >= mirror_x1) {
        mirror_x0 = x0, mirror_x1 = x1, mirror_y0 = y0, mirror_y1 = y1;
    } else {
        if(x0 < mirror_x0) mirror_x0 = x0;
        if(x1 > mirror_x1) mirror_x1 = x1;
        if(y0 < mirror_y0) mirror_y0 = y0;
        if(y1 > mirror_y1) mirror_y1 = y1;
    }
    xSemaphoreGive(mirror_lock);
}

static esp_err_t display_draw_bitmap(
    esp_lcd_panel_handle_t panel,
    int x0,
    int y0,
    int x1,
    int y1,
    const void* px) {
    esp_err_t r = esp_lcd_panel_draw_bitmap(panel, x0, y0, x1, y1, px);
    mirror_copy(x0, y0, x1, y1, px);
    return r;
}

bool furi_hal_display_mirror_enable(bool enable) {
    if(!panel_handle || LCD_H_RES * LCD_V_RES < 320 * 170) return false;
    if(!mirror_lock) mirror_lock = xSemaphoreCreateMutex();
    if(enable && !mirror_buf) {
        mirror_buf = heap_caps_calloc(
            (size_t)LCD_H_RES * LCD_V_RES, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if(!mirror_buf) return false;
    }
    xSemaphoreTake(mirror_lock, portMAX_DELAY);
    mirror_on = enable;
    mirror_full = true;
    mirror_x0 = mirror_x1 = 0;
    xSemaphoreGive(mirror_lock);
    if(enable) {
        /* make the next commit repaint everything so the mirror is complete */
        topbar_dirty = true;
        fb_shadow_valid = false;
        hd_shadow_valid = false;
        margin_painted = false;
    }
    return true;
}

size_t furi_hal_display_mirror_take(uint8_t* out, size_t cap) {
    if(!mirror_on || !mirror_buf || !out) return 0;
    xSemaphoreTake(mirror_lock, portMAX_DELAY);
    if(mirror_full) {
        mirror_x0 = 0, mirror_y0 = 0, mirror_x1 = LCD_H_RES, mirror_y1 = LCD_V_RES;
        mirror_full = false;
    }
    const int x0 = mirror_x0, y0 = mirror_y0, x1 = mirror_x1, y1 = mirror_y1;
    size_t len = 0;
    const int w = x1 - x0;
    /* A protobuf bytes field holds at most 65535 bytes (16-bit pb_size_t), and
     * a whole 320x170 frame is ~106 KB: send the dirty area in bands of rows
     * that fit; the rest stays dirty for the next take. */
    int rows = 0;
    if(w > 0 && y1 > y0 && cap > 12) rows = (int)((cap - 12) / ((size_t)w * 2));
    if(rows > y1 - y0) rows = y1 - y0;
    if(rows > 0) {
        /* "EHD1", then rect x, y, w, h (u16 LE), then RGB565 big endian */
        memcpy(out, "EHD1", 4);
        const uint16_t hdr[4] = {(uint16_t)x0, (uint16_t)y0, (uint16_t)w, (uint16_t)rows};
        memcpy(out + 4, hdr, 8);
        uint8_t* d = out + 12;
        for(int y = y0; y < y0 + rows; y++) {
            memcpy(d, &mirror_buf[(size_t)y * LCD_H_RES + x0], (size_t)w * 2);
            d += (size_t)w * 2;
        }
        len = 12 + (size_t)w * rows * 2;
        if(y0 + rows >= y1)
            mirror_x0 = mirror_x1 = 0; /* all sent */
        else
            mirror_y0 = y0 + rows;
    }
    xSemaphoreGive(mirror_lock);
    return len;
}

bool furi_hal_display_mirror_pending(void) {
    if(!mirror_on || !mirror_lock) return false;
    xSemaphoreTake(mirror_lock, portMAX_DELAY);
    const bool p = mirror_full || mirror_x0 < mirror_x1;
    xSemaphoreGive(mirror_lock);
    return p;
}

bool furi_hal_display_hd_available(void) {
    return panel_handle && rgb565_buf && scale_mode_pending == FuriHalDisplayScaleHd &&
           LCD_H_RES == 320 && LCD_V_RES == 170;
}

static void display_apply_pending_scale(void) {
    const uint16_t* bar_px = topbar_px_pending;
    size_t bar_h = bar_px ? topbar_h_pending : 0;
    if(bar_h >= LCD_V_RES / 2) bar_h = 0;
    topbar_px = bar_px;
    if(scale_mode_pending != scale_mode || bar_h != topbar_h) {
        scale_mode = scale_mode_pending;
        if(bar_h != topbar_h) topbar_dirty = true;
        topbar_h = bar_h;
        furi_hal_display_init_scale_lut();
        margin_painted = false;
        fb_shadow_valid = false;
        hd_shadow_valid = false;
        backdrop_active = false;
    }
}

/* Send the top bar strip if it changed (GUI thread, from the commits). */
static void display_topbar_flush(void) {
    if(!topbar_h || !topbar_px || !topbar_dirty) return;
    if(topbar_h * LCD_H_RES > (size_t)LCD_H_RES * STRIPE_HEIGHT) return;
    topbar_dirty = false;
    memcpy(rgb565_buf, topbar_px, topbar_h * LCD_H_RES * sizeof(uint16_t));
    if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) {
        topbar_dirty = true; /* bus busy: next frame */
        return;
    }
    furi_hal_display_prepare_flush();
    display_draw_bitmap(panel_handle, 0, 0, LCD_H_RES, topbar_h, rgb565_buf);
    furi_hal_display_wait_flush();
    furi_hal_display_sync();
    furi_hal_spi_bus_unlock();
}

void furi_hal_display_topbar_set(const uint16_t* px, uint16_t h) {
    if(!px) h = 0;
    if(px != topbar_px_pending || h != topbar_h_pending) topbar_dirty = true;
    topbar_px_pending = px;
    topbar_h_pending = h;
}

void furi_hal_display_topbar_invalidate(void) {
    topbar_dirty = true;
}

uint16_t furi_hal_display_topbar_height(void) {
    if(!topbar_px_pending || topbar_h_pending >= LCD_V_RES / 2) return 0;
    return topbar_h_pending;
}

void furi_hal_display_commit_hd(const uint8_t* cov, const uint8_t* mono) {
    if(!panel_handle || !rgb565_buf || !cov) return;
    display_apply_pending_scale();
    if(scale_mode != FuriHalDisplayScaleHd) {
        furi_hal_display_commit(mono, FB_WIDTH * FB_HEIGHT / 8);
        return;
    }
    display_topbar_flush();
    const size_t W = LCD_H_RES, H = LCD_V_RES;
    const size_t top = topbar_h; /* rows above belong to the top bar */
    if(!hd_shadow) hd_shadow = heap_caps_malloc(W * H, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    const bool use_bd = backdrop_requested && backdrop_buf;
    backdrop_requested = false;
    const bool theme = hd_theme_on;
    const uint16_t accent = hd_theme_accent;
    const uint8_t* opaque = hd_opaque_mask;
    hd_opaque_mask = NULL;
    const uint8_t* mask = theme ? hd_theme_mask : NULL;
    /* the opaque bits only matter where a backdrop would show through */
    if(!mask && use_bd) mask = opaque;
    hd_theme_on = false;
    hd_theme_mask = NULL;
    if(mask && !hd_mask_shadow) hd_mask_shadow = heap_caps_malloc(W * H, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!hd_mask_shadow) mask = NULL;
    const uint16_t field = fg_color, ink = theme ? hd_theme_ink : bg_color;
    if(!use_bd) hd_update_lut(field, ink);
    if(theme && mask && !use_bd &&
       (!hd_lut_acc_valid || hd_lut_acc_fg != field || hd_lut_acc_ink != accent)) {
        hd_build_lut(hd_lut_acc, field, accent);
        hd_lut_acc_fg = field;
        hd_lut_acc_ink = accent;
        hd_lut_acc_valid = true;
    }

    size_t x0 = 0, x1 = W, y0 = top, y1 = H;
    const bool full = !hd_active || !hd_shadow || !hd_shadow_valid || hd_shadow_fg != field ||
                      hd_shadow_ink != ink || hd_shadow_backdrop != use_bd ||
                      hd_shadow_theme != theme || (theme && hd_shadow_accent != accent) ||
                      (mask != NULL) != hd_shadow_masked;
    if(!full) {
        size_t ax0 = W, ax1 = 0, ay0 = H, ay1 = 0;
        for(size_t y = top; y < H; y++) {
            const uint8_t* a = &cov[y * W];
            const uint8_t* b = &hd_shadow[y * W];
            const uint8_t* ma = mask ? &mask[y * W] : NULL;
            const uint8_t* mb = mask ? &hd_mask_shadow[y * W] : NULL;
            if(memcmp(a, b, W) == 0 && (!ma || memcmp(ma, mb, W) == 0)) continue;
            size_t l = 0, r = W - 1;
            while(l < r && a[l] == b[l] && (!ma || ma[l] == mb[l])) l++;
            while(r > l && a[r] == b[r] && (!ma || ma[r] == mb[r])) r--;
            if(l < ax0) ax0 = l;
            if(r + 1 > ax1) ax1 = r + 1;
            if(y < ay0) ay0 = y;
            ay1 = y + 1;
        }
        if(use_bd && backdrop_dirty) {
            if(bd_x0 < ax0) ax0 = bd_x0;
            if(bd_x1 > ax1) ax1 = bd_x1;
            if(bd_y0 < ay0) ay0 = bd_y0;
            if(bd_y1 > ay1) ay1 = bd_y1;
        }
        if(!hd_spr_same()) {
            for(size_t k = 0; k < hd_spr_shown_n; k++)
                hd_spr_union(&hd_spr_shown[k], &ax0, &ax1, &ay0, &ay1);
            for(size_t k = 0; k < hd_spr_n; k++) hd_spr_union(&hd_spr[k], &ax0, &ax1, &ay0, &ay1);
        } else if(ax0 < ax1 && ay0 < ay1) {
            /* Sprites over a changed area are drawn again in full. */
            for(size_t k = 0; k < hd_spr_n; k++) {
                const FuriHalDisplayHdSprite* q = &hd_spr[k];
                if(q->x < (int)ax1 && q->x + q->w > (int)ax0 && q->y < (int)ay1 &&
                   q->y + q->h > (int)ay0)
                    hd_spr_union(q, &ax0, &ax1, &ay0, &ay1);
            }
        }
        if(ay0 < top) ay0 = top;
        if(ax0 >= ax1 || ay0 >= ay1) return; /* nothing changed */
        x0 = ax0, x1 = ax1, y0 = ay0, y1 = ay1;
    }

    const uint16_t k = (uint16_t)((ink << 8) | (ink >> 8));
    const int kr = k >> 11, kg = (k >> 5) & 0x3F, kb = k & 0x1F;
    const uint16_t ka = (uint16_t)((accent << 8) | (accent >> 8));
    const int ar = ka >> 11, ag = (ka >> 5) & 0x3F, ab = ka & 0x1F;
    const size_t win_w = x1 - x0;
    size_t rows_per_stripe = (LCD_H_RES * STRIPE_HEIGHT) / win_w;
    if(rows_per_stripe > y1 - y0) rows_per_stripe = y1 - y0;

    bool frame_sent = true;
    for(size_t stripe_y = y0; stripe_y < y1; stripe_y += rows_per_stripe) {
        size_t stripe_h = rows_per_stripe;
        if(stripe_y + stripe_h > y1) stripe_h = y1 - stripe_y;
        for(size_t row = 0; row < stripe_h; row++) {
            const size_t y = stripe_y + row;
            uint16_t* dst = &rgb565_buf[row * win_w];
            const uint8_t* c = &cov[y * W + x0];
            const uint8_t* mk = mask ? &mask[y * W + x0] : NULL;
            if(use_bd) {
                const uint16_t* src = &backdrop_buf[y * W + x0];
                for(size_t i = 0; i < win_w; i++) {
                    const int a = c[i];
                    const uint8_t mv = mk ? mk[i] : 0;
                    /* opaque (popup, dialog): field colour instead of the backdrop */
                    const uint16_t base = (mv & 2) ? field : src[i];
                    if(theme && (mv & 1)) {
                        dst[i] = a == 0 ? base : (a == 255 ? accent : hd_mix(base, ar, ag, ab, a));
                    } else {
                        dst[i] = a == 0 ? base : (a == 255 ? ink : hd_mix(base, kr, kg, kb, a));
                    }
                }
            } else if(mk) {
                for(size_t i = 0; i < win_w; i++)
                    dst[i] = (mk[i] & 1) ? hd_lut_acc[c[i]] : hd_lut[c[i]];
            } else {
                for(size_t i = 0; i < win_w; i++) dst[i] = hd_lut[c[i]];
            }
            if(theme && x0 < HD_THEME_BAR_W) {
                for(size_t xx = x0; xx < HD_THEME_BAR_W && xx < x1; xx++)
                    if(c[xx - x0] == 0) dst[xx - x0] = accent;
            }
            if(hd_spr_n) hd_spr_row(dst, y, x0, win_w);
        }
        if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) {
            frame_sent = false;
            break;
        }
        furi_hal_display_prepare_flush();
        display_draw_bitmap(panel_handle, x0, stripe_y, x1, stripe_y + stripe_h, rgb565_buf);
        furi_hal_display_wait_flush();
        furi_hal_display_sync();
        furi_hal_spi_bus_unlock();
    }

    if(frame_sent && hd_shadow) {
        for(size_t y = y0; y < y1; y++) memcpy(&hd_shadow[y * W + x0], &cov[y * W + x0], win_w);
        hd_shadow_valid = true;
        hd_shadow_fg = field;
        hd_shadow_ink = ink;
        hd_shadow_backdrop = use_bd;
        hd_shadow_theme = theme;
        hd_shadow_accent = accent;
        if(mask) {
            for(size_t y = y0; y < y1; y++)
                memcpy(&hd_mask_shadow[y * W + x0], &mask[y * W + x0], win_w);
        }
        hd_shadow_masked = mask != NULL;
        if(use_bd) backdrop_dirty = false;
    } else {
        hd_shadow_valid = false;
    }
    hd_spr_shown_n = hd_spr_n;
    if(hd_spr_n) memcpy(hd_spr_shown, hd_spr, hd_spr_n * sizeof(*hd_spr));
    hd_spr_n = 0;
    hd_active = true;
    /* The classic paths must repaint everything when they take over again. */
    backdrop_active = false;
    fb_shadow_valid = false;
    margin_painted = false;
}

void furi_hal_display_commit(const uint8_t* data, uint32_t size) {
    UNUSED(size);
    if(!panel_handle || !rgb565_buf || !data) return;

    /*
     * Stripe-based rendering: render STRIPE_HEIGHT lines into the small DMA
     * buffer, send via SPI, then render the next stripe.
     * Saves ~110KB of internal DMA-capable SRAM.
     *
     * u8g2 tile buffer layout:
     * 8 pages of 128 bytes each (128 columns × 8 pages = 1024 bytes)
     * Byte at [page * 128 + x]: bit n = pixel at (x, page*8 + n)
     * Bit 0 = top pixel in tile, bit 7 = bottom pixel in tile
     *
     * The global SPI bus mutex is taken per stripe, not for the whole frame: a
     * stripe is rendered into the scratch buffer first, then pushed with the
     * mutex held until the panel's DMA queue drains. Holding it across the
     * whole frame starved the SD card, NFC and sub-GHz drivers for hundreds of
     * milliseconds and made the UI look frozen. The ESP-IDF SPI master only
     * serialises transactions between devices *after* a transfer is queued; it
     * does not keep the bus busy while the LCD DMA is in flight, so the Furi
     * mutex must cover the drain as well (espressif/esp-idf#17860).
     */
    const int64_t commit_start_us = esp_timer_get_time();

    display_apply_pending_scale();
    display_topbar_flush();
    if(hd_active) {
        /* Leaving the HD canvas: the panel shows HD pixels everywhere. */
        hd_active = false;
        hd_shadow_valid = false;
        backdrop_active = false;
        margin_painted = false;
        fb_shadow_valid = false;
    }

    const bool use_backdrop = backdrop_requested && backdrop_buf;
    backdrop_requested = false;
    if(use_backdrop) {
        display_commit_backdrop(data);
        return;
    }
    if(backdrop_active) {
        /* Leaving the backdrop: margins and the whole UI area still show
         * colour pixels, so force a full plain repaint. */
        backdrop_active = false;
        margin_painted = false;
        fb_shadow_valid = false;
    }

    /* Repaint the margin strips only when the background colour actually
     * changed. They are static otherwise: the scaled UI never touches them. */
    if(!margin_painted || margin_painted_color != fg_color) {
        bool painted = true;
        if(MARGIN_Y > topbar_h) {
            painted = display_paint_rect_unlocked(0, topbar_h, LCD_H_RES, MARGIN_Y - topbar_h, fg_color);
        }
        if(painted && MARGIN_Y + scaled_h < LCD_V_RES) {
            painted = display_paint_rect_unlocked(
                0, MARGIN_Y + scaled_h,
                LCD_H_RES, LCD_V_RES - MARGIN_Y - scaled_h, fg_color);
        }
        if(painted && MARGIN_X > 0) {
            painted = display_paint_rect_unlocked(0, MARGIN_Y, MARGIN_X, scaled_h, fg_color);
            painted = painted && display_paint_rect_unlocked(
                MARGIN_X + scaled_w, MARGIN_Y,
                LCD_H_RES - MARGIN_X - scaled_w, scaled_h, fg_color);
        }
        if(!painted) {
            /* Bus busy: retry the margins on a later frame. */
            return;
        }
        margin_painted_color = fg_color;
        margin_painted = true;
    }

    const uint16_t fg = fg_color;
    const uint16_t bg = bg_color;

    /* Partial refresh: only push the LCD window that covers mono pixels that
     * changed since the last frame. Animations, cursors and blinking icons
     * touch a small part of the screen, so most frames move a fraction of the
     * ~97 KB a full frame costs on the 40 MHz shared bus. A colour change or
     * an invalidated shadow (dropped frame, raw panel write) forces a full
     * frame. */
    const bool smooth = (scale_mode == FuriHalDisplayScaleSmooth || scale_mode == FuriHalDisplayScaleHd);
    if(smooth) display_update_blend_lut(fg, bg);

    size_t sx0 = 0, sx1 = scaled_w, sy0 = 0, sy1 = scaled_h;
    if(fb_shadow_valid && fb_shadow_fg == fg && fb_shadow_bg == bg) {
        size_t mx0, mx1, my0, my1;
        if(!display_dirty_rect(data, &mx0, &mx1, &my0, &my1)) {
            /* Nothing changed: the panel already shows this exact frame. */
            return;
        }
        sx0 = x_mono_first[mx0];
        sx1 = x_mono_first[mx1];
        sy0 = y_mono_first[my0];
        sy1 = y_mono_first[my1];
        /* In smooth mode the LCD pixel straddling the left/top edge of the
         * changed area also samples it. */
        if(smooth) {
            if(sx0 > 0) sx0--;
            if(sy0 > 0) sy0--;
        }
        if(sx0 >= sx1 || sy0 >= sy1) return;
    }

    const size_t win_w = sx1 - sx0;
    /* The scratch buffer holds LCD_H_RES * STRIPE_HEIGHT pixels; a narrow
     * window fits more rows per transaction. */
    size_t rows_per_stripe = (LCD_H_RES * STRIPE_HEIGHT) / win_w;
    if(rows_per_stripe > sy1 - sy0) rows_per_stripe = sy1 - sy0;

    bool frame_sent = true;
    for(size_t stripe_y = sy0; stripe_y < sy1; stripe_y += rows_per_stripe) {
        size_t stripe_h = rows_per_stripe;
        if(stripe_y + stripe_h > sy1) {
            stripe_h = sy1 - stripe_y;
        }

        /* Render stripe into buffer. Consecutive LCD rows that sample the same
         * mono row (the vertical upscale) are copied instead of re-expanded. */
        int prev_mono_y = -1;
        int prev_w = -1;
        for(size_t row = 0; row < stripe_h; row++) {
            const size_t sy = stripe_y + row;
            const uint8_t mono_y = y_scale_lut[sy];
            uint16_t* dst = &rgb565_buf[row * win_w];
            const int row_w = smooth ? y_scale_w[sy] : 16;
            if(row > 0 && mono_y == prev_mono_y && row_w == prev_w) {
                memcpy(dst, dst - win_w, win_w * sizeof(uint16_t));
                continue;
            }
            prev_mono_y = mono_y;
            prev_w = row_w;

            if(smooth) {
                /* Area-weighted resample: vertical mix of the two source rows
                 * per mono column first (0..16), then horizontal mix of the
                 * two source columns, mapped through the 17-step colour ramp.
                 * Every edge gets the same width on screen instead of the
                 * alternating 2/3-pixel steps of a plain nearest upscale. */
                const size_t ny = (mono_y + 1 < FB_HEIGHT) ? mono_y + 1 : mono_y;
                const size_t cx0 = x_scale_lut[sx0];
                size_t cx1 = x_scale_lut[sx1 - 1] + 2;
                if(cx1 > FB_WIDTH) cx1 = FB_WIDTH;
                uint8_t colv[FB_WIDTH];
                for(size_t x = cx0; x < cx1; x++) {
                    colv[x] = (uint8_t)(row_w * mono_bit(data, x, mono_y) +
                                        (16 - row_w) * mono_bit(data, x, ny));
                }
                for(size_t i = 0; i < win_w; i++) {
                    const size_t sx = sx0 + i;
                    const size_t a = x_scale_lut[sx];
                    const int wx = x_scale_w[sx];
                    const int va = colv[a];
                    const int vb = (wx < 16) ? colv[a + 1] : 0;
                    dst[i] = blend_lut[(wx * va + (16 - wx) * vb + 8) >> 4];
                }
                continue;
            }
            const size_t page = mono_y >> 3;
            const uint8_t bit_mask = 1U << (mono_y & 0x07);
            const uint8_t* src = &data[page * FB_WIDTH];
            const uint8_t* lut = &x_scale_lut[sx0];

            for(size_t i = 0; i < win_w; i++) {
                dst[i] = (src[lut[i]] & bit_mask) ? bg : fg;
            }
        }

        /* DMA send this stripe: lock only for the register/transfer setup,
         * release while waiting for the DMA flush so the bus stays usable. */
        if(!furi_hal_spi_bus_lock_timeout(DISPLAY_BUS_LOCK_TIMEOUT_MS)) {
            /* Some other SPI user is hogging the bus for way too long. Drop
             * the rest of this frame instead of freezing the GUI thread. */
            ESP_LOGW(
                TAG,
                "commit: SPI bus busy >%dms, frame dropped",
                DISPLAY_BUS_LOCK_TIMEOUT_MS);
            frame_sent = false;
            break;
        }
        furi_hal_display_prepare_flush();
        display_draw_bitmap(
            panel_handle,
            MARGIN_X + sx0, MARGIN_Y + stripe_y,
            MARGIN_X + sx1, MARGIN_Y + stripe_y + stripe_h,
            rgb565_buf);
        /* The bus mutex is held until the panel's DMA queue is empty; see
         * display_paint_rect_unlocked() for why (IDF #17860). */
        furi_hal_display_wait_flush();
        furi_hal_display_sync();
        furi_hal_spi_bus_unlock();
    }

    if(frame_sent) {
        /* Only remember the frame once every stripe actually reached the
         * panel, otherwise a dropped frame would be mistaken for "already
         * displayed" and never redrawn. */
        memcpy(fb_shadow, data, sizeof(fb_shadow));
        fb_shadow_fg = fg;
        fb_shadow_bg = bg;
        fb_shadow_valid = true;
    } else {
        fb_shadow_valid = false;
    }

    const uint32_t frame_us = (uint32_t)(esp_timer_get_time() - commit_start_us);
    dbg_frame_count++;
    dbg_frame_us_sum += frame_us;
    if(frame_us > dbg_frame_us_max) dbg_frame_us_max = frame_us;

    /* Once per second (roughly: every 60 commits) report the average and worst
     * commit time, so a slow frame is visible in the console log. */
    if(dbg_frame_count - dbg_logged_frames >= 60) {
        ESP_LOGI(
            TAG,
            "commit: avg=%lums max=%lums over %lu frames",
            (unsigned long)(dbg_frame_us_sum / dbg_frame_count / 1000U),
            (unsigned long)(dbg_frame_us_max / 1000U),
            (unsigned long)dbg_frame_count);
        dbg_logged_frames = dbg_frame_count;
    }
}

void furi_hal_display_set_backlight(uint8_t brightness) {
    /* brightness 0 means "screen off" here, so pair it with panel sleep; GRAM
     * is retained, so waking shows the last frame with no re-init. */
    if(brightness == 0) {
        furi_hal_light_set(LightBacklight, 0);
        furi_hal_display_sleep();
    } else {
        furi_hal_display_wakeup();
        furi_hal_light_set(LightBacklight, brightness);
    }
}

void furi_hal_display_sleep(void) {
    if(!panel_handle || panel_is_asleep) return;
    furi_hal_spi_bus_lock();
    /* DISPOFF blanks output; SLPIN also stops the oscillator/DC-DC. GRAM kept. */
    esp_lcd_panel_disp_on_off(panel_handle, false);
    esp_lcd_panel_disp_sleep(panel_handle, true);
    furi_hal_spi_bus_unlock();
    panel_is_asleep = true;
    furi_hal_power_publish_idle_state(true);
}

void furi_hal_display_wakeup(void) {
    if(!panel_handle || !panel_is_asleep) return;
    furi_hal_spi_bus_lock();
    /* SLPOUT (driver waits ~100 ms to settle) then DISPON. */
    esp_lcd_panel_disp_sleep(panel_handle, false);
    esp_lcd_panel_disp_on_off(panel_handle, true);
    furi_hal_spi_bus_unlock();
    panel_is_asleep = false;
    furi_hal_power_publish_idle_state(false);
}

bool furi_hal_display_is_asleep(void) {
    return panel_is_asleep;
}

uint16_t furi_hal_display_get_h_res(void) {
    return LCD_H_RES;
}

uint16_t furi_hal_display_get_v_res(void) {
    return LCD_V_RES;
}

esp_lcd_panel_handle_t furi_hal_display_get_panel_handle(void) {
    return panel_handle;
}

void furi_hal_display_set_fg_color(uint16_t color) {
    if(color != fg_color) margin_painted = false;
    fg_color = color;
}

uint16_t furi_hal_display_get_fg_color(void) {
    return fg_color;
}

void furi_hal_display_set_bg_color(uint16_t color) {
    bg_color = color;
}

uint16_t furi_hal_display_get_bg_color(void) {
    return bg_color;
}

void furi_hal_display_set_scale_mode(FuriHalDisplayScaleMode mode) {
    if(mode >= FuriHalDisplayScaleCount) mode = FuriHalDisplayScaleSmooth;
    scale_mode_pending = mode;
}

FuriHalDisplayScaleMode furi_hal_display_get_scale_mode(void) {
    return scale_mode_pending;
}
