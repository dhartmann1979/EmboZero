/* Host test: libgsm WAV49 round trip as FRN uses it (5 x 65-byte pairs = 325 bytes = 1600 samples). */
#include "gsm.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    gsm enc = gsm_create(), dec = gsm_create();
    int one = 1;
    gsm_option(enc, GSM_OPT_WAV49, &one);
    gsm_option(dec, GSM_OPT_WAV49, &one);
    short in[1600 * 4], out[1600 * 4];
    for(int i = 0; i < 1600 * 4; i++)
        in[i] = (short)(8000 * sin(i * 2 * M_PI * 440 / 8000.0) + 3000 * sin(i * 2 * M_PI * 1250 / 8000.0));
    double se = 0, ss = 0;
    for(int p = 0; p < 4; p++) {
        unsigned char pkt[325];
        for(int k = 0; k < 5; k++) {
            gsm_encode(enc, in + p * 1600 + k * 320, pkt + k * 65);
            gsm_encode(enc, in + p * 1600 + k * 320 + 160, pkt + k * 65 + 32);
        }
        for(int k = 0; k < 5; k++) {
            if(gsm_decode(dec, pkt + k * 65, out + p * 1600 + k * 320) < 0) { puts("decode fail"); return 1; }
            if(gsm_decode(dec, pkt + k * 65 + 33, out + p * 1600 + k * 320 + 160) < 0) { puts("decode fail2"); return 1; }
        }
    }
    /* codec delay is a few samples; compare energy-normalised with best lag */
    double best = -1e9; int bl = 0;
    for(int lag = 0; lag < 40; lag++) {
        double c = 0, e = 0;
        for(int i = 1600; i < 6000; i++) { c += in[i] * (double)out[i + lag]; e += (double)out[i + lag] * out[i + lag]; }
        double r = c / sqrt(e + 1);
        if(r > best) { best = r; bl = lag; }
    }
    for(int i = 1600; i < 6000; i++) { double d = in[i] - out[i + bl]; se += d * d; ss += (double)in[i] * in[i]; }
    double snr = 10 * log10(ss / (se + 1));
    printf("gsm wav49: lag %d, SNR %.1f dB\n", bl, snr);
    gsm_destroy(enc); gsm_destroy(dec);
    return snr > 5 ? 0 : 1;
}
