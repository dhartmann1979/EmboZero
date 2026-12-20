/* PC test of the analog FM path through the CC1101 bit stream and of the gateway logic. */
#include "frn_fm.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979

/* amplitude and phase-free power of frequency f in x (Goertzel-style projection) */
static double amp_at(const int16_t* x, int n, double f, double fs) {
    double c = 0, s = 0;
    for(int i = 0; i < n; i++) {
        c += x[i] * cos(2 * PI * f * i / fs);
        s += x[i] * sin(2 * PI * f * i / fs);
    }
    return 2.0 * sqrt(c * c + s * s) / n / 32768.0;
}

static double rms(const int16_t* x, int n) {
    double e = 0;
    for(int i = 0; i < n; i++) e += (double)x[i] * x[i];
    return sqrt(e / n) / 32768.0;
}

static void test_loopback(void) {
    /* 1 kHz at 0.3 FS through modulator (pre-emphasis, sigma-delta) and demodulator (popcount, de-emphasis) */
    const int n = 8000;
    int16_t* pcm = malloc(n * 2);
    int16_t* out = malloc(n * 2);
    uint32_t* w = malloc(n * 4 * 4);
    for(int i = 0; i < n; i++) pcm[i] = (int16_t)(0.3 * 32767 * sin(2 * PI * 1000 * i / 8000.0));
    FrnFmMod m;
    FrnFmDemod d;
    frn_fm_mod_init(&m, 0, 0);
    frn_fm_demod_init(&d, 0, true);
    frn_fm_mod_run(&m, pcm, n, w);
    const size_t got = frn_fm_demod_run(&d, w, n * 4, out);
    assert(got == (size_t)n);
    const int skip = 1000;
    const double a = amp_at(out + skip, n - skip, 1000, 8000);
    const double r = rms(out + skip, n - skip);
    const double sig = a / sqrt(2), noise = sqrt(r * r - sig * sig > 0 ? r * r - sig * sig : 1e-12);
    const double snr = 20 * log10(sig / noise);
    printf("fm loopback: 1 kHz amp %.3f (in 0.300), SNR %.1f dB\n", a, snr);
    assert(a > 0.2 && a < 0.4);
    assert(snr > 25);
    /* silence is centred (density 0.5): no offset */
    assert(fabs(d.bias) < 0.02);
    free(pcm);
    free(out);
    free(w);
}

static void test_ctcss(void) {
    /* noisy "speech" + 88.5 Hz tone: the detector for 88.5 opens, the one for 91.5 does not, the audio is tone free */
    const int n = 16000;
    int16_t* pcm = malloc(n * 2);
    int16_t* out = malloc(n * 2);
    uint32_t* w = malloc(n * 4 * 4);
    srand(7);
    for(int i = 0; i < n; i++) {
        const double v = 0.15 * sin(2 * PI * 700 * i / 8000.0) + 0.1 * sin(2 * PI * 1300 * i / 8000.0) +
                         0.05 * ((rand() % 2001) - 1000) / 1000.0;
        pcm[i] = (int16_t)(v * 32767);
    }
    FrnFmMod m;
    frn_fm_mod_init(&m, 88.5f, 0);
    frn_fm_mod_run(&m, pcm, n, w);
    FrnFmDemod ok, wrong, none;
    frn_fm_demod_init(&ok, 88.5f, true);
    frn_fm_demod_init(&wrong, 91.5f, true);
    frn_fm_demod_init(&none, 88.5f, true);
    frn_fm_demod_run(&ok, w, n * 4, out);
    frn_fm_demod_run(&wrong, w, n * 4, out);
    const double tone_out = amp_at(out + 4000, n - 4000, 88.5, 8000);
    /* without a tone on air */
    FrnFmMod m0;
    frn_fm_mod_init(&m0, 0, 0);
    frn_fm_mod_run(&m0, pcm, n, w);
    frn_fm_demod_run(&none, w, n * 4, out);
    printf("ctcss: 88.5 ratio %.2f ok=%d, 91.5 ratio %.2f ok=%d, no tone ratio %.2f ok=%d, tone left in audio %.4f\n",
           ok.tone_ratio, ok.tone_ok, wrong.tone_ratio, wrong.tone_ok, none.tone_ratio, none.tone_ok, tone_out);
    assert(ok.tone_ok);
    assert(!wrong.tone_ok);
    assert(!none.tone_ok);
    assert(tone_out < 0.01);
    free(pcm);
    free(out);
    free(w);
}

/* Receiver model: the CC1101 slicer says 1 while the instantaneous frequency (audio * dev + offset + noise) > 0. */
static void slicer(const double* fdev, int n8, double offset, double noise, uint32_t* w) {
    for(int i = 0; i < n8; i++) {
        for(int k = 0; k < 4; k++) {
            uint32_t word = 0;
            for(int b = 0; b < 32; b++) {
                const double t = (k * 32 + b) / 128.0;
                const double f0 = fdev[i], f1 = fdev[i + 1 < n8 ? i + 1 : i];
                double f = f0 + (f1 - f0) * t + offset + noise * (((rand() % 2001) - 1000) / 1000.0);
                word = (word << 1) | (f > 0 ? 1u : 0u);
            }
            w[i * 4 + k] = word;
        }
    }
}

