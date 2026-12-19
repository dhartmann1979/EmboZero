/* DMR (ETSI TS 102 361) receiver core: 4-FSK dibits in, calls and AMBE+2 voice frames out.
 *
 * Input is the raw bit stream of the CC1101 4-FSK demodulator (two bits per symbol, MSB first). How the CC1101 maps
 * its four frequencies to dibits differs from the DMR mapping, so the sync search tries all 24 dibit mappings and
 * keeps the one that finds a sync pattern (also covers an inverted spectrum).
 *
 * Handles base station (repeater / hotspot, with CACH and time slots), mobile station and TDMA direct mode bursts:
 *   - voice superframes A..F: three 72-bit AMBE+2 frames per burst (9 bytes each, as the vocoder takes them)
 *   - EMB: colour code and embedded LC fragments (late entry: talkgroup / ID without a header)
 *   - data bursts: slot type, Voice LC header and Terminator with LC (BPTC(196,96), Hamming, RS(12,9) check), CSBK
 *
 * Pure C, no Furi dependencies: also built by the host tests (tests/run.sh). */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DMR_AMBE_BYTES 9
#define DMR_CC_ANY     0xFF
#define DMR_TS_ANY     0

typedef enum {
    DmrEventCallStart, /* first voice burst of a call (ts, cc, ids if known) */
    DmrEventCallInfo, /* talkgroup / source learned (header or embedded LC) */
    DmrEventCallEnd, /* terminator or lost signal */
    DmrEventCsbk, /* control signalling block (opcode in csbk_opcode) */
    DmrEventData, /* data header / data burst (type in data_type) */
} DmrEventType;

typedef struct {
    DmrEventType type;
    uint8_t ts; /* 1 / 2, 0 = unknown (mobile station / direct without CACH) */
    uint8_t cc; /* colour code 0..15 */
    bool group; /* group call (talkgroup) or private call */
    bool ids_valid;
    uint32_t dst; /* talkgroup or called ID */
    uint32_t src; /* talking DMR ID */
    uint8_t flco; /* full link control opcode */
    uint8_t fid; /* feature set ID (0 = standard, 0x10 = Motorola ...) */
    uint8_t service; /* service options (emergency, privacy ...) */
    uint8_t data_type; /* slot type data type for DmrEventData */
    uint8_t csbk_opcode;
    uint32_t voice_frames; /* AMBE frames of the call (DmrEventCallEnd) */
    uint16_t ber_permille; /* bit error rate of the syncs seen in the call */
    bool source_bs; /* base station (repeater) burst */
} DmrEvent;

typedef void (*DmrEventCallback)(const DmrEvent* ev, void* ctx);
/* One AMBE+2 frame (9 bytes, 36 dibits, first dibit in the top two bits of byte 0). */
typedef void (*DmrVoiceCallback)(uint8_t ts, const uint8_t frame[DMR_AMBE_BYTES], void* ctx);

typedef struct {
    bool active;
    bool ids_valid;
    uint8_t cc;
    uint8_t voice_index; /* 0 = A ... 5 = F of the current superframe, 0xFF = waiting for A */
    uint32_t frames;
    uint32_t sync_bits; /* sync bits compared in this call */
    uint32_t sync_errors;
    uint32_t last_burst; /* burst counter of the last burst seen in this slot */
    /* embedded LC being assembled (bursts B..E) */
    uint8_t emb_raw[16]; /* 128 bits */
    uint8_t emb_frags;
    DmrEvent info; /* group, dst, src, flco */
} DmrSlot;

