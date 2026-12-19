/* dPMR receiver core, see dpmr.h. */
#include "dpmr.h"
#include "dmr.h" /* dmr_perm_map, DMR_PERM_CC1101 */

#include <string.h>
#ifdef DPMR_DEBUG
#include <stdio.h>
#endif

#define FS2_MASK  0xFFFFFFULL
#define FS48_MASK 0xFFFFFFFFFFFFULL

#define FS4_MAX_ERR       4
#define FS2_SEARCH_ERR    1 /* any mapping, unconfirmed */
#define FS2_KNOWN_ERR     3 /* known mapping, still confirmed by a CRC */
#define FS2_LOCKED_ERR    6 /* at the expected place */
#define MAX_MISSES        3

static uint64_t raw_fs4[24];
static uint32_t raw_fs2[24];
static bool raw_ready;

static inline int popcount64(uint64_t v) {
    v = v - ((v >> 1) & 0x5555555555555555ULL);
    v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
    v = (v + (v >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return (int)((v * 0x0101010101010101ULL) >> 56);
}

static uint64_t to_raw(uint64_t pattern, int symbols, const uint8_t inv[4]) {
    uint64_t raw = 0;
    for(int s = symbols - 1; s >= 0; s--) {
        raw = (raw << 2) | inv[(pattern >> (s * 2)) & 3];
    }
    return raw;
}

static void build_raw(void) {
    if(raw_ready) return;
    for(int perm = 0; perm < 24; perm++) {
        uint8_t map[4], inv[4];
        dmr_perm_map(perm, map);
        for(int r = 0; r < 4; r++)
            inv[map[r]] = (uint8_t)r;
        raw_fs4[perm] = to_raw(DPMR_FS4, 24, inv);
        raw_fs2[perm] = (uint32_t)to_raw(DPMR_FS2, 12, inv);
    }
    raw_ready = true;
}

/* Mapping with every dibit's frequency negated (inverted spectrum): DMR dibit d -> d ^ 2. */
static int inverted_perm(int perm) {
    uint8_t map[4], m2[4];
    dmr_perm_map(perm, map);
    for(int p = 0; p < 24; p++) {
        dmr_perm_map(p, m2);
        if(m2[0] == (map[0] ^ 2) && m2[1] == (map[1] ^ 2) && m2[2] == (map[2] ^ 2) && m2[3] == (map[3] ^ 2))
            return p;
    }
    return perm;
}

/* ---------------------------------------------------------------- CCH coding */

/* Hamming(12,8): parity bit k = XOR of the data bits in eq[k] (bit i = data bit i). */
static const uint8_t ham_eq[4] = {
    0x35, /* d0 d2 d4 d5 */
    0x6B, /* d0 d1 d3 d5 d6 */
    0xD7, /* d0 d1 d2 d4 d6 d7 */
    0x9A, /* d1 d3 d4 d7 */
};

static uint8_t parity8(uint8_t v) {
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return v & 1;
}

/* cw: 12 bits (8 data, 4 parity). Corrects one error; false if the syndrome fits no single bit. */
static bool ham128_fix(uint8_t* cw) {
    uint8_t data = 0;
    for(int i = 0; i < 8; i++)
        data |= (uint8_t)(cw[i] << i);
    uint8_t syn = 0;
    for(int k = 0; k < 4; k++) {
        syn |= (uint8_t)((parity8(data & ham_eq[k]) ^ cw[8 + k]) << (3 - k));
    }
    if(!syn) return true;
    for(int i = 0; i < 8; i++) {
        uint8_t col = 0;
        for(int k = 0; k < 4; k++)
            col |= (uint8_t)(((ham_eq[k] >> i) & 1) << (3 - k));
        if(col == syn) {
            cw[i] ^= 1;
            return true;
        }
    }
    for(int k = 0; k < 4; k++) {
        if(syn == (1u << (3 - k))) {
            cw[8 + k] ^= 1;
            return true;
        }
    }
    return false;
}

static void scramble(const uint8_t* in, uint8_t* out, int n) {
    uint16_t s = 0x1FF; /* bit i = S[i] */
    for(int i = 0; i < n; i++) {
        const uint8_t s0 = s & 1;
        out[i] = (in[i] ^ s0) & 1;
        const uint8_t t = (uint8_t)(((s >> 4) & 1) ^ s0);
        s = (uint16_t)((s >> 1) | ((uint16_t)t << 8));
    }
}

static uint8_t crc7(const uint8_t* bits, int n) {
    uint8_t r = 0;
    for(int i = 0; i < n; i++) {
        if(((r >> 6) & 1) ^ bits[i]) {
            r = (uint8_t)(((r << 1) ^ 0x09) & 0x7F);
        } else {
            r = (uint8_t)((r << 1) & 0x7F);
        }
    }
    return r;
}

static void put_bits(uint8_t* b, int pos, uint32_t v, int n) {
    for(int i = 0; i < n; i++)
        b[pos + i] = (uint8_t)((v >> (n - 1 - i)) & 1);
}

static uint32_t get_bits(const uint8_t* b, int pos, int n) {
    uint32_t v = 0;
    for(int i = 0; i < n; i++)
        v = (v << 1) | b[pos + i];
    return v;
}

void dpmr_cch_encode(const DpmrCch* c, uint8_t out72[72]) {
    uint8_t data[48] = {0};
    put_bits(data, 0, c->frame_number, 2);
    put_bits(data, 2, c->id_part, 12);
    put_bits(data, 14, c->mode, 3);
    put_bits(data, 17, c->version, 2);
    put_bits(data, 19, c->format, 2);
    data[21] = c->emergency ? 1 : 0;
    data[22] = 0;
    put_bits(data, 23, c->slow_data, 18);
    put_bits(data, 41, crc7(data, 41), 7);

    uint8_t cw[72];
    for(int w = 0; w < 6; w++) {
        uint8_t d = 0;
        for(int i = 0; i < 8; i++) {
            cw[w * 12 + i] = data[w * 8 + i];
            d |= (uint8_t)(data[w * 8 + i] << i);
        }
        for(int k = 0; k < 4; k++)
            cw[w * 12 + 8 + k] = parity8(d & ham_eq[k]);
    }
    uint8_t inter[72];
    for(int i = 0; i < 12; i++)
        for(int j = 0; j < 6; j++)
            inter[6 * i + j] = cw[12 * j + i];
    scramble(inter, out72, 72);
}

bool dpmr_cch_decode(const uint8_t in72[72], DpmrCch* c) {
    uint8_t des[72], cw[72], data[48];
    scramble(in72, des, 72);
    for(int i = 0; i < 12; i++)
        for(int j = 0; j < 6; j++)
            cw[12 * j + i] = des[6 * i + j];
    for(int w = 0; w < 6; w++) {
        ham128_fix(&cw[w * 12]);
        memcpy(&data[w * 8], &cw[w * 12], 8);
    }
    c->frame_number = (uint8_t)get_bits(data, 0, 2);
    c->id_part = (uint16_t)get_bits(data, 2, 12);
    c->mode = (uint8_t)get_bits(data, 14, 3);
    c->version = (uint8_t)get_bits(data, 17, 2);
    c->format = (uint8_t)get_bits(data, 19, 2);
    c->emergency = data[21] != 0;
    c->slow_data = get_bits(data, 23, 18);
    return crc7(data, 41) == get_bits(data, 41, 7);
}

/* Channel codes of colour codes 0..63 (ETSI TS 102 658 6.1.5.2.2, table as in DSD). */
static const uint32_t channel_codes[64] = {
    0x575F77, 0x577577, 0x57DD75, 0x57F775, 0x55577D, 0x557D7D, 0x55D57F, 0x55FF7F, 0x5F555F, 0x5F7F5F, 0x5FD75D,
    0x5FFD5D, 0x5D5D55, 0x5D7755, 0x5DDF57, 0x5DF557, 0x775DD7, 0x7777D7, 0x77DFD5, 0x77F5D5, 0x7555DD, 0x757FDD,
    0x75D7DF, 0x75FDDF, 0x7F57FF, 0x7F7DFF, 0x7FD5FD, 0x7FFFFD, 0x7D5FF5, 0x7D75F5, 0x7DDDF7, 0x7DF7F7, 0xD755F7,
    0xD77FF7, 0xD7D7F5, 0xD7FDF5, 0xD55DFD, 0xD577FD, 0xD5DFFF, 0xD5F5FF, 0xDF5FDF, 0xDF75DF, 0xDFDDDD, 0xDFF7DD,
    0xDD57D5, 0xDD7DD5, 0xDDD5D7, 0xDDFFD7, 0xF75757, 0xF77D57, 0xF7D555, 0xF7FF55, 0xF55F5D, 0xF5755D, 0xF5DD5F,
    0xF5F75F, 0xFF5D7F, 0xFF777F, 0xFFDF7D, 0xFFF57D, 0xFD5575, 0xFD7F75, 0xFDD777, 0xFDFD77,
};

uint32_t dpmr_channel_code(uint8_t cc) {
    return channel_codes[cc & 63];
}

int dpmr_colour_code(uint32_t code24) {
    /* every dibit of a channel code is +3 or -3 (LSB 1): compare the MSBs only, allow 2 errors */
    int best = -1, best_e = 3;
    for(int i = 0; i < 64; i++) {
        const int e = popcount64((uint64_t)((code24 ^ channel_codes[i]) & 0xAAAAAAu));
        if(e < best_e) {
            best_e = e;
            best = i;
        }
    }
    return best;
}

void dpmr_id_string(uint32_t id, char out[8]) {
    static const uint32_t div[7] = {1464100, 146410, 14641, 1331, 121, 11, 1};
    for(int i = 0; i < 7; i++) {
        const uint32_t digit = id / div[i];
        id %= div[i];
        out[i] = digit >= 10 ? '*' : (char)('0' + digit);
    }
    out[7] = '\0';
}

/* ---------------------------------------------------------------- stream */

void dpmr_init(DpmrDecoder* d, DpmrEventCallback on_event, DpmrVoiceCallback on_voice, void* ctx) {
    memset(d, 0, sizeof(*d));
    d->on_event = on_event;
    d->on_voice = on_voice;
    d->ctx = ctx;
    d->voice_enabled = true;
    d->cc_filter = -1;
    d->perm = -1;
    build_raw();
}

static void emit(DpmrDecoder* d, DpmrEventType type) {
    d->call.type = type;
    d->call.ber_permille = d->sync_bits ? (uint16_t)(d->sync_errors * 1000u / d->sync_bits) : 0;
    if(d->on_event && !d->silenced) d->on_event(&d->call, d->ctx);
}

static void end_call(DpmrDecoder* d, bool notify) {
    if(d->active && notify) emit(d, DpmrEventCallEnd);
    d->active = false;
    d->silenced = false;
    d->part_ok = 0;
    d->sync_bits = 0;
    d->sync_errors = 0;
}

void dpmr_reset(DpmrDecoder* d) {
    end_call(d, false);
    d->locked = false;
    d->frame_due = 0;
    d->cand_count = 0;
    d->misses = 0;
    d->perm = -1;
}

void dpmr_signal_lost(DpmrDecoder* d) {
    end_call(d, true);
    d->locked = false;
    d->frame_due = 0;
    d->cand_count = 0;
}

static uint8_t ring_bit(const DpmrDecoder* d, uint32_t p) {
    return (d->ring[(p >> 3) & 127] >> (7 - (p & 7))) & 1;
}

static void extract(DpmrDecoder* d, uint32_t start, int perm) {
    uint8_t map[4];
    dmr_perm_map(perm, map);
    for(int i = 0; i < DPMR_PAYLOAD_BITS; i += 2) {
        const uint32_t p = start + (uint32_t)i;
        const uint8_t raw = (uint8_t)((ring_bit(d, p) << 1) | ring_bit(d, p + 1));
        const uint8_t v = map[raw];
        d->bits[i] = v >> 1;
        d->bits[i + 1] = v & 1;
    }
}

static void pack9(const uint8_t* bits, uint8_t out[DPMR_AMBE_BYTES]) {
    memset(out, 0, DPMR_AMBE_BYTES);
    for(int i = 0; i < 72; i++)
        out[i >> 3] |= (uint8_t)(bits[i] << (7 - (i & 7)));
}

/* Decodes the frame after the FS2 that ended at `start`. Returns false when it is not a dPMR frame (no CCH with a
 * valid CRC) and the receiver is not locked yet. */
static bool process_frame(DpmrDecoder* d, uint32_t start, int perm, bool confirm) {
#ifdef DPMR_DEBUG
    printf("frame at %lu perm %d confirm %d errs %d\n", (unsigned long)start, perm, confirm, d->cand_errs);
#endif
    extract(d, start, perm);
    static const int cch_pos[2] = {0, 384};
    DpmrCch cch[2];
    bool ok[2];
    for(int k = 0; k < 2; k++) {
        ok[k] = dpmr_cch_decode(&d->bits[cch_pos[k]], &cch[k]);
        if(ok[k]) {
            d->cch_ok++;
        } else {
            d->cch_bad++;
        }
    }
    /* a random FS2 hit passes one CRC7 in 1 of 64 cases: an exact sync or both CRCs */
    if(confirm && !(ok[0] && ok[1]) && !((ok[0] || ok[1]) && d->cand_errs == 0)) return false;

    const int cc = dpmr_colour_code(get_bits(d->bits, 360, 24));
    if(!d->active) {
        memset(&d->call, 0, sizeof(d->call));
        d->call.cc = (int8_t)cc;
        d->active = true;
        d->silenced = d->cc_filter >= 0 && cc >= 0 && cc != d->cc_filter;
        d->calls++;
        if(ok[0]) d->call.mode = cch[0].mode;
        emit(d, DpmrEventCallStart);
    } else if(cc >= 0 && d->call.cc < 0) {
        d->call.cc = (int8_t)cc;
    }

    bool voice = true;
    bool learned = false;
    for(int k = 0; k < 2; k++) {
        if(!ok[k]) continue;
        const DpmrCch* c = &cch[k];
        d->call.mode = c->mode;
        d->call.version = c->version;
        if(c->emergency) d->call.emergency = true;
        voice = c->mode == 0 || c->mode == 1 || c->mode == 5;
        d->part[c->frame_number & 3] = c->id_part;
        d->part_ok |= (uint8_t)(1u << (c->frame_number & 3));
    }
    if((d->part_ok & 3) == 3) {
        const uint32_t dst = ((uint32_t)d->part[0] << 12) | d->part[1];
        if(!d->call.dst_valid || d->call.dst != dst) learned = true;
        d->call.dst = dst;
        d->call.dst_valid = true;
    }
    if((d->part_ok & 12) == 12) {
        const uint32_t src = ((uint32_t)d->part[2] << 12) | d->part[3];
        if(!d->call.src_valid || d->call.src != src) learned = true;
        d->call.src = src;
        d->call.src_valid = true;
    }
    if(learned) emit(d, DpmrEventCallInfo);

    if(voice) {
        static const int tch_pos[8] = {72, 144, 216, 288, 456, 528, 600, 672};
        for(int k = 0; k < 8; k++) {
            d->call.voice_frames++;
            if(d->voice_enabled && !d->silenced && d->on_voice) {
                uint8_t frame[DPMR_AMBE_BYTES];
                pack9(&d->bits[tch_pos[k]], frame);
                d->on_voice(frame, d->ctx);
            }
        }
    }
    return true;
}

static void push_bit(DpmrDecoder* d, uint8_t bit) {
    const uint32_t p = d->bit_pos;
    uint8_t* byte = &d->ring[(p >> 3) & 127];
    const uint8_t m = (uint8_t)(0x80 >> (p & 7));
    if(bit) {
        *byte |= m;
    } else {
        *byte &= (uint8_t)~m;
    }
    d->shift = (d->shift << 1) | bit;
    d->bit_pos++;

    /* a frame is complete */
    if(d->frame_due && d->bit_pos == d->frame_due) {
        d->frame_due = 0;
        if(d->locked) {
            process_frame(d, d->sync_end, d->perm, false);
        } else {
            /* best candidates first */
            for(int e = 0; e <= FS2_KNOWN_ERR && !d->locked; e++) {
                for(int k = 0; k < d->cand_count && !d->locked; k++) {
                    const DpmrCand* c = &d->cands[k];
                    if(c->errs != e) continue;
                    d->cand_errs = c->errs;
                    if(process_frame(d, c->end, c->perm, true)) {
                        d->locked = true;
                        d->perm = c->perm;
                        d->sync_end = c->end;
                        d->syncs++;
                        d->sync_bits += 24;
                        d->sync_errors += c->errs;
                    }
                }
            }
        }
        d->cand_count = 0;
        if(!d->locked) return;
    }

    if(d->locked) {
        const uint32_t expect = d->sync_end + DPMR_FRAME_BITS;
        /* end of transmission */
        if(popcount64((d->shift ^ raw_fs4[d->perm]) & FS48_MASK) <= FS4_MAX_ERR) {
            end_call(d, true);
            d->locked = false;
            d->frame_due = 0;
            return;
        }
        if(d->bit_pos == expect) {
            const int e = popcount64((d->shift ^ raw_fs2[d->perm]) & FS2_MASK);
            d->sync_end = d->bit_pos;
            d->frame_due = d->bit_pos + DPMR_PAYLOAD_BITS;
            if(e <= FS2_LOCKED_ERR) {
                d->misses = 0;
                d->syncs++;
                d->sync_bits += 24;
                d->sync_errors += (uint32_t)e;
            } else if(++d->misses >= MAX_MISSES) {
                end_call(d, true);
                d->locked = false;
                d->frame_due = 0;
            }
        }
        return;
    }

    /* search: FS2 holds only the outer symbols (+3/-3), so several mappings fit a hit, some of them one bit off.
     * Every fit within 2 bits of the first one is kept; the CCH CRCs of the frame decide. */
    if(d->frame_due && d->bit_pos - d->cand_first > 2) return; /* a candidate is pending */
    int8_t pp[24];
    int np = 0;
    int max_e = FS2_SEARCH_ERR;
    if(d->perm >= 0) {
        /* mapping known from an earlier lock (also the inverted spectrum) */
        pp[np++] = d->perm;
        pp[np++] = (int8_t)inverted_perm(d->perm);
        max_e = FS2_KNOWN_ERR;
    } else {
        for(int perm = 0; perm < 24; perm++)
            pp[np++] = (int8_t)perm;
    }
    for(int k = 0; k < np && d->cand_count < DPMR_MAX_CANDS; k++) {
        const int e = popcount64((d->shift ^ raw_fs2[pp[k]]) & FS2_MASK);
        if(e > max_e) continue;
        if(!d->frame_due) d->cand_first = d->bit_pos;
        DpmrCand* c = &d->cands[d->cand_count++];
        c->perm = pp[k];
        c->end = d->bit_pos;
        c->errs = (uint8_t)e;
        d->frame_due = d->bit_pos + DPMR_PAYLOAD_BITS;
    }
}

void dpmr_feed_bytes(DpmrDecoder* d, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        for(int b = 7; b >= 0; b--)
            push_bit(d, (data[i] >> b) & 1);
    }
}
