/* 2.4 GHz with the ESP32-S3's own radio.
 *
 * ESP32-SDR: raw I/Q bursts from the Wi-Fi receiver (firmware esp_sdr, the
 * capture method of ESP-SDR by ESPARGOS, GPL-3.0). Per Wi-Fi channel centre
 * one 40 MS/s burst of 4096 samples -> 4 Hann-windowed 1024-point FFTs,
 * averaged. Each channel contributes its centre +-2.5 MHz, so 13 bursts
 * stitch 2400..2484 MHz at 1 MHz per column. dBFS, hardware AGC (levels of
 * different channels are only roughly comparable).
 *
 * Combined: the same SDR trace plus the nRF24 occupancy as an overlay.
 *
 * Wi-Fi: access points per channel from a passive Wi-Fi scan, drawn as
 * 20 MHz channel shapes at their RSSI. */
#include "rf_spectrum.h"

#include <esp_sdr/esp_sdr.h>
#include <wifi/wlan_hal.h>
#include <esp_wifi.h>
#include <math.h>
#include <string.h>

#define SDR_N       1024
#define SDR_FFTS    4
#define SDR_SAMPLES (SDR_N * SDR_FFTS)
#define SDR_FIRST   2412
#define SDR_LAST    2472
#define SDR_STEP    5
#define SDR_PI      3.14159265358979f

/* from src_nrf24.c */
bool rf_nrf24_begin(char* err, size_t err_len);
void rf_nrf24_end(void);
void rf_nrf24_measure(float* avg, uint8_t* out, volatile bool* run);

typedef struct {
    int8_t iq[2 * SDR_SAMPLES];
    float re[SDR_N];
    float im[SDR_N];
    float pwr[SDR_N];
    float hann[SDR_N];
    /* combined view */
    bool nrf_ok;
    float nrf_avg[126];
} SdrCtx;

static bool sdr_begin(RfSpectrumApp* app, char* err, size_t err_len) {
    switch(esp_sdr_get_state()) {
    case EspSdrStateUnsupported:
        snprintf(err, err_len, "SDR: Chip ohne Support");
        return false;
    case EspSdrStateNeedsReboot:
        snprintf(err, err_len, "SDR: Neustart noetig");
        return false;
    default:
        break;
    }
    SdrCtx* ctx = malloc(sizeof(SdrCtx));
    if(!ctx) {
        snprintf(err, err_len, "Kein Speicher");
        return false;
    }
    memset(ctx, 0, sizeof(SdrCtx));
    for(int i = 0; i < SDR_N; i++) {
        ctx->hann[i] = 0.5f - 0.5f * cosf(2.0f * SDR_PI * (float)i / (float)SDR_N);
    }
    app->source_ctx = ctx;
    if(!esp_sdr_start()) {
        snprintf(err, err_len, "Funk belegt (WLAN-App?)");
        free(ctx);
        app->source_ctx = NULL;
        return false;
    }
    return true;
}

/* libm rounding helpers are not exported to apps */
static int ceil_i(float v) {
    const int i = (int)v;
    return v > (float)i ? i + 1 : i;
}

static int floor_i(float v) {
    const int i = (int)v;
    return v < (float)i ? i - 1 : i;
}

/* Strongest FFT bin (39 kHz) inside column x (1 MHz), in dBFS: a peak
 * detector, so narrow carriers stay visible at 1 MHz per pixel. */
static float sdr_column(const SdrCtx* ctx, uint16_t fc, int x) {
    /* 0 dBFS = full-scale complex tone (amplitude 127) through the Hann window */
    const float ref = (float)SDR_FFTS * (127.0f * SDR_N * 0.5f) * (127.0f * SDR_N * 0.5f);
    const float bin_hz = 40000000.0f / SDR_N;
    /* column x covers [2400 + x, 2401 + x) MHz */
    const float lo = ((float)(2400 + x) - fc) * 1e6f;
    const int k0 = ceil_i(lo / bin_hz);
    const int k1 = floor_i((lo + 1e6f) / bin_hz);
    float best = -1.0f;
    for(int k = k0; k <= k1; k++) {
        if(k >= -2 && k <= 2) continue; /* residual DC */
        if(k < -SDR_N / 2 || k >= SDR_N / 2) continue;
        const float p = ctx->pwr[k < 0 ? k + SDR_N : k];
        if(p > best) best = p;
    }
    return best >= 0.0f ? 10.0f * log10f(best / ref + 1e-12f) : SPEC_NONE;
}

