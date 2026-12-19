/* DMR receiver core, see dmr.h. */
#include "dmr.h"

#include <string.h>
#ifdef DMR_DEBUG
#include <stdio.h>
#endif

#define BURST_BITS   264
#define FRAME_BITS   288 /* burst + CACH (base station) or guard time (mobile station) */
#define SYNC_OFFSET  108
#define SYNC_MASK    0xFFFFFFFFFFFFULL
#define ACQUIRE_ERRS 4
#define TRACK_ERRS   6
#define SLIP_BITS    4 /* bursts are processed this late so that a late burst can still be read */
#define LOST_BURSTS  34 /* ~1 s without sync, EMB or call */
#define CALL_TIMEOUT 8 /* bursts of the other + own slot without voice (~240 ms) */

#define LC_MASK_HEADER     0x969696u
#define LC_MASK_TERMINATOR 0x999999u

enum {
    PatBsVoice,
    PatBsData,
    PatMsVoice,
    PatMsData,
    PatTs1Voice,
    PatTs1Data,
    PatTs2Voice,
    PatTs2Data,
    PatCount,
};

static const uint64_t patterns[PatCount] = {
    DMR_SYNC_BS_VOICE,
    DMR_SYNC_BS_DATA,
    DMR_SYNC_MS_VOICE,
    DMR_SYNC_MS_DATA,
    DMR_SYNC_TS1_VOICE,
    DMR_SYNC_TS1_DATA,
    DMR_SYNC_TS2_VOICE,
    DMR_SYNC_TS2_DATA,
};

/* Raw (CC1101) form of every pattern under every dibit mapping, built once. */
static uint64_t raw_patterns[24][PatCount];
static bool raw_ready;

