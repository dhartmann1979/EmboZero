/* FRN for Embo Zero: analog FM via the CC1101 bit stream and the gateway logic (see frn_fm.h). */
#include "frn_fm.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FM_PI 3.14159265358979f

const float frn_ctcss_tones[] = {
    67.0f,  71.9f,  74.4f,  77.0f,  79.7f,  82.5f,  85.4f,  88.5f,  91.5f,  94.8f,
    97.4f,  100.0f, 103.5f, 107.2f, 110.9f, 114.8f, 118.8f, 123.0f, 127.3f, 131.8f,
    136.5f, 141.3f, 146.2f, 151.4f, 156.7f, 162.2f, 167.9f, 173.8f, 179.9f, 186.2f,
    192.8f, 203.5f, 210.7f, 218.1f, 225.7f, 233.6f, 241.8f, 250.3f,
};
const int frn_ctcss_count = (int)(sizeof(frn_ctcss_tones) / sizeof(frn_ctcss_tones[0]));

uint32_t frn_pmr_channel_hz(int ch) {
    if(ch < 1 || ch > FRN_PMR_CHANNELS) return 0;
    return FRN_PMR_BASE_HZ + (uint32_t)(ch - 1) * FRN_PMR_STEP_HZ;
}

int frn_pmr_hz_channel(uint32_t hz) {
    for(int ch = 1; ch <= FRN_PMR_CHANNELS; ch++) {
        const uint32_t f = frn_pmr_channel_hz(ch);
        if(hz + 100 >= f && hz <= f + 100) return ch;
    }
    return 0;
}

uint32_t frn_fm_parse_mhz(const char* s) {
    if(!s) return 0;
    while(*s == ' ') s++;
    uint32_t mhz = 0;
    int digits = 0;
    while(*s >= '0' && *s <= '9' && digits < 4) {
        mhz = mhz * 10u + (uint32_t)(*s++ - '0');
        digits++;
    }
    if(!digits) return 0;
    uint32_t frac = 0, scale = 1000000u;
    if(*s == '.' || *s == ',') {
        s++;
        while(*s >= '0' && *s <= '9') {
            if(scale > 1) {
                scale /= 10u;
                frac += (uint32_t)(*s - '0') * scale;
            }
            s++;
        }
    }
    if(mhz < 100 || mhz > 999) return 0;
    return mhz * 1000000u + frac;
}

