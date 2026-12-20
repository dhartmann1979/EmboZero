/* Host test: resampler, microphone chain, beep. */
#include "../frn_dsp.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    int fails = 0;
#define CHECK(x) do { if(!(x)) { printf("FAIL %s\n", #x); fails++; } } while(0)
    /* 1600 samples @8k -> 8820 @44.1k */
    int16_t in[1600]; for(int i = 0; i < 1600; i++) in[i] = (int16_t)(10000 * sin(2 * M_PI * 1000 * i / 8000.0));
    int16_t out[9000]; FrnUpsampler u = {0}; size_t total = 0;
    for(int r = 0; r < 10; r++) total += frn_up_run(&u, in, 1600, out, 9000, 1.0f);
    printf("upsample 10 x 1600 -> %zu (expect ~88200)\n", total);
    CHECK(total >= 88190 && total <= 88210);
    /* tone survives: count zero crossings of last block (1 kHz over 8820 samples = 200 ms -> ~400 crossings) */
    size_t n = frn_up_run(&u, in, 1600, out, 9000, 1.0f); int zc = 0;
    for(size_t i = 1; i < n; i++) if((out[i - 1] < 0) != (out[i] < 0)) zc++;
    printf("1 kHz after upsampling: %d crossings\n", zc); CHECK(zc > 380 && zc < 420);
    /* mic chain: 1 kHz passes, 6 kHz is filtered */
    FrnMicChain m; frn_mic_init(&m, 0, false);
    int16_t mic[320], o8[160]; double e1 = 0, e6 = 0;
    for(int b = 0; b < 20; b++) { for(int i = 0; i < 320; i++) mic[i] = (int16_t)(8000 * sin(2 * M_PI * 1000 * (b * 320 + i) / 16000.0)); frn_mic_run(&m, mic, 320, o8); if(b > 2) for(int i = 0; i < 160; i++) e1 += o8[i] * (double)o8[i]; }
    frn_mic_init(&m, 0, false);
    for(int b = 0; b < 20; b++) { for(int i = 0; i < 320; i++) mic[i] = (int16_t)(8000 * sin(2 * M_PI * 6000 * (b * 320 + i) / 16000.0)); frn_mic_run(&m, mic, 320, o8); if(b > 2) for(int i = 0; i < 160; i++) e6 += o8[i] * (double)o8[i]; }
    double att = 10 * log10(e1 / (e6 + 1));
    printf("decimator: 6 kHz %.1f dB below 1 kHz\n", att); CHECK(att > 35);
    /* AGC lifts a quiet mic */
    frn_mic_init(&m, 0, true);
    for(int b = 0; b < 400; b++) { for(int i = 0; i < 320; i++) mic[i] = (int16_t)(800 * sin(2 * M_PI * 500 * (b * 320 + i) / 16000.0)); frn_mic_run(&m, mic, 320, o8); }
    printf("agc gain after 8 s quiet speech: %.1f dB, out peak %.2f\n", 20 * log10(m.agc_gain), m.peak); CHECK(m.agc_gain > 3);
    int16_t bp[800]; frn_beep_8k(bp, 800, 1000, 0.3f); CHECK(fabs(frn_level_db(bp, 800) + 10.5) < 1.0);
    printf(fails ? "audio: %d FAILED\n" : "audio: ok\n", fails);
    return fails != 0;
}
