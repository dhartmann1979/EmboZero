/* FRN for Embo Zero: analog narrow FM through the CC1101 bit stream (gateway FRN <-> PMR446).
 *
 * The CC1101 runs 2-FSK in asynchronous serial mode, GDO0 is sampled/driven by I2S1 at FRN_FM_BITRATE.
 *   RX  GDO0 = slicer output (1 while the carrier is above the centre). The density of ones per 32-bit word
 *       follows the instantaneous frequency (hard limited for strong signals, dithered by noise for weak ones).
 *       popcount -> 32 kHz -> low-pass, decimate 4 -> 8 kHz -> de-emphasis, 300 Hz high-pass (removes CTCSS).
 *   TX  8 kHz audio -> 300 Hz high-pass, pre-emphasis, limiter, + CTCSS -> 32 kHz -> 2nd-order sigma-delta:
 *       32 bits per 32 kHz sample. The modulator toggles +-deviation at ~1 MHz, the receiver sees the average.
 * Pure C, no firmware calls: tested on the PC (tests/test_fm.c). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRN_FM_FRAME_RATE 16000u /* I2S1 frames/s, 32-bit stereo */
#define FRN_FM_BITRATE    (FRN_FM_FRAME_RATE * 64u) /* 1.024 Mbit/s */
#define FRN_FM_WORDS_PER_SAMPLE 4 /* 32-bit words per 8 kHz audio sample */
#define FRN_FM_TAPS 31

/* PMR446 analog: 16 channels, 12.5 kHz raster */
#define FRN_PMR_CHANNELS 16
#define FRN_PMR_BASE_HZ  446006250u
#define FRN_PMR_STEP_HZ  12500u

/** Standard CTCSS tones (38 EIA tones, Hz). */
extern const float frn_ctcss_tones[];
extern const int frn_ctcss_count;

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} FrnBiquad;

typedef struct {
    /* decimator */
    float hist[FRN_FM_TAPS];
    int pos;
    /* audio */
    FrnBiquad hp1, hp2;
    float deemph;
    bool deemph_on;
    float gain;
    /* carrier offset (mean density, for the AFC) and level */
    float bias;
    float peak;
    /* CTCSS detector (two staggered Goertzel windows) */
    float tone_hz;
    float g_coef;
    float g_s1[2], g_s2[2];
    float g_energy[2];
    int g_n[2];
    FrnBiquad lp_tone;
    float tone_ratio; /* last result: tone power / low-band power (0..1) */
    bool tone_ok;
} FrnFmDemod;

typedef struct {
    FrnBiquad hp1;
    float pre_x1;
    float gain;
    float limit;
    /* CTCSS */
    float tone_phase, tone_step, tone_amp;
    /* upsampler + sigma-delta */
    float last;
    float i1, i2;
    float peak;
} FrnFmMod;

/** Channel 1..16 -> Hz. */
uint32_t frn_pmr_channel_hz(int ch);
/** Hz -> channel 1..16 or 0. */
int frn_pmr_hz_channel(uint32_t hz);
/** Parse "446.00625" (MHz, dot or comma) -> Hz, 0 on error. */
uint32_t frn_fm_parse_mhz(const char* s);
/** Index of the CTCSS tone nearest to hz (or -1 when further than 1 Hz). */
int frn_ctcss_index(float hz);

void frn_fm_demod_init(FrnFmDemod* d, float tone_hz, bool deemph);
/** words: n_words 32-bit stream words (multiple of FRN_FM_WORDS_PER_SAMPLE); out: n_words/4 samples at 8 kHz. */
size_t frn_fm_demod_run(FrnFmDemod* d, const uint32_t* words, size_t n_words, int16_t* out);

void frn_fm_mod_init(FrnFmMod* m, float tone_hz, float gain_db);
/** pcm: n samples at 8 kHz (NULL = silence); words: n*4 32-bit words. */
void frn_fm_mod_run(FrnFmMod* m, const int16_t* pcm, size_t n, uint32_t* words);

/** Number of set bits (portable). */
static inline int frn_popcount32(uint32_t x) {
    x = x - ((x >> 1) & 0x55555555u);
    x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
    x = (x + (x >> 4)) & 0x0F0F0F0Fu;
    return (int)((x * 0x01010101u) >> 24);
}

/* ------------------------------------------------------------------ gateway logic (pure, PC-tested) */

typedef struct {
    /* settings */
    uint32_t attack_ms; /* carrier must last this long before FRN TX */
    uint32_t sql_hang_ms; /* keep FRN TX this long after the carrier drops */
    uint32_t tail_ms; /* keep the PMR transmitter keyed after FRN audio ends */
    uint32_t lockout_ms; /* ignore the carrier this long after our own PMR TX */
    uint32_t radio_timeout_ms; /* longest PMR TX */
    uint32_t frn_timeout_ms; /* longest FRN TX */
    bool tx_enabled; /* PMR transmit allowed */
    /* state */
    bool cos; /* debounced squelch (carrier and, if set, tone) */
    bool frn_tx; /* we send PMR audio to FRN */
    bool pmr_tx; /* we key the PMR transmitter */
    uint32_t raw_since, cos_since, last_frn_audio, pmr_tx_since, pmr_tx_end, frn_tx_since;
    bool raw;
    bool timeout_pmr, timeout_frn;
} FrnGateway;

typedef enum {
    FrnGwNone = 0,
    FrnGwFrnTxStart = 1 << 0,
    FrnGwFrnTxStop = 1 << 1,
    FrnGwPmrKey = 1 << 2,
    FrnGwPmrUnkey = 1 << 3,
} FrnGwAction;

void frn_gw_init(FrnGateway* g);
/** One step: raw squelch state, whether FRN audio arrived since the last step, FRN link up. Returns FrnGwAction bits. */
uint32_t frn_gw_step(FrnGateway* g, uint32_t now, bool raw_cos, bool frn_audio, bool frn_online);
