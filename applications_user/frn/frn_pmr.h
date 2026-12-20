/* FRN for Embo Zero: analog PMR446 channel through the built-in CC1101 (gateway side, device only). */
#pragma once
#include "frn_fm.h"

typedef struct FrnPmr FrnPmr;

typedef struct {
    uint32_t freq_hz;
    float tone_hz; /* CTCSS sent while transmitting; 0 = none */
    bool tone_squelch; /* the squelch also needs the CTCSS tone */
    int16_t squelch_dbm; /* carrier threshold */
    uint8_t power; /* 0 -10 dBm · 1 0 dBm · 2 +5 dBm · 3 +10 dBm */
    float tx_gain_db;
    int32_t afc_hz; /* learned offset of the CC1101 crystal */
    bool afc; /* keep learning while a carrier is there */
} FrnPmrConfig;

/** Receive audio, 8 kHz, small blocks (16 ms), from the radio thread. */
typedef void (*FrnPmrAudioCb)(void* ctx, const int16_t* pcm, size_t n);

/** Takes the CC1101 and starts receiving. NULL + err when the radio does not answer. */
FrnPmr* frn_pmr_alloc(const FrnPmrConfig* cfg, FrnPmrAudioCb cb, void* ctx, char* err, size_t err_len);
void frn_pmr_free(FrnPmr* p);
/** New channel, tone, power … (retunes when needed). */
void frn_pmr_set_config(FrnPmr* p, const FrnPmrConfig* cfg);

/** Squelch open right now (carrier above the threshold and, with tone squelch, the tone). */
bool frn_pmr_raw_cos(FrnPmr* p);
/** Key (true) or unkey the transmitter; false keeps receiving. */
void frn_pmr_key(FrnPmr* p, bool on);
/** Audio to transmit, 8 kHz (queued; silence + CTCSS when the queue runs dry). */
void frn_pmr_tx_push(FrnPmr* p, const int16_t* pcm, size_t n);

bool frn_pmr_transmitting(FrnPmr* p);
float frn_pmr_rssi(FrnPmr* p);
/** Peak level of the received or transmitted audio, dBFS. */
float frn_pmr_level_db(FrnPmr* p);
bool frn_pmr_tone_ok(FrnPmr* p);
int32_t frn_pmr_afc_hz(FrnPmr* p);
/** True when frequency/TX are allowed by the firmware's region rules. */
bool frn_pmr_tx_allowed(uint32_t hz);
