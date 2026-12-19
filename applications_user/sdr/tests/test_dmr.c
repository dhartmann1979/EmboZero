/* Host test of the DMR receiver core: builds a base station stream (two time slots, CACH, Voice LC header,
 * superframes with embedded LC, terminator), maps it to CC1101 dibits, adds an offset and bit errors and checks
 * calls, IDs and AMBE frames. A second run checks late entry (no header). */
#include "../dmr.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXBITS 200000
static uint8_t stream[MAXBITS];
static int nbits;

static void put_bits(const uint8_t* b, int n) {
    for(int i = 0; i < n; i++)
        stream[nbits++] = b[i];
}

static void put_value(uint64_t v, int n) {
    for(int i = n - 1; i >= 0; i--)
        stream[nbits++] = (v >> i) & 1;
}

static void cach(int ts) {
    uint8_t c[24] = {0};
    c[4] = (uint8_t)(ts - 1);
    put_bits(c, 24);
}

static void value_bits(uint64_t v, int n, uint8_t* out) {
    for(int i = 0; i < n; i++)
        out[i] = (v >> (n - 1 - i)) & 1;
}

static void data_burst(int ts, uint8_t cc, uint8_t dt, const uint8_t info196[196]) {
    cach(ts);
    uint8_t st[20] = {0};
    value_bits(cc, 4, st);
    value_bits(dt, 4, st + 4);
    put_bits(info196, 98);
    put_bits(st, 10);
    put_value(DMR_SYNC_BS_DATA, 48);
    put_bits(st + 10, 10);
    put_bits(info196 + 98, 98);
}

static void lc_burst(int ts, uint8_t cc, uint8_t dt, const uint8_t lc9[9]) {
    uint8_t lc[12];
    memcpy(lc, lc9, 9);
    dmr_rs129_parity(lc9, lc + 9);
    const uint32_t mask = dt == 1 ? 0x969696u : 0x999999u;
    lc[9] ^= mask >> 16;
    lc[10] ^= (mask >> 8) & 0xFF;
    lc[11] ^= mask & 0xFF;
    assert(dmr_rs129_check(lc, mask));
    uint8_t bits96[96], info[196];
    for(int i = 0; i < 96; i++)
        bits96[i] = (lc[i / 8] >> (7 - i % 8)) & 1;
    dmr_bptc196_encode(bits96, info);
    data_burst(ts, cc, dt, info);
}

static void idle_burst(int ts) {
    uint8_t data[96], info[196];
    for(int i = 0; i < 96; i++)
        data[i] = (uint8_t)(rand() & 1);
    dmr_bptc196_encode(data, info);
    data_burst(ts, 1, 9, info);
}

/* AMBE frame k of the test: 9 bytes with a recognisable pattern */
static void ambe(int k, uint8_t out[9]) {
    for(int i = 0; i < 9; i++)
        out[i] = (uint8_t)(k * 31 + i * 7 + 1);
}

static void voice_burst(int ts, uint8_t cc, int idx, int* frame_no, const uint8_t emb_raw[128]) {
    cach(ts);
    uint8_t f[3][72];
    for(int k = 0; k < 3; k++) {
        uint8_t a[9];
        ambe((*frame_no)++, a);
        for(int i = 0; i < 72; i++)
            f[k][i] = (a[i / 8] >> (7 - i % 8)) & 1;
    }
    put_bits(f[0], 72);
    put_bits(f[1], 36);
    if(idx == 0) {
        put_value(DMR_SYNC_BS_VOICE, 48);
    } else {
        uint8_t emb[16] = {0};
        /* LCSS: B first (1), C D continuation (3), E last (2), F single (0) */
        const uint8_t lcss = idx == 1 ? 1 : (idx == 4 ? 2 : (idx == 5 ? 0 : 3));
        dmr_emb_encode((uint8_t)((cc << 3) | lcss), emb);
        put_bits(emb, 8);
        uint8_t frag[32] = {0};
        if(idx >= 1 && idx <= 4 && emb_raw) memcpy(frag, emb_raw + (idx - 1) * 32, 32);
        put_bits(frag, 32);
        put_bits(emb + 8, 8);
    }
    put_bits(f[1] + 36, 36);
    put_bits(f[2], 72);
}

/* ------------------------------------------------------------------ checks */

static int starts, infos, ends, voice_count, voice_bad;
static uint32_t last_dst, last_src;
static bool last_group;
static int expect_frame;

static void on_event(const DmrEvent* ev, void* ctx) {
    (void)ctx;
    switch(ev->type) {
    case DmrEventCallStart:
        starts++;
        if(ev->ids_valid) {
            last_dst = ev->dst;
            last_src = ev->src;
            last_group = ev->group;
        }
        printf("  start TS%u CC%u %s %lu <- %lu\n", ev->ts, ev->cc, ev->group ? "TG" : "PC",
               (unsigned long)ev->dst, (unsigned long)ev->src);
        break;
    case DmrEventCallInfo:
        infos++;
        last_dst = ev->dst;
        last_src = ev->src;
        last_group = ev->group;
        printf("  info  TS%u %s %lu <- %lu\n", ev->ts, ev->group ? "TG" : "PC", (unsigned long)ev->dst,
               (unsigned long)ev->src);
        break;
    case DmrEventCallEnd:
        ends++;
        printf("  end   TS%u frames %lu ber %u\n", ev->ts, (unsigned long)ev->voice_frames, ev->ber_permille);
        break;
    default:
        break;
    }
}