/* Capture at LO `fc` and fill the columns x_from..x_to. The LO's own column
 * is left to the neighbouring channels (DC removal would hide a carrier
 * there); this capture fills theirs instead (5 MHz below and above). */
static bool sdr_channel(SdrCtx* ctx, uint16_t fc, int x_from, int x_to, float* level, uint8_t* gain) {
    if(!esp_sdr_capture(EspSdrRate40M, ctx->iq, SDR_SAMPLES, gain)) return false;

    /* DC (LO leakage) removal */
    int32_t si = 0, sq = 0;
    for(int j = 0; j < SDR_SAMPLES; j++) {
        si += ctx->iq[2 * j];
        sq += ctx->iq[2 * j + 1];
    }
    const float mi = (float)si / SDR_SAMPLES, mq = (float)sq / SDR_SAMPLES;

    memset(ctx->pwr, 0, sizeof(ctx->pwr));
    for(int f = 0; f < SDR_FFTS; f++) {
        const int8_t* s = &ctx->iq[2 * SDR_N * f];
        for(int j = 0; j < SDR_N; j++) {
            ctx->re[j] = ((float)s[2 * j] - mi) * ctx->hann[j];
            /* I + jQ = LO - RF on this receiver (ESP-SDR): conjugate so
             * that RF above the LO lands on positive FFT bins. */
            ctx->im[j] = (mq - (float)s[2 * j + 1]) * ctx->hann[j];
        }
        rf_fft(ctx->re, ctx->im, SDR_N);
        for(int k = 0; k < SDR_N; k++) ctx->pwr[k] += ctx->re[k] * ctx->re[k] + ctx->im[k] * ctx->im[k];
    }

    const int lo_x = (int)fc - 2400;
    for(int x = x_from; x <= x_to; x++) {
        if(x != lo_x) level[x] = sdr_column(ctx, fc, x);
    }
    if(fc > SDR_FIRST) level[lo_x - SDR_STEP] = sdr_column(ctx, fc, lo_x - SDR_STEP);
    if(fc < SDR_LAST) level[lo_x + SDR_STEP] = sdr_column(ctx, fc, lo_x + SDR_STEP);
    return true;
}

/* Full 2400..2484 MHz trace; returns false on capture error. */
static bool sdr_sweep_all(RfSpectrumApp* app, SdrCtx* ctx, float* level, char* info) {
    for(int x = 0; x < SPEC_SRC_W; x++) level[x] = SPEC_NONE;
    unsigned gmin = 255, gmax = 0;
    for(uint16_t fc = SDR_FIRST; fc <= SDR_LAST && app->worker_run; fc += SDR_STEP) {
        const uint16_t tuned = esp_sdr_tune(fc);
        if(!tuned) return false;
        furi_delay_ms(2); /* PLL + AGC */
        int x_from = (int)tuned - 2400 - 2;
        int x_to = (int)tuned - 2400 + 2;
        if(tuned == SDR_FIRST) x_from = 0; /* 2400.. */
        if(tuned == SDR_LAST) x_to = 2484 - 2400 - 1; /* ..2484 */
        uint8_t gain = 0;
        if(!sdr_channel(ctx, tuned, x_from, x_to, level, &gain)) return false;
        if(gain < gmin) gmin = gain;
        if(gain > gmax) gmax = gain;
        furi_thread_yield();
    }
    snprintf(info, 16, "G%u-%u", gmin, gmax);
    return true;
}

static void sdr_window(SpecWindow* win, const char* title) {
    win->f_start_khz = 2400000;
    win->f_step_hz = 1000000;
    win->db_min = -80.0f;
    win->db_max = 0.0f;
    win->unit = "dBFS";
    snprintf(win->title, sizeof(win->title), "%s", title);
}

static bool espsdr_start(RfSpectrumApp* app, char* err, size_t err_len) {
    return sdr_begin(app, err, err_len);
}

static bool espsdr_sweep(
    RfSpectrumApp* app,
    float* level,
    uint8_t* overlay,
    SpecWindow* win,
    char* info) {
    UNUSED(overlay);
    sdr_window(win, "ESP32-SDR");
    return sdr_sweep_all(app, app->source_ctx, level, info);
}

static void espsdr_stop(RfSpectrumApp* app) {
    if(!app->source_ctx) return;
    esp_sdr_stop();
    free(app->source_ctx);
    app->source_ctx = NULL;
}

const SourceDriver source_espsdr = {
    .name = "2.4 GHz (ESP32-SDR)",
    .start = espsdr_start,
    .sweep = espsdr_sweep,
    .stop = espsdr_stop,
};

