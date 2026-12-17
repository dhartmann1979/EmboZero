#include "rf_spectrum.h"

#include <math.h>

#define FFT_PI 3.14159265358979f

/* Iterative radix-2 decimation-in-time FFT (forward, unscaled). */
void rf_fft(float* re, float* im, uint16_t n) {
    /* bit reversal */
    for(uint16_t i = 1, j = 0; i < n; i++) {
        uint16_t bit = n >> 1;
        for(; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if(i < j) {
            float t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for(uint16_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * FFT_PI / (float)len;
        const float wr0 = cosf(ang);
        const float wi0 = sinf(ang);
        const uint16_t half = len >> 1;
        for(uint16_t i = 0; i < n; i += len) {
            float wr = 1.0f, wi = 0.0f;
            for(uint16_t k = 0; k < half; k++) {
                const uint16_t a = i + k, b = a + half;
                const float xr = re[b] * wr - im[b] * wi;
                const float xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] += xr;
                im[a] += xi;
                const float t = wr * wr0 - wi * wi0;
                wi = wr * wi0 + wi * wr0;
                wr = t;
            }
        }
    }
}