static void on_voice(uint8_t ts, const uint8_t frame[9], void* ctx) {
    (void)ctx;
    if(ts != 1) { printf("ts=%u\n", ts); exit(1); }
    uint8_t want[9];
    ambe(expect_frame++, want);
    if(memcmp(want, frame, 9)) voice_bad++;
    voice_count++;
}

/* simplex hotspot: the other slot is silence (noise), the receiver may re-time by a symbol after every gap */
static bool simplex;
static void other_slot(void) {
    if(!simplex) {
        idle_burst(2);
        return;
    }
    const int r = rand() % 6;
    const int n = 288 + (r == 0 ? 2 : (r == 1 ? -2 : 0));
    for(int i = 0; i < n; i++)
        stream[nbits++] = (uint8_t)(rand() & 1);
}

static void build(bool header, const uint8_t lc9[9], int superframes) {
    nbits = 0;
    /* noise and an odd bit offset */
    for(int i = 0; i < 37; i++)
        stream[nbits++] = (uint8_t)(rand() & 1);
    int frame_no = 0;
    uint8_t lc72[72], emb_raw[128];
    for(int i = 0; i < 72; i++)
        lc72[i] = (lc9[i / 8] >> (7 - i % 8)) & 1;
    dmr_emb_lc_encode(lc72, emb_raw);
    uint8_t check[72];
    assert(dmr_emb_lc_decode(emb_raw, check));
    assert(!memcmp(check, lc72, 72));

    for(int i = 0; i < 4; i++) {
        other_slot();
        if(header) {
            lc_burst(1, 1, 1, lc9);
        } else {
            idle_burst(1);
        }
    }
    for(int sf = 0; sf < superframes; sf++) {
        for(int idx = 0; idx < 6; idx++) {
            other_slot();
            voice_burst(1, 1, idx, &frame_no, emb_raw);
        }
    }
    other_slot();
    lc_burst(1, 1, 2, lc9);
    for(int i = 0; i < 6; i++)
        idle_burst(i & 1 ? 1 : 2);
}

static void run(int perm, int errors) {
    /* the CC1101 dibits: inverse of the mapping the decoder must find */
    uint8_t map[4], inv[4];
    dmr_perm_map(perm, map);
    for(int r = 0; r < 4; r++)
        inv[map[r]] = (uint8_t)r;
    const int off = 37; /* dibits are aligned to the stream start after the noise */
    for(int i = off; i + 1 < nbits; i += 2) {
        const uint8_t dib = (uint8_t)((stream[i] << 1) | stream[i + 1]);
        const uint8_t raw = inv[dib];
        stream[i] = raw >> 1;
        stream[i + 1] = raw & 1;
    }
    for(int e = 0; e < errors; e++)
        stream[off + 2000 + rand() % (nbits - off - 4000)] ^= 1;

    static uint8_t bytes[MAXBITS / 8 + 1];
    memset(bytes, 0, sizeof(bytes));
    for(int i = 0; i < nbits; i++)
        if(stream[i]) bytes[i / 8] |= (uint8_t)(0x80 >> (i % 8));

    static DmrDecoder d;
    dmr_init(&d, on_event, on_voice, NULL);
    starts = infos = ends = voice_count = voice_bad = 0;
    expect_frame = 0;
    last_dst = last_src = 0;
    /* feed in FIFO-sized chunks */
    for(int i = 0; i < (nbits + 7) / 8; i += 37)
        dmr_feed_bytes(&d, bytes + i, (size_t)((nbits + 7) / 8 - i < 37 ? (nbits + 7) / 8 - i : 37));
    printf("  perm %d (found %d), syncs %lu, LC ok %lu bad %lu, voice %d (bad %d)\n", perm, d.perm,
           (unsigned long)d.syncs, (unsigned long)d.lc_ok, (unsigned long)d.lc_bad, voice_count, voice_bad);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    srand(7);
    /* group call TG 262 from 2621234 */
    const uint8_t lc[9] = {0x00, 0x00, 0x00, 0x00, 0x01, 0x06, 0x27, 0xFF, 0x32};

    printf("DMR: with Voice LC header, 2 superframes\n");
    build(true, lc, 2);
    run(13, 0);
    assert(starts == 1 && ends == 1);
    assert(last_group && last_dst == 262 && last_src == 0x27FF32);
    assert(voice_count == 36 && voice_bad == 0);

    printf("DMR: late entry (embedded LC), 3 superframes, bit errors\n");
    build(false, lc, 3);
    run(16, 12);
    assert(starts == 1 && ends == 1);
    assert(infos >= 1 && last_dst == 262 && last_src == 0x27FF32);
    assert(voice_count >= 50);

    printf("DMR: simplex hotspot (one slot, symbol slips after gaps), 4 superframes\n");
    simplex = true;
    build(true, lc, 4);
    run(16, 6);
    simplex = false;
    assert(starts == 1 && ends == 1);
    assert(last_dst == 262 && last_src == 0x27FF32);
    printf("  voice %d of 72\n", voice_count);
    assert(voice_count >= 60);

    printf("DMR: BPTC corrects single errors\n");
    {
        uint8_t in[96], enc[196], out[96];
        for(int i = 0; i < 96; i++)
            in[i] = (uint8_t)(rand() & 1);
        dmr_bptc196_encode(in, enc);
        enc[50] ^= 1;
        enc[123] ^= 1;
        assert(dmr_bptc196_decode(enc, out));
        assert(!memcmp(in, out, 96));
    }
    printf("dmr: ok\n");
    return 0;
}