typedef struct {
    /* settings */
    uint8_t cc_filter; /* DMR_CC_ANY or 0..15 */
    uint8_t ts_filter; /* DMR_TS_ANY, 1 or 2 */
    bool voice_enabled;
    /* callbacks */
    DmrEventCallback on_event;
    DmrVoiceCallback on_voice;
    void* ctx;

    /* bit history: last 64 bits for the sync search, plus a ring of the last 512 bits for burst extraction */
    uint64_t shift;
    uint8_t ring[64]; /* 512 bits */
    uint32_t bit_pos; /* bits received */
    int8_t perm; /* dibit mapping in use, -1 = searching */
    int8_t perm_votes;
    int8_t cand_perm; /* sync candidate during the search */
    uint8_t cand_errs;
    uint32_t cand_pos;
    uint64_t cand_word;
    int8_t cand[4]; /* mappings that fit the sync */
    uint8_t cand_count;
    bool perm_confirmed; /* a clean data burst proved the mapping (voice and data syncs are negatives) */
    bool locked;
    bool source_bs;
    uint32_t burst_start; /* bit_pos of the next burst's first bit (when locked) */
    uint32_t last_sync_pos;
    uint32_t bursts; /* bursts processed since lock */
    uint8_t lock_ts; /* time slot of the burst that carried the last sync (direct/MS: derived) */
    uint32_t lock_burst; /* burst counter of that burst */
    uint8_t misses; /* consecutive bursts without sync or valid EMB */
    bool bs_ref_valid; /* base station: slot of a burst with sync, to count the alternation from */
    uint8_t bs_ref_slot;
    uint32_t bs_ref_burst;
    DmrSlot slot[2];

    /* statistics */
    uint32_t syncs;
    uint32_t calls;
    uint32_t frames_total;
    uint32_t lc_ok;
    uint32_t lc_bad;
    uint32_t emb_ok;
    uint32_t emb_bad;
    uint32_t slips; /* bursts re-aligned by a symbol */
} DmrDecoder;

void dmr_init(DmrDecoder* d, DmrEventCallback on_event, DmrVoiceCallback on_voice, void* ctx);
/* Back to the sync search (new frequency); ends open calls without events. */
void dmr_reset(DmrDecoder* d);
/* Bytes as they come out of the CC1101 RX FIFO (MSB first). */
void dmr_feed_bytes(DmrDecoder* d, const uint8_t* data, size_t len);
/* Signal lost (squelch closed / RX restarted): ends open calls. */
void dmr_signal_lost(DmrDecoder* d);

/* Exposed for the host tests. */
#define DMR_SYNC_BS_VOICE 0x755FD7DF75F7ULL
#define DMR_SYNC_BS_DATA  0xDFF57D75DF5DULL
#define DMR_SYNC_MS_VOICE 0x7F7D5DD57DFDULL
#define DMR_SYNC_MS_DATA  0xD5D7F77FD757ULL
#define DMR_SYNC_TS1_VOICE 0x5D577F7757FFULL
#define DMR_SYNC_TS1_DATA  0xF7FDD5DDFD55ULL
#define DMR_SYNC_TS2_VOICE 0x7DFFD5F55D5FULL
#define DMR_SYNC_TS2_DATA  0xD7557F5FF7F5ULL

bool dmr_bptc196_decode(const uint8_t in196[196], uint8_t out96[96]);
void dmr_bptc196_encode(const uint8_t in96[96], uint8_t out196[196]);
bool dmr_rs129_check(const uint8_t lc[12], uint32_t mask);
void dmr_rs129_parity(const uint8_t lc9[9], uint8_t parity[3]);
bool dmr_emb_lc_decode(const uint8_t raw128[128], uint8_t lc72[72]);
void dmr_emb_lc_encode(const uint8_t lc72[72], uint8_t raw128[128]);
/* EMB QR(16,7,6): returns the bit errors to the nearest codeword (<= 2 correctable), value7 = CC<<3 | PI<<2 | LCSS. */
int dmr_emb_decode(const uint8_t emb16[16], uint8_t* value7);
void dmr_emb_encode(uint8_t value7, uint8_t emb16[16]);
/* Dibit mapping: map[raw dibit] = DMR dibit. DMR_PERM_CC1101 is map[r] = r ^ 2. */
#define DMR_PERM_CC1101 16
void dmr_perm_map(int perm, uint8_t map[4]);
