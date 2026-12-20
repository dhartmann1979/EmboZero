/**
 * @file furi_hal_subghz_bits.c
 * GDO0 bit stream over I2S1 (see furi_hal_subghz_bits.h).
 */
#include "furi_hal_subghz_bits.h"
#include "boards/board.h"
#include <furi.h>
#include <soc/soc_caps.h>

#define TAG "SubGhzBits"

#if defined(BOARD_HAS_SUBGHZ) && BOARD_HAS_SUBGHZ && defined(BOARD_PIN_CC1101_GDO0) && \
    SOC_I2S_NUM > 1

#include <driver/i2s_std.h>
#include <driver/gpio.h>

static i2s_chan_handle_t bits_ch = NULL;
static bool bits_tx = false;

bool furi_hal_subghz_bits_start(bool tx, uint32_t frame_rate) {
    furi_check(!FURI_IS_IRQ_MODE());
    if(bits_ch) furi_hal_subghz_bits_stop();
    if(frame_rate < 4000 || frame_rate > 48000) frame_rate = 16000;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 128; /* 128 frames = 8 ms at 16 kHz per descriptor */
    chan_cfg.auto_clear = true; /* TX underrun sends zeros (= -dev, short) instead of stale data */
    esp_err_t err = tx ? i2s_new_channel(&chan_cfg, &bits_ch, NULL) :
                         i2s_new_channel(&chan_cfg, NULL, &bits_ch);
    if(err != ESP_OK) {
        FURI_LOG_E(TAG, "no I2S1 channel (%d)", err);
        bits_ch = NULL;
        return false;
    }
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(frame_rate),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg =
            {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = I2S_GPIO_UNUSED,
                .ws = I2S_GPIO_UNUSED,
                .dout = tx ? (gpio_num_t)BOARD_PIN_CC1101_GDO0 : I2S_GPIO_UNUSED,
                .din = tx ? I2S_GPIO_UNUSED : (gpio_num_t)BOARD_PIN_CC1101_GDO0,
                .invert_flags = {.mclk_inv = false, .bclk_inv = false, .ws_inv = false},
            },
    };
    if(i2s_channel_init_std_mode(bits_ch, &cfg) != ESP_OK || i2s_channel_enable(bits_ch) != ESP_OK) {
        FURI_LOG_E(TAG, "I2S1 init failed");
        i2s_del_channel(bits_ch);
        bits_ch = NULL;
        furi_hal_subghz_bits_stop();
        return false;
    }
    bits_tx = tx;
    FURI_LOG_I(TAG, "%s on GDO0=%d, %lu bit/s", tx ? "TX" : "RX", BOARD_PIN_CC1101_GDO0,
               (unsigned long)(frame_rate * 64u));
    return true;
}

size_t furi_hal_subghz_bits_read(uint32_t* words, size_t count, uint32_t timeout_ms) {
    if(!bits_ch || bits_tx || !words || !count) return 0;
    size_t got = 0;
    if(i2s_channel_read(bits_ch, words, count * sizeof(uint32_t), &got, timeout_ms) != ESP_OK &&
       got == 0)
        return 0;
    return got / sizeof(uint32_t);
}

size_t furi_hal_subghz_bits_write(const uint32_t* words, size_t count, uint32_t timeout_ms) {
    if(!bits_ch || !bits_tx || !words || !count) return 0;
    size_t put = 0;
    if(i2s_channel_write(bits_ch, words, count * sizeof(uint32_t), &put, timeout_ms) != ESP_OK &&
       put == 0)
        return 0;
    return put / sizeof(uint32_t);
}

bool furi_hal_subghz_bits_is_running(void) {
    return bits_ch != NULL;
}

void furi_hal_subghz_bits_stop(void) {
    if(bits_ch) {
        i2s_channel_disable(bits_ch);
        i2s_del_channel(bits_ch);
        bits_ch = NULL;
    }
    /* GDO0 back to a plain input, as furi_hal_subghz expects it */
    gpio_reset_pin((gpio_num_t)BOARD_PIN_CC1101_GDO0);
    gpio_set_direction((gpio_num_t)BOARD_PIN_CC1101_GDO0, GPIO_MODE_INPUT);
    bits_tx = false;
}

#else

bool furi_hal_subghz_bits_start(bool tx, uint32_t frame_rate) {
    UNUSED(tx);
    UNUSED(frame_rate);
    return false;
}
size_t furi_hal_subghz_bits_read(uint32_t* words, size_t count, uint32_t timeout_ms) {
    UNUSED(words);
    UNUSED(count);
    UNUSED(timeout_ms);
    return 0;
}
size_t furi_hal_subghz_bits_write(const uint32_t* words, size_t count, uint32_t timeout_ms) {
    UNUSED(words);
    UNUSED(count);
    UNUSED(timeout_ms);
    return 0;
}
bool furi_hal_subghz_bits_is_running(void) {
    return false;
}
void furi_hal_subghz_bits_stop(void) {
}

#endif
