/**
 * @file furi_hal_mic.c
 * PDM microphone via I2S0 RX (see furi_hal_mic.h).
 */
#include "furi_hal_mic.h"
#include "boards/board.h"
#include <furi.h>

#define TAG "FuriHalMic"

#if defined(BOARD_HAS_MIC) && BOARD_HAS_MIC && defined(BOARD_PIN_MIC_CLK) && \
    defined(BOARD_PIN_MIC_DATA)

#include <driver/i2s_pdm.h>
#include <driver/gpio.h>

static FuriMutex* mic_mutex = NULL;
static i2s_chan_handle_t mic_rx = NULL;

void furi_hal_mic_init(void) {
    if(!mic_mutex) mic_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
}

bool furi_hal_mic_is_available(void) {
    return true;
}

bool furi_hal_mic_acquire(uint32_t timeout_ms) {
    furi_check(!FURI_IS_IRQ_MODE());
    if(!mic_mutex) return false;
    return furi_mutex_acquire(mic_mutex, furi_ms_to_ticks(timeout_ms)) == FuriStatusOk;
}

static bool mic_is_mine(void) {
    return mic_mutex && furi_mutex_get_owner(mic_mutex) == furi_thread_get_current_id();
}

void furi_hal_mic_release(void) {
    furi_check(mic_is_mine());
    furi_hal_mic_stop();
    furi_check(furi_mutex_release(mic_mutex) == FuriStatusOk);
}

bool furi_hal_mic_start(uint32_t sample_rate) {
    furi_check(mic_is_mine());
    if(mic_rx) return true;
    if(sample_rate < 8000 || sample_rate > 48000) sample_rate = 16000;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = 256;
    if(i2s_new_channel(&chan_cfg, NULL, &mic_rx) != ESP_OK) {
        FURI_LOG_E(TAG, "no RX channel on I2S0");
        mic_rx = NULL;
        return false;
    }
    i2s_pdm_rx_config_t cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(sample_rate),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg =
            {
                .clk = (gpio_num_t)BOARD_PIN_MIC_CLK,
                .din = (gpio_num_t)BOARD_PIN_MIC_DATA,
                .invert_flags = {.clk_inv = false},
            },
    };
    if(i2s_channel_init_pdm_rx_mode(mic_rx, &cfg) != ESP_OK ||
       i2s_channel_enable(mic_rx) != ESP_OK) {
        FURI_LOG_E(TAG, "PDM RX init failed");
        i2s_del_channel(mic_rx);
        mic_rx = NULL;
        return false;
    }
    FURI_LOG_I(TAG, "PDM mic on (CLK=%d DATA=%d, %lu Hz)", BOARD_PIN_MIC_CLK,
               BOARD_PIN_MIC_DATA, (unsigned long)sample_rate);
    return true;
}

size_t furi_hal_mic_read(int16_t* samples, size_t count, uint32_t timeout_ms) {
    furi_check(mic_is_mine());
    if(!mic_rx || !samples || !count) return 0;
    size_t got = 0;
    if(i2s_channel_read(mic_rx, samples, count * sizeof(int16_t), &got, timeout_ms) != ESP_OK &&
       got == 0)
        return 0;
    return got / sizeof(int16_t);
}

void furi_hal_mic_stop(void) {
    furi_check(mic_is_mine());
    if(!mic_rx) return;
    i2s_channel_disable(mic_rx);
    i2s_del_channel(mic_rx);
    mic_rx = NULL;
    /* Leave the clock pin low like the sleep table expects. */
    gpio_reset_pin((gpio_num_t)BOARD_PIN_MIC_CLK);
    gpio_set_direction((gpio_num_t)BOARD_PIN_MIC_CLK, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)BOARD_PIN_MIC_CLK, 0);
}

#else

void furi_hal_mic_init(void) {
}
bool furi_hal_mic_is_available(void) {
    return false;
}
bool furi_hal_mic_acquire(uint32_t timeout_ms) {
    UNUSED(timeout_ms);
    return false;
}
void furi_hal_mic_release(void) {
}
bool furi_hal_mic_start(uint32_t sample_rate) {
    UNUSED(sample_rate);
    return false;
}
size_t furi_hal_mic_read(int16_t* samples, size_t count, uint32_t timeout_ms) {
    UNUSED(samples);
    UNUSED(count);
    UNUSED(timeout_ms);
    return 0;
}
void furi_hal_mic_stop(void) {
}

#endif
