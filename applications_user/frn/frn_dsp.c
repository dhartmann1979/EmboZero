/* FRN for Embo Zero: audio signal processing, see frn_dsp.h. */
#include "frn_dsp.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline int16_t soft_clip(float v) {
    /* linear up to 0.8 FS, then a gentle knee into full scale */
    const float a = v < 0 ? -v : v;
    if(a > 26214.f) {
        const float over = (a - 26214.f) / 6553.f;
        float y = 26214.f + 6553.f * (over / (1.f + over));
        if(y > 32767.f) y = 32767.f;
        return (int16_t)(v < 0 ? -y : y);
    }
    return (int16_t)v;
}

size_t frn_up_run(FrnUpsampler* u, const int16_t* in, size_t n, int16_t* out, size_t cap, float gain) {
    size_t k = 0, i = 0;
    while(i < n && k < cap) {
        /* output sample between prev (phase 0) and in[i] (phase 44100) */
        const float f = (float)u->phase / (float)FRN_OUT_RATE;
        const float v = (float)u->prev + ((float)in[i] - (float)u->prev) * f;
        out[k++] = soft_clip(v * gain);
        u->phase += 8000;
        while(u->phase >= FRN_OUT_RATE && i < n) {
            u->phase -= FRN_OUT_RATE;
            u->prev = in[i++];
        }
    }
    return k;
}

/* Windowed-sinc low-pass, cut-off 3.5 kHz at 16 kHz (Blackman). */
static float dec_coef[FRN_DEC_TAPS];
static bool dec_ready;

static void dec_init(void) {
    if(dec_ready) return;
    const float fc = 3500.f / FRN_MIC_RATE;
    float sum = 0;
    const int mid = FRN_DEC_TAPS / 2;
    for(int i = 0; i < FRN_DEC_TAPS; i++) {
        const int k = i - mid;
        const float sinc = k == 0 ? 2.f * fc : sinf(2.f * (float)M_PI * fc * k) / ((float)M_PI * k);
        const float w = 0.42f - 0.5f * cosf(2.f * (float)M_PI * i / (FRN_DEC_TAPS - 1)) +
                        0.08f * cosf(4.f * (float)M_PI * i / (FRN_DEC_TAPS - 1));
        dec_coef[i] = sinc * w;
        sum += dec_coef[i];
    }
    for(int i = 0; i < FRN_DEC_TAPS; i++) dec_coef[i] /= sum;
    dec_ready = true;
}

void frn_mic_set(FrnMicChain* m, float gain_db, bool agc) {
    m->gain = (float)pow(10.0, gain_db / 20.0);
    m->agc = agc;
}

void frn_mic_init(FrnMicChain* m, float gain_db, bool agc) {
    memset(m, 0, sizeof(*m));
    dec_init();
    m->agc_gain = 1.f;
    frn_mic_set(m, gain_db, agc);
}

size_t frn_mic_run(FrnMicChain* m, const int16_t* in, size_t n, int16_t* out) {
    size_t k = 0;
    float peak = 0;
    for(size_t i = 0; i < n; i++) {
        /* DC blocker, ~80 Hz */
        const float x = (float)in[i];
        const float y = x - m->dc_x + 0.969f * m->dc_y;
        m->dc_x = x;
        m->dc_y = y;
        m->hist[m->hist_pos] = y;
        m->hist_pos = (uint8_t)((m->hist_pos + 1) % FRN_DEC_TAPS);
        if(i & 1) continue;
        float acc = 0;
        uint8_t p = m->hist_pos;
        for(int t = 0; t < FRN_DEC_TAPS; t++) {
            acc += m->hist[p] * dec_coef[t];
            p = (uint8_t)((p + 1) % FRN_DEC_TAPS);
        }
        float v = acc * m->gain;
        if(m->agc) {
            /* aim speech peaks at about -6 dBFS: fast down, slow up, at most +24 dB */
            const float a = (v < 0 ? -v : v) * m->agc_gain;
            if(a > 16000.f)
                m->agc_gain *= 0.995f;
            else if(a < 4000.f && m->agc_gain < 16.f)
                m->agc_gain *= 1.0004f;
            v *= m->agc_gain;
        }
        const float av = v < 0 ? -v : v;
        if(av > peak) peak = av;
        out[k++] = soft_clip(v);
    }
    m->peak = peak > 32767.f ? 1.f : peak / 32767.f;
    return k;
}

void frn_beep_8k(int16_t* out, size_t n, float freq, float amp) {
    const size_t fade = 40; /* 5 ms */
    for(size_t i = 0; i < n; i++) {
        float e = 1.f;
        if(i < fade) e = (float)i / fade;
        if(n - i < fade) e = (float)(n - i) / fade;
        out[i] = (int16_t)(sinf(2.f * (float)M_PI * freq * i / 8000.f) * amp * 32767.f * e);
    }
}

float frn_level_db(const int16_t* s, size_t n) {
    int peak = 0;
    for(size_t i = 0; i < n; i++) {
        const int a = s[i] < 0 ? -s[i] : s[i];
        if(a > peak) peak = a;
    }
    if(peak < 1) return -90.f;
    return 20.f * log10f((float)peak / 32767.f);
}
