/* POCSAG decoder (512 / 1200 / 2400 baud) working on demodulated 2-FSK runs.
 *
 * Input: (level, duration) pairs as delivered by the CC1101 asynchronous
 * receiver. Three lanes slice the runs at the three POCSAG bit rates in
 * parallel; the lane that finds the frame sync word decodes the batch.
 * Polarity is detected from the sync word (normal or inverted).
 *
 * BCH(31,21) correction of up to two bit errors per codeword.
 * Pure C, no Furi dependencies: also built by the host tests. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define POCSAG_SYNC  0x7CD215D8u
#define POCSAG_IDLE  0x7A89C197u
#define POCSAG_TEXT  160
/* Data codewords collected per message (20 bits each). */
#define POCSAG_MAX_DATA_CW 80

typedef struct {
    uint32_t address; /* 21-bit RIC */
    uint8_t function; /* 0..3 (A..D) */
    uint16_t baud;
    bool alpha; /* text holds alphanumeric content */
    bool tone_only; /* address without message codewords */
    uint8_t corrected; /* codewords repaired by BCH */
    uint8_t broken; /* codewords that could not be repaired */
    char text[POCSAG_TEXT];
} PocsagMessage;

typedef void (*PocsagCallback)(const PocsagMessage* msg, void* ctx);

typedef enum {
    PocsagHunt, /* searching for the sync word */
    PocsagBatch, /* inside a batch: 16 codewords */
    PocsagNextSync, /* batch done, expecting the next sync word */
} PocsagState;

typedef struct {
    uint16_t baud;
    uint32_t period_ns; /* bit period */
    PocsagState state;
    bool inverted;
    uint32_t shift; /* last 32 bits (hunt / next-sync) */
    uint32_t cw; /* codeword being assembled */
    uint8_t cw_bits;
    uint8_t cw_index; /* 0..15 inside the batch */
    uint8_t sync_bits;
    /* message being assembled */
    bool msg_open;
    uint32_t msg_address;
    uint8_t msg_function;
    uint8_t msg_corrected;
    uint8_t msg_broken;
    uint16_t data_count;
    uint32_t data[POCSAG_MAX_DATA_CW]; /* 20 data bits each, bit 19 = first */
    bool data_bad[POCSAG_MAX_DATA_CW];
} PocsagLane;

typedef struct {
    PocsagLane lane[3];
    PocsagCallback cb;
    void* ctx;
    uint32_t batches; /* sync words seen */
    uint32_t messages;
    int8_t active_lane; /* lane in a batch, -1 = none */
    uint8_t lane_mask; /* bit i = lane i (512, 1200, 2400 baud) decodes; 0 = all */
} PocsagDecoder;

void pocsag_init(PocsagDecoder* d, PocsagCallback cb, void* ctx);
void pocsag_reset(PocsagDecoder* d);
/* One run of the demodulator output: level for duration_us microseconds. */
void pocsag_feed(PocsagDecoder* d, bool level, uint32_t duration_us);
/* Flush an open message (end of transmission). */
void pocsag_flush(PocsagDecoder* d);

/* Exposed for the tests. Returns the number of corrected bits (0..2) or -1. */
int pocsag_bch_correct(uint32_t* cw);
uint32_t pocsag_bch_encode(uint32_t data21);