static void test_slicer(void) {
    const int n = 8000;
    double* f = malloc(n * sizeof(double));
    int16_t* out = malloc(n * 2);
    uint32_t* w = malloc(n * 4 * 4);
    srand(3);
    for(int i = 0; i < n; i++) f[i] = 0.6 * sin(2 * PI * 1000 * i / 8000.0); /* deviation in units of the full scale */
    /* weak signal: noise dithers the slicer, audio comes through nearly linear */
    FrnFmDemod d;
    frn_fm_demod_init(&d, 0, false);
    slicer(f, n, 0, 1.0, w);
    frn_fm_demod_run(&d, w, n * 4, out);
    const double a_weak = amp_at(out + 1000, n - 1000, 1000, 8000);
    const double h3_weak = amp_at(out + 1000, n - 1000, 3000, 8000);
    /* strong signal: hard limited, still dominated by the 1 kHz fundamental */
    frn_fm_demod_init(&d, 0, false);
    slicer(f, n, 0, 0.0, w);
    frn_fm_demod_run(&d, w, n * 4, out);
    const double a_strong = amp_at(out + 1000, n - 1000, 1000, 8000);
    /* carrier offset shows up as bias with the right sign */
    FrnFmDemod up, down;
    frn_fm_demod_init(&up, 0, false);
    frn_fm_demod_init(&down, 0, false);
    slicer(f, n, 0.3, 0.3, w);
    frn_fm_demod_run(&up, w, n * 4, out);
    slicer(f, n, -0.3, 0.3, w);
    frn_fm_demod_run(&down, w, n * 4, out);
    printf("slicer: weak 1 kHz %.3f (3 kHz %.3f), strong %.3f, offset +0.3 bias %.3f, -0.3 bias %.3f\n", a_weak,
           h3_weak, a_strong, up.bias, down.bias);
    assert(a_weak > 0.15 && h3_weak < a_weak / 5);
    assert(a_strong > 0.3);
    assert(up.bias > 0.05 && down.bias < -0.05);
    free(f);
    free(out);
    free(w);
}

static void test_channels(void) {
    assert(frn_pmr_channel_hz(1) == 446006250u);
    assert(frn_pmr_channel_hz(16) == 446193750u);
    assert(frn_pmr_hz_channel(446081250u) == 7);
    assert(frn_fm_parse_mhz("446.00625") == 446006250u);
    assert(frn_fm_parse_mhz("446,08125") == 446081250u);
    assert(frn_fm_parse_mhz("x") == 0);
    assert(frn_ctcss_index(88.5f) == 7);
    assert(frn_ctcss_index(89.9f) == -1);
    assert(frn_popcount32(0xFFFFFFFFu) == 32 && frn_popcount32(0x80000001u) == 2);
    printf("pmr channels: ok\n");
}

static void test_gateway(void) {
    FrnGateway g;
    frn_gw_init(&g);
    g.tx_enabled = true;
    uint32_t t = 1000, a;
    /* carrier on PMR: after the attack time FRN TX starts */
    a = frn_gw_step(&g, t, true, false, true);
    assert(!(a & FrnGwFrnTxStart));
    t += 100;
    a = frn_gw_step(&g, t, true, false, true);
    assert(a & FrnGwFrnTxStart);
    /* short drop inside the hang time keeps the over */
    t += 100;
    a = frn_gw_step(&g, t, false, false, true);
    assert(!a && g.frn_tx);
    t += 300;
    a = frn_gw_step(&g, t, false, false, true);
    assert(a & FrnGwFrnTxStop);
    /* FRN audio keys the PMR transmitter; our own carrier must not loop back */
    t += 1000;
    a = frn_gw_step(&g, t, false, true, true);
    assert(a & FrnGwPmrKey);
    t += 200;
    a = frn_gw_step(&g, t, true, true, true);
    assert(!(a & FrnGwFrnTxStart));
    t += 450; /* tail runs out */
    a = frn_gw_step(&g, t, true, false, true);
    assert(a & FrnGwPmrUnkey);
    t += 200; /* lockout */
    a = frn_gw_step(&g, t, true, false, true);
    assert(!(a & FrnGwFrnTxStart));
    t += 600;
    frn_gw_step(&g, t, true, false, true);
    t += 100;
    a = frn_gw_step(&g, t, true, false, true);
    assert(g.frn_tx);
    frn_gw_step(&g, t + 1000, false, false, true);
    /* PMR TX disabled: FRN audio never keys */
    frn_gw_init(&g);
    a = frn_gw_step(&g, 5000, false, true, true);
    assert(!(a & FrnGwPmrKey));
    /* radio timeout */
    frn_gw_init(&g);
    g.tx_enabled = true;
    g.radio_timeout_ms = 1000;
    t = 10000;
    a = frn_gw_step(&g, t, false, true, true);
    assert(a & FrnGwPmrKey);
    for(int i = 0; i < 5; i++) a = frn_gw_step(&g, t += 200, false, true, true);
    assert(!g.pmr_tx);
    /* offline: no FRN TX */
    frn_gw_init(&g);
    frn_gw_step(&g, 100, true, false, false);
    a = frn_gw_step(&g, 300, true, false, false);
    assert(!(a & FrnGwFrnTxStart));
    printf("gateway logic: ok\n");
}

int main(void) {
    test_channels();
    test_loopback();
    test_ctcss();
    test_slicer();
    test_gateway();
    return 0;
}
