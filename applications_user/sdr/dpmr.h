/* dPMR (ETSI TS 102 490 / TS 102 658, e.g. dPMR446) receiver core: 4-FSK dibits in, calls and AMBE+2 voice
 * frames out.
 *
 * dPMR runs at 2400 baud (4800 bit/s) in 6.25 kHz channels. A voice transmission is a header (FS1 sync) and then
 * 160 ms frames, each starting with the 24-bit sync FS2:
 *   FS2 | CCH 72 | 4 x TCH 72 | CC 24 | CCH 72 | 4 x TCH 72      (768 bits = 160 ms)
 * CCH (control channel): scrambled (x^9 + x^5 + 1), interleaved 6 x 12, six Hamming(12,8) words, CRC7. Frame
 * numbers 0/1 carry the called ID, 2/3 the calling ID (12 bits each). CC = channel code (colour code 0..63).
 * TCH: one AMBE+2 frame each, in the same 72-bit on-air order as DMR, so the N8 vocoder takes them unchanged.
 * End of transmission: FS4 (the negative of FS1).
 *
 * Structure and tables from the dPMR decoder of DSD / DSD-FME (ISC licence): sync words, scrambler, interleaver,
 * Hamming(12,8) matrices, CRC7 polynomial, channel code table and the base-11 ID mapping.
 *
 * Pure C, no Furi dependencies: also built by the host tests (tests/run.sh). */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DPMR_AMBE_BYTES 9
#define DPMR_FRAME_BITS 768
#define DPMR_PAYLOAD_BITS 744 /* after FS2 */

#define DPMR_FS1 0x57FF5F75D577ULL /* header */
#define DPMR_FS4 0xFD55F5DF7FDDULL /* end */
#define DPMR_FS2 0x5FF77DU /* voice / payload frame (24 bits) */

typedef enum {
    DpmrEventCallStart,
    DpmrEventCallInfo, /* called / calling ID learned */
    DpmrEventCallEnd,
} DpmrEventType;

typedef struct {
    DpmrEventType type;
    int8_t cc; /* channel code 0..63, -1 = unknown */
    bool dst_valid;
    bool src_valid;
    uint32_t dst; /* called ID (air interface value) */
    uint32_t src; /* calling ID */
    uint8_t mode; /* communication mode of the last CCH (0, 1, 5 = voice) */
    uint8_t version; /* 3 = scrambled voice */
    bool emergency;
    uint32_t voice_frames;
    uint16_t ber_permille; /* bit errors of the FS2 syncs */
} DpmrEvent;

typedef void (*DpmrEventCallback)(const DpmrEvent* ev, void* ctx);
typedef void (*DpmrVoiceCallback)(const uint8_t frame[DPMR_AMBE_BYTES], void* ctx);

#define DPMR_MAX_CANDS 8
typedef struct {
    int8_t perm;
    uint8_t errs;
    uint32_t end;
} DpmrCand;

typedef struct {
    bool voice_enabled;
    int8_t cc_filter; /* -1 = all, else only this channel code */
    DpmrEventCallback on_event;
    DpmrVoiceCallback on_voice;
    void* ctx;

    uint64_t shift;
    uint8_t ring[128]; /* last 1024 raw bits */
    uint32_t bit_pos;
    int8_t perm; /* dibit mapping, -1 = unknown */
    bool locked;
    uint32_t frame_due; /* bit_pos at which the frame after the last FS2 is complete, 0 = none */
    uint32_t sync_end; /* bit_pos after the last FS2 */
    DpmrCand cands[DPMR_MAX_CANDS]; /* unconfirmed FS2 hits (mapping, place) */
    uint8_t cand_count;
    uint8_t cand_errs;
    uint32_t cand_first;
    uint8_t misses;
    uint16_t part[4]; /* ID halves by frame number */
    uint8_t part_ok;
    bool active;
    bool silenced; /* channel code filtered */
    DpmrEvent call;
    uint32_t sync_bits;
    uint32_t sync_errors;
    uint8_t bits[DPMR_PAYLOAD_BITS];

    uint32_t syncs;
    uint32_t calls;
    uint32_t cch_ok;
    uint32_t cch_bad;
} DpmrDecoder;

void dpmr_init(DpmrDecoder* d, DpmrEventCallback on_event, DpmrVoiceCallback on_voice, void* ctx);
void dpmr_reset(DpmrDecoder* d);
void dpmr_feed_bytes(DpmrDecoder* d, const uint8_t* data, size_t len);
void dpmr_signal_lost(DpmrDecoder* d);

/* Air interface ID -> 7 characters (digits, '*' for 10), as radios show it. out: 8 bytes. */
void dpmr_id_string(uint32_t id, char out[8]);

/* Exposed for the host tests. */
typedef struct {
    uint8_t frame_number; /* 0..3 */
    uint16_t id_part; /* 12 bits */
    uint8_t mode; /* 3 bits */
    uint8_t version; /* 2 bits */
    uint8_t format; /* 2 bits */
    bool emergency;
    uint32_t slow_data; /* 18 bits */
} DpmrCch;
void dpmr_cch_encode(const DpmrCch* c, uint8_t out72[72]);
/* Returns true when the CRC is right (after Hamming correction). */
bool dpmr_cch_decode(const uint8_t in72[72], DpmrCch* c);
uint32_t dpmr_channel_code(uint8_t cc); /* 24-bit channel code of colour code 0..63 */
int dpmr_colour_code(uint32_t code24); /* -1 if none fits */
