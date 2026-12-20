/* FRN for Embo Zero: audio signal processing (no OS calls, tested on the PC). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRN_OUT_RATE 44100 /* speaker HAL rate */
#define FRN_MIC_RATE 16000

/* 8 kHz -> 44.1 kHz, linear interpolation with gain and soft clipping. */
typedef struct {
    uint32_t phase; /* in 1/44100 of an input sample */
    int16_t prev;
} FrnUpsampler;

/** Converts n input samples; returns output samples written (at most cap, about n * 5.5125 + 1). */
size_t frn_up_run(FrnUpsampler* u, const int16_t* in, size_t n, int16_t* out, size_t cap, float gain);

/* Microphone chain: DC block -> low-pass + decimate 16 -> 8 kHz -> gain -> AGC -> limiter. */
#define FRN_DEC_TAPS 31
typedef struct {
    float hist[FRN_DEC_TAPS];
    uint8_t hist_pos;
    float dc_x, dc_y;
    float agc_gain; /* linear */
    float gain; /* fixed gain, linear */
    bool agc;
    float peak; /* last block peak 0..1 */
} FrnMicChain;

void frn_mic_init(FrnMicChain* m, float gain_db, bool agc);
void frn_mic_set(FrnMicChain* m, float gain_db, bool agc);
/** n input samples at 16 kHz (n even) -> n/2 samples at 8 kHz in out. Returns n/2. */
size_t frn_mic_run(FrnMicChain* m, const int16_t* in, size_t n, int16_t* out);

/** Sine beep at 8 kHz into out (fade in/out 5 ms). */
void frn_beep_8k(int16_t* out, size_t n, float freq, float amp);

/** Peak of a block in dBFS (-90 for silence). */
float frn_level_db(const int16_t* s, size_t n);