/* SWAR popcount: the FAP loader has no libgcc __popcountdi2 */
static inline int popcount64(uint64_t v) {
    v = v - ((v >> 1) & 0x5555555555555555ULL);
    v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
    v = (v + (v >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return (int)((v * 0x0101010101010101ULL) >> 56);
}

void dmr_perm_map(int perm, uint8_t map[4]) {
    /* perm 0..23 -> permutation of {0,1,2,3} (factorial number system) */
    uint8_t pool[4] = {0, 1, 2, 3};
    int n = 4;
    int p = perm;
    static const int fact[4] = {6, 2, 1, 1};
    for(int i = 0; i < 4; i++) {
        const int idx = p / fact[i];
        p %= fact[i];
        map[i] = pool[idx];
        for(int k = idx; k < n - 1; k++)
            pool[k] = pool[k + 1];
        n--;
    }
}

static void build_raw_patterns(void) {
    if(raw_ready) return;
    for(int perm = 0; perm < 24; perm++) {
        uint8_t map[4], inv[4];
        dmr_perm_map(perm, map);
        for(int r = 0; r < 4; r++)
            inv[map[r]] = (uint8_t)r;
        for(int p = 0; p < PatCount; p++) {
            uint64_t raw = 0;
            for(int s = 23; s >= 0; s--) {
                const uint8_t dibit = (uint8_t)((patterns[p] >> (s * 2)) & 3);
                raw = (raw << 2) | inv[dibit];
            }
            raw_patterns[perm][p] = raw;
        }
    }
    raw_ready = true;
}

/* ---------------------------------------------------------------- FEC helpers */

/* Hamming code given by its parity equations: eq[k] = bitmask of data bits in check k. Corrects one error.
 * Returns false when the syndrome matches no single bit. */
static bool hamming_fix(uint8_t* d, int data_bits, const uint16_t* eq, int checks) {
    unsigned syn = 0;
    for(int k = 0; k < checks; k++) {
        unsigned c = 0;
        for(int j = 0; j < data_bits; j++)
            if(eq[k] & (1u << j)) c ^= d[j];
        if(c != d[data_bits + k]) syn |= 1u << k;
    }
    if(!syn) return true;
    for(int k = 0; k < checks; k++) {
        if(syn == (1u << k)) {
            d[data_bits + k] ^= 1;
            return true;
        }
    }
    int hit = -1;
    for(int j = 0; j < data_bits; j++) {
        unsigned col = 0;
        for(int k = 0; k < checks; k++)
            if(eq[k] & (1u << j)) col |= 1u << k;
        if(col == syn) {
            if(hit >= 0) return false;
            hit = j;
        }
    }
    if(hit < 0) return false;
    d[hit] ^= 1;
    return true;
}

static void hamming_set(uint8_t* d, int data_bits, const uint16_t* eq, int checks) {
    for(int k = 0; k < checks; k++) {
        unsigned c = 0;
        for(int j = 0; j < data_bits; j++)
            if(eq[k] & (1u << j)) c ^= d[j];
        d[data_bits + k] = (uint8_t)c;
    }
}

#define B(x) (1u << (x))
/* Hamming(15,11,3) rows and (16,11,4) of the embedded LC */
static const uint16_t eq15[5] = {
    B(0) | B(1) | B(2) | B(3) | B(5) | B(7) | B(8),
    B(1) | B(2) | B(3) | B(4) | B(6) | B(8) | B(9),
    B(2) | B(3) | B(4) | B(5) | B(7) | B(9) | B(10),
    B(0) | B(1) | B(2) | B(4) | B(6) | B(7) | B(10),
    B(0) | B(2) | B(5) | B(6) | B(8) | B(9) | B(10),
};
/* Hamming(13,9,3) columns */
static const uint16_t eq13[4] = {
    B(0) | B(1) | B(3) | B(5) | B(6),
    B(0) | B(1) | B(2) | B(4) | B(6) | B(7),
    B(0) | B(1) | B(2) | B(3) | B(5) | B(7) | B(8),
    B(0) | B(2) | B(4) | B(5) | B(8),
};
#undef B

/* BPTC(196,96): 13 x 15 matrix after the first (reserved) bit. */
static void bptc_extract(const uint8_t* m, uint8_t out96[96]) {
    int pos = 0;
    for(int a = 4; a <= 11; a++)
        out96[pos++] = m[a];
    for(int row = 1; row < 9; row++) {
        const int base = row * 15 + 1;
        for(int a = 0; a < 11; a++)
            out96[pos++] = m[base + a];
    }
}

bool dmr_bptc196_decode(const uint8_t in196[196], uint8_t out96[96]) {
    uint8_t m[196];
    for(int a = 0; a < 196; a++)
        m[a] = in196[(a * 181) % 196] & 1;

    bool clean = false;
    for(int pass = 0; pass < 5 && !clean; pass++) {
        clean = true;
        for(int c = 0; c < 15; c++) {
            uint8_t col[13];
            for(int r = 0; r < 13; r++)
                col[r] = m[1 + c + r * 15];
            uint8_t before[13];
            memcpy(before, col, sizeof(col));
            const bool ok = hamming_fix(col, 9, eq13, 4);
            if(!ok || memcmp(before, col, sizeof(col))) clean = false;
            if(ok)
                for(int r = 0; r < 13; r++)
                    m[1 + c + r * 15] = col[r];
        }
        for(int r = 0; r < 9; r++) {
            uint8_t* row = &m[1 + r * 15];
            uint8_t before[15];
            memcpy(before, row, 15);
            const bool ok = hamming_fix(row, 11, eq15, 4);
            if(!ok || memcmp(before, row, 15)) clean = false;
        }
    }
    bptc_extract(m, out96);
    return clean;
}

void dmr_bptc196_encode(const uint8_t in96[96], uint8_t out196[196]) {
    uint8_t m[196];
    memset(m, 0, sizeof(m));
    int pos = 0;
    for(int a = 4; a <= 11; a++)
        m[a] = in96[pos++];
    for(int row = 1; row < 9; row++) {
        const int base = row * 15 + 1;
        for(int a = 0; a < 11; a++)
            m[base + a] = in96[pos++];
    }
    for(int r = 0; r < 9; r++)
        hamming_set(&m[1 + r * 15], 11, eq15, 4);
    for(int c = 0; c < 15; c++) {
        uint8_t col[13];
        for(int r = 0; r < 13; r++)
            col[r] = m[1 + c + r * 15];
        hamming_set(col, 9, eq13, 4);
        for(int r = 0; r < 13; r++)
            m[1 + c + r * 15] = col[r];
    }
    for(int a = 0; a < 196; a++)
        out196[(a * 181) % 196] = m[a];
}

/* Reed-Solomon (12,9) over GF(256), polynomial 0x11D, generator roots alpha^1..alpha^3. */
static uint8_t gf_mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    while(b) {
        if(b & 1) r ^= a;
        const uint8_t hi = a & 0x80;
        a <<= 1;
        if(hi) a ^= 0x1D;
        b >>= 1;
    }
    return r;
}

void dmr_rs129_parity(const uint8_t lc9[9], uint8_t parity[3]) {
    static const uint8_t poly[3] = {0x40, 0x38, 0x0E};
    uint8_t p[3] = {0, 0, 0};
    for(int i = 0; i < 9; i++) {
        const uint8_t fb = lc9[i] ^ p[2];
        p[2] = p[1] ^ gf_mul(poly[2], fb);
        p[1] = p[0] ^ gf_mul(poly[1], fb);
        p[0] = gf_mul(poly[0], fb);
    }
    parity[0] = p[2];
    parity[1] = p[1];
    parity[2] = p[0];
}

bool dmr_rs129_check(const uint8_t lc[12], uint32_t mask) {
    uint8_t par[3];
    dmr_rs129_parity(lc, par);
    const uint8_t r0 = lc[9] ^ (uint8_t)(mask >> 16);
    const uint8_t r1 = lc[10] ^ (uint8_t)(mask >> 8);
    const uint8_t r2 = lc[11] ^ (uint8_t)mask;
    if(r0 == par[0] && r1 == par[1] && r2 == par[2]) return true;
    /* the same bytes in the other order (implementations differ in how they print the register) */
    return r0 == par[2] && r1 == par[1] && r2 == par[0];
}

/* Embedded LC: 8 x 16 matrix sent column by column; rows 0..6 Hamming(16,11,4), row 7 column parity. 72 LC bits
 * plus a 5-bit checksum (sum of the nine bytes mod 31) in column 10 of rows 2..6. */
static void emb_layout(int idx[77]) {
    int n = 0;
    for(int r = 0; r < 7; r++) {
        const int cols = r < 2 ? 11 : 10;
        for(int c = 0; c < cols; c++)
            idx[n++] = r * 16 + c;
    }
    for(int r = 2; r < 7; r++)
        idx[n++] = r * 16 + 10;
}

static uint8_t lc_checksum(const uint8_t lc72[72]) {
    unsigned sum = 0;
    for(int b = 0; b < 9; b++) {
        unsigned v = 0;
        for(int i = 0; i < 8; i++)
            v = (v << 1) | lc72[b * 8 + i];
        sum += v;
    }
    return (uint8_t)(sum % 31);
}

bool dmr_emb_lc_decode(const uint8_t raw128[128], uint8_t lc72[72]) {
    uint8_t m[128];
    int b = 0;
    for(int a = 0; a < 128; a++) {
        m[b] = raw128[a] & 1;
        b += 16;
        if(b > 127) b -= 127;
    }
    for(int r = 0; r < 7; r++) {
        if(!hamming_fix(&m[r * 16], 11, eq15, 5)) return false;
    }
    for(int c = 0; c < 16; c++) {
        uint8_t par = 0;
        for(int r = 0; r < 8; r++)
            par ^= m[r * 16 + c];
        if(par) return false;
    }
    int idx[77];
    emb_layout(idx);
    for(int i = 0; i < 72; i++)
        lc72[i] = m[idx[i]];
    uint8_t crc = 0;
    for(int i = 72; i < 77; i++)
        crc = (uint8_t)((crc << 1) | m[idx[i]]);
    return crc == lc_checksum(lc72);
}

/* EMB: quadratic residue code QR(16,7,6) (colour code, PI, LCSS + 9 parity bits). Codewords by data value, from
 * MMDVMHost QR1676.cpp (G4KLX, GPL-2.0-or-later). */
static const uint16_t qr1676[128] = {
    0x0000, 0x0273, 0x04E5, 0x0696, 0x09C9, 0x0BBA, 0x0D2C, 0x0F5F, 0x11E2, 0x1391, 0x1507, 0x1774,
    0x182B, 0x1A58, 0x1CCE, 0x1EBD, 0x21B7, 0x23C4, 0x2552, 0x2721, 0x287E, 0x2A0D, 0x2C9B, 0x2EE8,
    0x3055, 0x3226, 0x34B0, 0x36C3, 0x399C, 0x3BEF, 0x3D79, 0x3F0A, 0x411E, 0x436D, 0x45FB, 0x4788,
    0x48D7, 0x4AA4, 0x4C32, 0x4E41, 0x50FC, 0x528F, 0x5419, 0x566A, 0x5935, 0x5B46, 0x5DD0, 0x5FA3,
    0x60A9, 0x62DA, 0x644C, 0x663F, 0x6960, 0x6B13, 0x6D85, 0x6FF6, 0x714B, 0x7338, 0x75AE, 0x77DD,
    0x7882, 0x7AF1, 0x7C67, 0x7E14, 0x804F, 0x823C, 0x84AA, 0x86D9, 0x8986, 0x8BF5, 0x8D63, 0x8F10,
    0x91AD, 0x93DE, 0x9548, 0x973B, 0x9864, 0x9A17, 0x9C81, 0x9EF2, 0xA1F8, 0xA38B, 0xA51D, 0xA76E,
    0xA831, 0xAA42, 0xACD4, 0xAEA7, 0xB01A, 0xB269, 0xB4FF, 0xB68C, 0xB9D3, 0xBBA0, 0xBD36, 0xBF45,
    0xC151, 0xC322, 0xC5B4, 0xC7C7, 0xC898, 0xCAEB, 0xCC7D, 0xCE0E, 0xD0B3, 0xD2C0, 0xD456, 0xD625,
    0xD97A, 0xDB09, 0xDD9F, 0xDFEC, 0xE0E6, 0xE295, 0xE403, 0xE670, 0xE92F, 0xEB5C, 0xEDCA, 0xEFB9,
    0xF104, 0xF377, 0xF5E1, 0xF792, 0xF8CD, 0xFABE, 0xFC28, 0xFE5B,
};

int dmr_emb_decode(const uint8_t emb16[16], uint8_t* value7) {
    uint16_t w = 0;
    for(int i = 0; i < 16; i++)
        w = (uint16_t)((w << 1) | (emb16[i] & 1));
    int best = 0, best_e = 17;
    for(int v = 0; v < 128; v++) {
        const int e = popcount64((uint64_t)(w ^ qr1676[v]));
        if(e < best_e) {
            best_e = e;
            best = v;
        }
    }
    *value7 = (uint8_t)best;
    return best_e;
}

void dmr_emb_encode(uint8_t value7, uint8_t emb16[16]) {
    const uint16_t w = qr1676[value7 & 0x7F];
    for(int i = 0; i < 16; i++)
        emb16[i] = (uint8_t)((w >> (15 - i)) & 1);
}

void dmr_emb_lc_encode(const uint8_t lc72[72], uint8_t raw128[128]) {
    uint8_t m[128];
    memset(m, 0, sizeof(m));
    int idx[77];
    emb_layout(idx);
    for(int i = 0; i < 72; i++)
        m[idx[i]] = lc72[i];
    const uint8_t crc = lc_checksum(lc72);
    for(int i = 0; i < 5; i++)
        m[idx[72 + i]] = (crc >> (4 - i)) & 1;
    for(int r = 0; r < 7; r++)
        hamming_set(&m[r * 16], 11, eq15, 5);
    for(int c = 0; c < 16; c++) {
        uint8_t par = 0;
        for(int r = 0; r < 7; r++)
            par ^= m[r * 16 + c];
        m[7 * 16 + c] = par;
    }
    int b = 0;
    for(int a = 0; a < 128; a++) {
        raw128[a] = m[b];
        b += 16;
        if(b > 127) b -= 127;
    }
}

/* ---------------------------------------------------------------- receiver */

static uint32_t bits_value(const uint8_t* bits, int n) {
    uint32_t v = 0;
    for(int i = 0; i < n; i++)
        v = (v << 1) | bits[i];
    return v;
}

static void bits_to_bytes(const uint8_t* bits, int n, uint8_t* out) {
    for(int i = 0; i < n / 8; i++)
        out[i] = (uint8_t)bits_value(bits + i * 8, 8);
}

static void emit(DmrDecoder* d, DmrEvent* ev) {
    if(d->on_event) d->on_event(ev, d->ctx);
}

static uint8_t slot_ts(const DmrDecoder* d, int si) {
    return (d->source_bs || d->lock_ts) ? (uint8_t)(si + 1) : 0;
}

static void end_call(DmrDecoder* d, int si) {
    DmrSlot* s = &d->slot[si];
    if(!s->active) return;
    DmrEvent ev = s->info;
    ev.type = DmrEventCallEnd;
    ev.ts = slot_ts(d, si);
    ev.cc = s->cc;
    ev.ids_valid = s->ids_valid;
    ev.voice_frames = s->frames;
    ev.ber_permille = s->sync_bits ? (uint16_t)(s->sync_errors * 1000u / s->sync_bits) : 0;
    ev.source_bs = d->source_bs;
    s->active = false;
    s->voice_index = 0xFF;
    emit(d, &ev);
}

static void start_call(DmrDecoder* d, int si, uint8_t cc) {
    DmrSlot* s = &d->slot[si];
    if(s->active) return;
    const bool had_ids = s->ids_valid;
    const DmrEvent keep = s->info;
    memset(s, 0, sizeof(*s));
    s->active = true;
    s->cc = cc;
    s->voice_index = 0xFF;
    s->last_burst = d->bursts;
    if(had_ids) {
        /* the voice LC header came just before the first voice burst */
        s->info = keep;
        s->ids_valid = true;
    }
    d->calls++;
    DmrEvent ev = s->info;
    ev.type = DmrEventCallStart;
    ev.ts = slot_ts(d, si);
    ev.cc = cc;
    ev.ids_valid = s->ids_valid;
    ev.source_bs = d->source_bs;
    emit(d, &ev);
}

static bool parse_lc(const uint8_t lc[9], DmrEvent* ev) {
    ev->flco = lc[0] & 0x3F;
    ev->fid = lc[1];
    ev->service = lc[2];
    ev->dst = ((uint32_t)lc[3] << 16) | ((uint32_t)lc[4] << 8) | lc[5];
    ev->src = ((uint32_t)lc[6] << 16) | ((uint32_t)lc[7] << 8) | lc[8];
    if(ev->flco == 0x00) {
        ev->group = true;
    } else if(ev->flco == 0x03) {
        ev->group = false;
    } else {
        return false; /* not a voice LC (GPS, talker alias ...) */
    }
    return true;
}

static void learn_ids(DmrDecoder* d, int si, const uint8_t lc[9], bool from_header) {
    DmrSlot* s = &d->slot[si];
    DmrEvent ev;
    memset(&ev, 0, sizeof(ev));
    if(!parse_lc(lc, &ev)) return;
    const bool changed = !s->ids_valid || s->info.dst != ev.dst || s->info.src != ev.src ||
                         s->info.group != ev.group;
    s->info.group = ev.group;
    s->info.dst = ev.dst;
    s->info.src = ev.src;
    s->info.flco = ev.flco;
    s->info.fid = ev.fid;
    s->info.service = ev.service;
    s->ids_valid = true;
    if(changed && (s->active || from_header)) {
        ev.type = DmrEventCallInfo;
        ev.ts = slot_ts(d, si);
        ev.cc = s->cc;
        ev.ids_valid = true;
        ev.source_bs = d->source_bs;
        if(s->active) emit(d, &ev);
    }
}

static bool cc_ok(const DmrDecoder* d, uint8_t cc) {
    return d->cc_filter == DMR_CC_ANY || d->cc_filter == cc;
}

static bool ts_ok(const DmrDecoder* d, int si) {
    const uint8_t ts = slot_ts(d, si);
    return d->ts_filter == DMR_TS_ANY || ts == 0 || ts == d->ts_filter;
}

static void voice_frames(DmrDecoder* d, int si, const uint8_t* bits) {
    DmrSlot* s = &d->slot[si];
    uint8_t f[72];
    uint8_t out[DMR_AMBE_BYTES];
    for(int k = 0; k < 3; k++) {
        if(k == 0) {
            memcpy(f, bits, 72);
        } else if(k == 1) {
            memcpy(f, bits + 72, 36);
            memcpy(f + 36, bits + 156, 36);
        } else {
            memcpy(f, bits + 192, 72);
        }
        bits_to_bytes(f, 72, out);
        s->frames++;
        d->frames_total++;
        if(d->voice_enabled && d->on_voice && ts_ok(d, si) && cc_ok(d, s->cc)) {
            d->on_voice(slot_ts(d, si), out, d->ctx);
        }
    }
}

static int classify(uint64_t mid, int* errs) {
    int best = -1, best_e = 49;
    for(int p = 0; p < PatCount; p++) {
        const int e = popcount64((mid ^ patterns[p]) & SYNC_MASK);
        if(e < best_e) {
            best_e = e;
            best = p;
        }
    }
    *errs = best_e;
    return best_e <= TRACK_ERRS ? best : -1;
}

static void handle_data(DmrDecoder* d, int si, const uint8_t* bits, uint8_t cc, uint8_t dt) {
    DmrSlot* s = &d->slot[si];
    uint8_t info[196];
    memcpy(info, bits, 98);
    memcpy(info + 98, bits + 166, 98);
    uint8_t data[96];
    const bool fec_ok = dmr_bptc196_decode(info, data);
    uint8_t lc[12];
    bits_to_bytes(data, 96, lc);

    if(dt == 1 || dt == 2) {
        const uint32_t mask = dt == 1 ? LC_MASK_HEADER : LC_MASK_TERMINATOR;
        bool ok = dmr_rs129_check(lc, mask);
        if(!ok) {
            /* try the data without the Hamming corrections */
            uint8_t m[196], raw[96];
            for(int a = 0; a < 196; a++)
                m[a] = info[(a * 181) % 196];
            bptc_extract(m, raw);
            uint8_t lc2[12];
            bits_to_bytes(raw, 96, lc2);
            if(dmr_rs129_check(lc2, mask)) {
                memcpy(lc, lc2, sizeof(lc));
                ok = true;
            }
        }
        if(!ok) {
            d->lc_bad++;
            if(dt == 2 && s->active) end_call(d, si); /* a terminator ends the call anyway */
            return;
        }
        d->lc_ok++;
        if(dt == 1) {
            if(!cc_ok(d, cc)) return;
            s->cc = cc;
            learn_ids(d, si, lc, true);
            if(!s->active) {
                start_call(d, si, cc);
            }
        } else {
            learn_ids(d, si, lc, false);
            end_call(d, si);
            s->ids_valid = false;
        }
        return;
    }
    if(!fec_ok || !cc_ok(d, cc)) return;
    DmrEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.ts = slot_ts(d, si);
    ev.cc = cc;
    ev.data_type = dt;
    ev.source_bs = d->source_bs;
    if(dt == 3) {
        ev.type = DmrEventCsbk;
        ev.csbk_opcode = lc[0] & 0x3F;
        ev.fid = lc[1];
        ev.dst = ((uint32_t)lc[4] << 16) | ((uint32_t)lc[5] << 8) | lc[6];
        ev.src = ((uint32_t)lc[7] << 16) | ((uint32_t)lc[8] << 8) | lc[9];
        emit(d, &ev);
    } else if(dt == 6) {
        ev.type = DmrEventData;
        ev.dst = ((uint32_t)lc[2] << 16) | ((uint32_t)lc[3] << 8) | lc[4];
        ev.src = ((uint32_t)lc[5] << 16) | ((uint32_t)lc[6] << 8) | lc[7];
        ev.group = (lc[0] & 0x80) != 0;
        emit(d, &ev);
    }
}

static void extract(const DmrDecoder* d, uint32_t start, int perm, uint8_t* all) {
    uint8_t map[4];
    dmr_perm_map(perm, map);
    /* CACH (24 bits before the burst) and the burst, mapped to DMR dibits */
    for(int i = 0; i < 24 + BURST_BITS; i += 2) {
        const uint32_t p = start - 24 + (uint32_t)i;
        const uint8_t b0 = (d->ring[(p >> 3) & 63] >> (7 - (p & 7))) & 1;
        const uint32_t q = p + 1;
        const uint8_t b1 = (d->ring[(q >> 3) & 63] >> (7 - (q & 7))) & 1;
        const uint8_t dib = map[(b0 << 1) | b1];
        all[i] = dib >> 1;
        all[i + 1] = dib & 1;
    }
}

static uint64_t mid_bits(const uint8_t* bits) {
    uint64_t mid = 0;
    for(int i = 0; i < 48; i++)
        mid = (mid << 1) | bits[SYNC_OFFSET + i];
    return mid;
}

static bool bptc_clean(const uint8_t* bits) {
    uint8_t info[196], data[96];
    memcpy(info, bits, 98);
    memcpy(info + 98, bits + 166, 98);
    return dmr_bptc196_decode(info, data);
}

static bool is_data_pat(int pat) {
    return pat == PatBsData || pat == PatMsData || pat == PatTs1Data || pat == PatTs2Data;
}

/* How well a burst at `start` fits: sync errors for a sync burst, EMB errors for a voice burst B..F; 99 = neither. */
static int burst_fit(const DmrDecoder* d, uint32_t start) {
    uint8_t all[24 + BURST_BITS];
    extract(d, start, d->perm, all);
    int errs;
    if(classify(mid_bits(all + 24), &errs) >= 0) return errs;
    uint8_t emb[16], v;
    memcpy(emb, all + 24 + 108, 8);
    memcpy(emb + 8, all + 24 + 148, 8);
    const int e = dmr_emb_decode(emb, &v);
    return e <= 1 ? e + 1 : 99;
}

static void process_burst(DmrDecoder* d, uint32_t start) {
    /* the CC1101 re-times its symbols after a gap (simplex hotspots key up per burst), so a burst can arrive one or
     * two symbols early or late: take the place where sync or EMB fit best */
    if(d->perm_confirmed) {
        int best_shift = 0, best = burst_fit(d, start);
        if(best > 0) {
            static const int8_t shifts[4] = {-2, 2, -4, 4};
            for(int k = 0; k < 4; k++) {
                const int f = burst_fit(d, start + (uint32_t)(int32_t)shifts[k]);
#ifdef DMR_DEBUG
                printf(" try %d -> %d\n", shifts[k], f);
#endif
                if(f < best) {
                    best = f;
                    best_shift = shifts[k];
                }
            }
        }
#ifdef DMR_DEBUG
        printf("fit %d shift %d\n", best, best_shift);
#endif
        if(best_shift) {
            start += (uint32_t)(int32_t)best_shift;
            d->burst_start = start;
            d->slips++;
        }
    }
    uint8_t all[24 + BURST_BITS];
    extract(d, start, d->perm, all);
    int errs;
    int pat = classify(mid_bits(all + 24), &errs);

    if(!d->perm_confirmed && pat >= 0) {
        /* DMR syncs use only the outer symbols, so up to four mappings fit them. A data burst decodes as a clean
         * BPTC block under the right one only; without data bursts (direct mode voice) the CC1101's own mapping
         * (datasheet: 01 -dev, 00 -dev/3, 10 +dev/3, 11 +dev) is taken. */
        for(int c = 0; c < d->cand_count; c++) {
            uint8_t alt[24 + BURST_BITS];
            extract(d, start, d->cand[c], alt);
            int e2;
            const int p2 = classify(mid_bits(alt + 24), &e2);
            if(p2 >= 0 && is_data_pat(p2) && bptc_clean(alt + 24)) {
                d->perm = d->cand[c];
                d->perm_confirmed = true;
                memcpy(all, alt, sizeof(all));
                pat = p2;
                errs = e2;
                break;
            }
        }
        if(!d->perm_confirmed && ++d->perm_votes >= 3) {
            int pick = d->cand[0];
            for(int c = 0; c < d->cand_count; c++)
                if(d->cand[c] == DMR_PERM_CC1101) pick = d->cand[c];
            d->perm = (int8_t)pick;
            d->perm_confirmed = true;
            extract(d, start, d->perm, all);
            pat = classify(mid_bits(all + 24), &errs);
        }
    }
    if(!d->perm_confirmed) {
        d->bursts++;
        if(++d->misses > LOST_BURSTS) dmr_signal_lost(d);
        return;
    }

    const uint8_t* cach = all;
    const uint8_t* bits = all + 24;
    d->bursts++;

    if(pat == PatBsVoice || pat == PatBsData) d->source_bs = true;

    /* time slot */
    int si;
    if(pat == PatTs1Voice || pat == PatTs1Data) {
        si = 0;
        d->lock_ts = 1;
        d->lock_burst = d->bursts;
    } else if(pat == PatTs2Voice || pat == PatTs2Data) {
        si = 1;
        d->lock_ts = 2;
        d->lock_burst = d->bursts;
    } else if(d->source_bs) {
        if(pat == PatBsVoice || pat == PatBsData || !d->bs_ref_valid) {
            si = cach[4]; /* TACT bit TC of a burst with a sync */
            if(pat >= 0) {
                d->bs_ref_valid = true;
                d->bs_ref_slot = (uint8_t)si;
                d->bs_ref_burst = d->bursts;
            }
        } else {
            /* bursts alternate; a noisy CACH (silent slot of a simplex hotspot) must not pick the slot */
            si = (int)((d->bs_ref_slot + (d->bursts - d->bs_ref_burst)) & 1);
        }
    } else {
        /* mobile station: the slot of the last sync burst is slot 0, bursts alternate */
        const uint8_t base = d->lock_ts ? (uint8_t)(d->lock_ts - 1) : 0;
        si = (int)((base + (d->bursts - d->lock_burst)) & 1);
    }
    if(pat == PatMsVoice || pat == PatMsData) {
        d->source_bs = false;
        d->lock_ts = 0;
    d->bs_ref_valid = false;
        d->lock_burst = d->bursts;
        si = 0;
    }
    DmrSlot* s = &d->slot[si];
#ifdef DMR_DEBUG
    printf("burst %lu pat %d errs %d si %d cach4 %d\n", (unsigned long)d->bursts, pat, errs, si, cach[4]);
#endif

    bool useful = false;
    if(pat == PatBsVoice || pat == PatMsVoice || pat == PatTs1Voice || pat == PatTs2Voice) {
        useful = true;
        if(!s->active) {
            /* late entry: colour code comes with the next EMB; until then 0xFF */
            start_call(d, si, s->cc);
        }
        s->voice_index = 0;
        s->emb_frags = 0;
        s->sync_bits += 48;
        s->sync_errors += (uint32_t)errs;
        s->last_burst = d->bursts;
        voice_frames(d, si, bits);
    } else if(pat >= 0) {
        useful = true;
        uint8_t st[20];
        memcpy(st, bits + 98, 10);
        memcpy(st + 10, bits + 156, 10);
        const uint8_t cc = (uint8_t)bits_value(st, 4);
        const uint8_t dt = (uint8_t)bits_value(st + 4, 4);
        handle_data(d, si, bits, cc, dt);
    } else if(s->active && s->voice_index < 5) {
        /* voice burst B..F with EMB and an embedded signalling fragment */
        uint8_t emb[16], ev7 = 0;
        memcpy(emb, bits + 108, 8);
        memcpy(emb + 8, bits + 148, 8);
        const int emb_errs = dmr_emb_decode(emb, &ev7);
        const uint8_t cc = (uint8_t)(ev7 >> 3);
        const uint8_t lcss = ev7 & 3;
        if(emb_errs <= 2 && s->cc > 15) s->cc = cc;
        if(emb_errs <= 2 && cc == s->cc) {
            d->emb_ok++;
            s->voice_index++;
            useful = true;
            s->last_burst = d->bursts;
            const uint8_t* frag = bits + 116;
            if(lcss == 1) {
                s->emb_frags = 0;
            }
            if((lcss == 1 || lcss == 3 || lcss == 2) && s->emb_frags < 4) {
                for(int i = 0; i < 32; i++)
                    s->emb_raw[(s->emb_frags * 32 + i) >> 3] =
                        (uint8_t)((s->emb_raw[(s->emb_frags * 32 + i) >> 3] & ~(0x80 >> ((s->emb_frags * 32 + i) & 7))) |
                                  (frag[i] << (7 - ((s->emb_frags * 32 + i) & 7))));
                s->emb_frags++;
                if(lcss == 2) {
                    if(s->emb_frags == 4) {
                        uint8_t raw[128], lc72[72], lc[9];
                        for(int i = 0; i < 128; i++)
                            raw[i] = (s->emb_raw[i >> 3] >> (7 - (i & 7))) & 1;
                        if(dmr_emb_lc_decode(raw, lc72)) {
                            bits_to_bytes(lc72, 72, lc);
                            d->lc_ok++;
                            learn_ids(d, si, lc, false);
                        } else {
                            d->lc_bad++;
                        }
                    }
                    s->emb_frags = 0;
                }
            }
            voice_frames(d, si, bits);
        } else if(emb_errs <= 2) {
            /* EMB of another colour code: voice is not ours */
            d->emb_bad++;
            s->voice_index = 0xFF;
        } else {
            /* noise (e.g. the silent slot of a simplex hotspot, whose CACH bit is random): not this slot's burst */
            d->emb_bad++;
        }
    }

    /* calls that went quiet */
    for(int k = 0; k < 2; k++) {
        if(d->slot[k].active && d->bursts - d->slot[k].last_burst > CALL_TIMEOUT) end_call(d, k);
    }

    if(useful) {
        d->misses = 0;
    } else if(++d->misses > LOST_BURSTS) {
        dmr_signal_lost(d);
    }
}

static void lock_at(DmrDecoder* d, int perm, uint32_t sync_end) {
    if(perm != d->perm) {
        d->perm_confirmed = false;
        d->perm_votes = 0;
    }
    d->perm = (int8_t)perm;
    d->locked = true;
    d->misses = 0;
    d->bs_ref_valid = false; /* the burst carrying this sync sets it again */
    /* sync_end = bit_pos after the last sync bit; the burst starts SYNC_OFFSET bits before the sync */
    d->burst_start = sync_end - 48 - SYNC_OFFSET;
    d->last_sync_pos = sync_end;
}

static inline void feed_bit(DmrDecoder* d, uint8_t bit) {
    const uint32_t p = d->bit_pos;
    uint8_t* byte = &d->ring[(p >> 3) & 63];
    const uint8_t m = (uint8_t)(0x80 >> (p & 7));
    *byte = bit ? (uint8_t)(*byte | m) : (uint8_t)(*byte & ~m);
    d->shift = (d->shift << 1) | bit;
    d->bit_pos = p + 1;

    if(d->bit_pos < 48) return;
    const uint64_t w = d->shift & SYNC_MASK;

    if(!d->locked) {
        const int first = d->perm_confirmed ? d->perm : 0;
        const int last = d->perm_confirmed ? d->perm : 23;
        int best = -1, best_e = ACQUIRE_ERRS + 1;
        for(int perm = first; perm <= last; perm++) {
            const uint64_t* rp = raw_patterns[perm];
            for(int k = 0; k < PatCount; k++) {
                const int e = popcount64(w ^ rp[k]);
                if(e < best_e) {
                    best_e = e;
                    best = perm;
                }
            }
        }
        if(best >= 0 && (d->cand_perm < 0 || best_e < d->cand_errs)) {
            /* a candidate; the next bits may match better (a sync shifted by one bit can match with an error) */
            d->cand_perm = (int8_t)best;
            d->cand_errs = (uint8_t)best_e;
            d->cand_pos = d->bit_pos;
            d->cand_word = w;
        } else if(d->cand_perm >= 0 && d->bit_pos - d->cand_pos >= 2) {
#ifdef DMR_DEBUG
            printf("lock perm %d errs %d at %lu\n", d->cand_perm, d->cand_errs, (unsigned long)d->cand_pos);
#endif
            d->syncs++;
            if(!d->perm_confirmed) {
                /* every mapping that fits this sync equally well */
                d->cand_count = 0;
                for(int perm = 0; perm < 24 && d->cand_count < 4; perm++) {
                    for(int k = 0; k < PatCount; k++) {
                        if(popcount64(d->cand_word ^ raw_patterns[perm][k]) == d->cand_errs) {
                            d->cand[d->cand_count++] = (int8_t)perm;
                            break;
                        }
                    }
                }
            }
            lock_at(d, d->cand_perm, d->cand_pos);
            d->cand_perm = -1;
        }
        return;
    }

    /* tracking: a sync where none was expected moves the burst grid */
    const uint32_t expected_end = d->burst_start + SYNC_OFFSET + 48;
    if(d->bit_pos != expected_end) {
        const uint64_t* rp = raw_patterns[d->perm];
        for(int k = 0; k < PatCount; k++) {
            if(popcount64(w ^ rp[k]) <= ACQUIRE_ERRS) {
                d->syncs++;
                lock_at(d, d->perm, d->bit_pos);
                break;
            }
        }
    } else {
        d->syncs++;
    }

    if(d->bit_pos - d->burst_start == BURST_BITS + SLIP_BITS) {
        process_burst(d, d->burst_start); /* may move burst_start by a symbol slip */
        d->burst_start += FRAME_BITS;
    }
}

void dmr_feed_bytes(DmrDecoder* d, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        const uint8_t v = data[i];
        for(int b = 7; b >= 0; b--)
            feed_bit(d, (v >> b) & 1);
    }
}