static bool combined_start(RfSpectrumApp* app, char* err, size_t err_len) {
    if(!sdr_begin(app, err, err_len)) return false;
    SdrCtx* ctx = app->source_ctx;
    char nrf_err[24];
    ctx->nrf_ok = rf_nrf24_begin(nrf_err, sizeof(nrf_err));
    return true;
}

static bool combined_sweep(
    RfSpectrumApp* app,
    float* level,
    uint8_t* overlay,
    SpecWindow* win,
    char* info) {
    SdrCtx* ctx = app->source_ctx;
    sdr_window(win, ctx->nrf_ok ? "SDR + nRF24" : "SDR (kein nRF24)");
    if(!sdr_sweep_all(app, ctx, level, info)) return false;
    if(ctx->nrf_ok) {
        rf_nrf24_measure(ctx->nrf_avg, overlay, &app->worker_run);
    } else {
        memset(overlay, 0, SPEC_SRC_W);
    }
    return true;
}

static void combined_stop(RfSpectrumApp* app) {
    SdrCtx* ctx = app->source_ctx;
    if(!ctx) return;
    if(ctx->nrf_ok) rf_nrf24_end();
    espsdr_stop(app);
}

const SourceDriver source_combined24 = {
    .name = "2.4 GHz kombiniert",
    .start = combined_start,
    .sweep = combined_sweep,
    .stop = combined_stop,
};

/* ---- Wi-Fi channel view ---- */

#define WIFI_MAX_AP 40

typedef struct {
    wifi_ap_record_t records[WIFI_MAX_AP];
    uint16_t count;
    esp_err_t error;
} WifiCtx;

static void wifi_scan_fn(void* arg) {
    WifiCtx* ctx = arg;
    wifi_scan_config_t config = {
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_PASSIVE,
        .scan_time = {.passive = 120},
    };
    ctx->count = 0;
    ctx->error = esp_wifi_scan_start(&config, true);
    if(ctx->error != ESP_OK) return;
    uint16_t n = WIFI_MAX_AP;
    ctx->error = esp_wifi_scan_get_ap_records(&n, ctx->records);
    if(ctx->error == ESP_OK) ctx->count = n;
    esp_wifi_clear_ap_list();
}

static bool wifi_start(RfSpectrumApp* app, char* err, size_t err_len) {
    WifiCtx* ctx = calloc(1, sizeof(WifiCtx));
    if(!ctx) {
        snprintf(err, err_len, "Kein Speicher");
        return false;
    }
    if(!wlan_hal_survey_begin(true)) {
        snprintf(err, err_len, "Funk belegt (WLAN-App?)");
        free(ctx);
        return false;
    }
    app->source_ctx = ctx;
    return true;
}

static bool wifi_sweep(
    RfSpectrumApp* app,
    float* level,
    uint8_t* overlay,
    SpecWindow* win,
    char* info) {
    UNUSED(overlay);
    WifiCtx* ctx = app->source_ctx;
    if(!wlan_hal_survey_run(wifi_scan_fn, ctx) || ctx->error != ESP_OK) return false;

    for(int x = 0; x < SPEC_SRC_W; x++) level[x] = x < 84 ? -100.0f : SPEC_NONE;
    for(uint16_t i = 0; i < ctx->count; i++) {
        const wifi_ap_record_t* ap = &ctx->records[i];
        if(ap->primary < 1 || ap->primary > 14) continue;
        const int fc = ap->primary == 14 ? 2484 : 2407 + 5 * ap->primary;
        for(int x = 0; x < 84; x++) {
            int df = 2400 + x - fc;
            if(df < 0) df = -df;
            if(df > 11) continue;
            /* flat top +-8 MHz, steep skirts: a 20 MHz channel */
            const float v = (float)ap->rssi - (df > 8 ? (float)(df - 8) * 8.0f : 0.0f);
            if(v > level[x]) level[x] = v;
        }
    }
    win->f_start_khz = 2400000;
    win->f_step_hz = 1000000;
    win->db_min = -100.0f;
    win->db_max = -20.0f;
    win->unit = "dBm";
    snprintf(win->title, sizeof(win->title), "WLAN-Kanaele");
    snprintf(info, 16, "%u APs", (unsigned)ctx->count);
    return true;
}

static void wifi_stop(RfSpectrumApp* app) {
    if(!app->source_ctx) return;
    wlan_hal_survey_end();
    free(app->source_ctx);
    app->source_ctx = NULL;
}

const SourceDriver source_wifi = {
    .name = "WLAN-Kanaele (ESP32)",
    .start = wifi_start,
    .sweep = wifi_sweep,
    .stop = wifi_stop,
};