int frn_ctcss_index(float hz) {
    int best = -1;
    float bd = 1.01f;
    for(int i = 0; i < frn_ctcss_count; i++) {
        float d = frn_ctcss_tones[i] - hz;
        if(d < 0) d = -d;
        if(d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* ------------------------------------------------------------------ filters */

static void bq_highpass(FrnBiquad* f, float fc, float fs, float q) {
    const float w = 2.f * FM_PI * fc / fs, c = cosf(w), al = sinf(w) / (2.f * q), a0 = 1.f + al;
    f->b0 = (1.f + c) / 2.f / a0;
    f->b1 = -(1.f + c) / a0;
    f->b2 = (1.f + c) / 2.f / a0;
    f->a1 = -2.f * c / a0;
    f->a2 = (1.f - al) / a0;
    f->z1 = f->z2 = 0;
}

static void bq_lowpass(FrnBiquad* f, float fc, float fs, float q) {
    const float w = 2.f * FM_PI * fc / fs, c = cosf(w), al = sinf(w) / (2.f * q), a0 = 1.f + al;
    f->b0 = (1.f - c) / 2.f / a0;
    f->b1 = (1.f - c) / a0;
    f->b2 = (1.f - c) / 2.f / a0;
    f->a1 = -2.f * c / a0;
    f->a2 = (1.f - al) / a0;
    f->z1 = f->z2 = 0;
}

static inline float bq_run(FrnBiquad* f, float x) {
    const float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

/* 31-tap Blackman low-pass, fc 3.4 kHz at 32 kHz (built once). */
static float fir[FRN_FM_TAPS];
static bool fir_ready;

static void fir_build(void) {
    if(fir_ready) return;
    const float fc = 3400.f / 32000.f;
    const int m = FRN_FM_TAPS - 1;
    float sum = 0;
    for(int i = 0; i <= m; i++) {
        const float n = (float)i - m / 2.f;
        const float s = n == 0 ? 2.f * fc : sinf(2.f * FM_PI * fc * n) / (FM_PI * n);
        const float w = 0.42f - 0.5f * cosf(2.f * FM_PI * i / m) + 0.08f * cosf(4.f * FM_PI * i / m);
        fir[i] = s * w;
        sum += fir[i];
    }
    for(int i = 0; i <= m; i++) fir[i] /= sum;
    fir_ready = true;
}

/* ------------------------------------------------------------------ RX */

#define TONE_N 4000 /* 0.5 s at 8 kHz: 2 Hz resolution, enough to tell neighbouring CTCSS tones apart */

void frn_fm_demod_init(FrnFmDemod* d, float tone_hz, bool deemph) {
    memset(d, 0, sizeof(*d));
    fir_build();
    bq_highpass(&d->hp1, 300.f, 8000.f, 0.5412f); /* 4th-order Butterworth: Q 0.5412 + 1.3066 */
    bq_highpass(&d->hp2, 300.f, 8000.f, 1.3066f);
    d->deemph_on = deemph;
    d->gain = 1.f;
    d->tone_hz = tone_hz;
    if(tone_hz > 0) {
        d->g_coef = 2.f * cosf(2.f * FM_PI * tone_hz / 8000.f);
        d->g_n[1] = TONE_N / 2; /* staggered: a result every 0.25 s */
        bq_lowpass(&d->lp_tone, 280.f, 8000.f, 0.7071f);
    }
}

static void tone_feed(FrnFmDemod* d, float x) {
    const float lf = bq_run(&d->lp_tone, x);
    for(int k = 0; k < 2; k++) {
        const float s = lf + d->g_coef * d->g_s1[k] - d->g_s2[k];
        d->g_s2[k] = d->g_s1[k];
        d->g_s1[k] = s;
        d->g_energy[k] += lf * lf;
        if(++d->g_n[k] >= TONE_N) {
            const float p = d->g_s1[k] * d->g_s1[k] + d->g_s2[k] * d->g_s2[k] -
                            d->g_coef * d->g_s1[k] * d->g_s2[k];
            /* Goertzel power of a sine with amplitude A over N samples = (A N / 2)^2, its energy = A^2 N / 2 */
            const float e = d->g_energy[k];
            const float ratio = e > 1e-9f ? (2.f * p / (float)TONE_N) / e : 0.f;
            d->tone_ratio = ratio > 1.f ? 1.f : ratio;
            d->tone_ok = d->tone_ratio > 0.35f && e / (float)TONE_N > 1e-5f;
            d->g_s1[k] = d->g_s2[k] = d->g_energy[k] = 0;
            d->g_n[k] = 0;
        }
    }
}

size_t frn_fm_demod_run(FrnFmDemod* d, const uint32_t* words, size_t n_words, int16_t* out) {
    size_t o = 0;
    float peak = d->peak * 0.98f;
    for(size_t i = 0; i + FRN_FM_WORDS_PER_SAMPLE <= n_words; i += FRN_FM_WORDS_PER_SAMPLE) {
        for(int k = 0; k < FRN_FM_WORDS_PER_SAMPLE; k++) {
            d->hist[d->pos] = (float)(frn_popcount32(words[i + k]) - 16) * (1.f / 16.f);
            d->pos = (d->pos + 1) % FRN_FM_TAPS;
        }
        float acc = 0;
        int p = d->pos; /* oldest sample */
        for(int t = 0; t < FRN_FM_TAPS; t++) {
            acc += fir[t] * d->hist[p];
            if(++p == FRN_FM_TAPS) p = 0;
        }
        /* carrier offset: slow mean of the density (time constant ~1 s) */
        d->bias += (acc - d->bias) * (1.f / 8000.f);
        if(d->tone_hz > 0) tone_feed(d, acc);
        float x = acc;
        if(d->deemph_on) {
            /* 6 dB/octave de-emphasis (pole at 300 Hz), 0 dB at 1 kHz */
            d->deemph += (x - d->deemph) * 0.2096f;
            x = d->deemph * 3.40f;
        }
        x = bq_run(&d->hp2, bq_run(&d->hp1, x)) * d->gain;
        const float ax = x < 0 ? -x : x;
        if(ax > peak) peak = ax;
        if(x > 0.999f) x = 0.999f;
        if(x < -0.999f) x = -0.999f;
        out[o++] = (int16_t)(x * 32767.f);
    }
    d->peak = peak;
    return o;
}

/* ------------------------------------------------------------------ TX */

void frn_fm_mod_init(FrnFmMod* m, float tone_hz, float gain_db) {
    memset(m, 0, sizeof(*m));
    bq_highpass(&m->hp1, 300.f, 8000.f, 0.7071f);
    m->gain = (float)pow(10.0, gain_db / 20.0);
    m->limit = 0.82f;
    if(tone_hz > 0) {
        m->tone_step = 2.f * FM_PI * tone_hz / 32000.f;
        m->tone_amp = 0.13f; /* ~ 340 Hz of 2.6 kHz deviation */
    }
}

static inline uint32_t sdm_word(FrnFmMod* m, float x) {
    uint32_t w = 0;
    for(int b = 0; b < 32; b++) {
        /* 2nd-order sigma-delta, output +-1 */
        const float y = m->i2 >= 0 ? 1.f : -1.f;
        m->i1 += x - y;
        m->i2 += m->i1 - y;
        if(m->i1 > 4.f) m->i1 = 4.f;
        if(m->i1 < -4.f) m->i1 = -4.f;
        if(m->i2 > 8.f) m->i2 = 8.f;
        if(m->i2 < -8.f) m->i2 = -8.f;
        w = (w << 1) | (y > 0 ? 1u : 0u);
    }
    return w;
}

void frn_fm_mod_run(FrnFmMod* m, const int16_t* pcm, size_t n, uint32_t* words) {
    float peak = m->peak * 0.98f;
    for(size_t i = 0; i < n; i++) {
        float x = pcm ? (float)pcm[i] * (1.f / 32768.f) * m->gain : 0.f;
        x = bq_run(&m->hp1, x);
        /* pre-emphasis +6 dB/octave from 300 Hz, normalised to 0 dB at 1 kHz */
        const float e = (x - 0.79f * m->pre_x1) * 1.40f;
        m->pre_x1 = x;
        x = e;
        /* soft limiter keeps the deviation inside the channel */
        const float lim = m->limit;
        if(x > lim * 0.7f) x = lim * 0.7f + (x - lim * 0.7f) / (1.f + (x - lim * 0.7f) * 3.33f);
        if(x < -lim * 0.7f) x = -lim * 0.7f + (x + lim * 0.7f) / (1.f - (x + lim * 0.7f) * 3.33f);
        if(x > lim) x = lim;
        if(x < -lim) x = -lim;
        const float ax = x < 0 ? -x : x;
        if(ax > peak) peak = ax;
        /* 8 -> 32 kHz, linear; CTCSS added at 32 kHz */
        for(int k = 0; k < FRN_FM_WORDS_PER_SAMPLE; k++) {
            float v = m->last + (x - m->last) * (float)(k + 1) / (float)FRN_FM_WORDS_PER_SAMPLE;
            if(m->tone_amp > 0) {
                v += m->tone_amp * sinf(m->tone_phase);
                m->tone_phase += m->tone_step;
                if(m->tone_phase > 2.f * FM_PI) m->tone_phase -= 2.f * FM_PI;
            }
            words[i * FRN_FM_WORDS_PER_SAMPLE + k] = sdm_word(m, v);
        }
        m->last = x;
    }
    m->peak = peak;
}

/* ------------------------------------------------------------------ gateway logic */

void frn_gw_init(FrnGateway* g) {
    memset(g, 0, sizeof(*g));
    g->attack_ms = 80;
    g->sql_hang_ms = 250;
    g->tail_ms = 400;
    g->lockout_ms = 600;
    g->radio_timeout_ms = 300000;
    g->frn_timeout_ms = 180000;
}

uint32_t frn_gw_step(FrnGateway* g, uint32_t now, bool raw_cos, bool frn_audio, bool frn_online) {
    uint32_t act = FrnGwNone;

    /* FRN -> PMR: key on audio, unkey after the tail or the radio timeout */
    if(frn_audio) g->last_frn_audio = now;
    const bool want_pmr = g->tx_enabled && !g->frn_tx && g->last_frn_audio &&
                          now - g->last_frn_audio < g->tail_ms && !g->timeout_pmr;
    if(want_pmr && !g->pmr_tx) {
        g->pmr_tx = true;
        g->pmr_tx_since = now;
        act |= FrnGwPmrKey;
    } else if(g->pmr_tx) {
        if(now - g->pmr_tx_since >= g->radio_timeout_ms) g->timeout_pmr = true;
        if(!want_pmr || g->timeout_pmr) {
            g->pmr_tx = false;
            g->pmr_tx_end = now;
            act |= FrnGwPmrUnkey;
        }
    }
    /* a new over may key again after the timeout */
    if(g->timeout_pmr && g->last_frn_audio && now - g->last_frn_audio >= g->tail_ms) g->timeout_pmr = false;

    /* PMR -> FRN: debounced squelch, ignored while (and shortly after) we transmit ourselves */
    const bool locked = g->pmr_tx || (g->pmr_tx_end && now - g->pmr_tx_end < g->lockout_ms);
    if(raw_cos != g->raw) {
        g->raw = raw_cos;
        g->raw_since = now;
    }
    const bool rx_busy = g->last_frn_audio && now - g->last_frn_audio < g->tail_ms; /* FRN has the floor */
    bool cos;
    if(locked)
        cos = false;
    else if(g->raw)
        cos = g->cos || now - g->raw_since >= g->attack_ms;
    else
        cos = g->cos && now - g->raw_since < g->sql_hang_ms;
    if(cos && !g->cos) g->cos_since = now;
    g->cos = cos;

    const bool want_frn = cos && frn_online && !rx_busy && !g->timeout_frn;
    if(want_frn && !g->frn_tx) {
        g->frn_tx = true;
        g->frn_tx_since = now;
        act |= FrnGwFrnTxStart;
    } else if(g->frn_tx) {
        if(now - g->frn_tx_since >= g->frn_timeout_ms) g->timeout_frn = true;
        if(!cos || !frn_online || g->timeout_frn) {
            g->frn_tx = false;
            act |= FrnGwFrnTxStop;
        }
    }
    if(g->timeout_frn && !cos) g->timeout_frn = false;
    return act;
}