void dmr_signal_lost(DmrDecoder* d) {
    end_call(d, 0);
    end_call(d, 1);
    d->locked = false;
    d->misses = 0;
    d->bs_ref_valid = false;
    /* keep the dibit mapping once found: the CC1101 always maps the same way */
}

void dmr_reset(DmrDecoder* d) {
    const int8_t perm = d->perm;
    const bool confirmed = d->perm_confirmed;
    for(int k = 0; k < 2; k++) {
        d->slot[k].active = false;
        d->slot[k].ids_valid = false;
        d->slot[k].voice_index = 0xFF;
        d->slot[k].cc = 0xFF;
    }
    d->locked = false;
    d->misses = 0;
    d->shift = 0;
    d->bit_pos = 0;
    d->source_bs = false;
    d->lock_ts = 0;
    d->perm = perm;
    d->perm_confirmed = confirmed;
    d->cand_perm = -1;
}

void dmr_init(DmrDecoder* d, DmrEventCallback on_event, DmrVoiceCallback on_voice, void* ctx) {
    build_raw_patterns();
    memset(d, 0, sizeof(*d));
    d->on_event = on_event;
    d->on_voice = on_voice;
    d->ctx = ctx;
    d->cc_filter = DMR_CC_ANY;
    d->ts_filter = DMR_TS_ANY;
    d->voice_enabled = true;
    d->perm = -1;
    dmr_reset(d);
}
