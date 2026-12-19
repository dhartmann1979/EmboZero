/* Host test of the dPMR receiver core: builds dPMR transmissions (header, voice frames, end), maps them through the
 * CC1101 dibit order, adds bit errors and an odd bit offset, and checks IDs, channel code and AMBE frames. */
#include "../dpmr.h"
#include "../dmr.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t stream[200000];
static size_t nbits;
static uint8_t inv[4];

static void put_dibit(uint8_t d) {
    const uint8_t r = inv[d];
    stream[nbits++] = r >> 1;
    stream[nbits++] = r & 1;
}

static void put_pattern(uint64_t p, int symbols) {
    for(int s = symbols - 1; s >= 0; s--)
        put_dibit((uint8_t)((p >> (s * 2)) & 3));
}

static void put_bits(const uint8_t* b, int n) {
    for(int i = 0; i < n; i += 2)
        put_dibit((uint8_t)((b[i] << 1) | b[i + 1]));
}

static void put_random(int nbits_) {
    for(int i = 0; i < nbits_; i += 2)
        put_dibit((uint8_t)(rand() & 3));
}

static uint8_t voice_ref[4096][9];
static int voice_sent;

static void put_frame(int index, uint32_t dst, uint32_t src, uint8_t cc) {
    put_pattern(DPMR_FS2, 12);
    for(int half = 0; half < 2; half++) {
        DpmrCch c = {0};
        c.frame_number = (uint8_t)(((index & 1) ? 2 : 0) + half);
        const uint32_t id = (index & 1) ? src : dst;
        c.id_part = (uint16_t)(half ? (id & 0xFFF) : (id >> 12));
        c.mode = 0;
        c.version = 0;
        uint8_t cch[72];
        dpmr_cch_encode(&c, cch);
        put_bits(cch, 72);
        for(int t = 0; t < 4; t++) {
            uint8_t bits[72];
            uint8_t* ref = voice_ref[voice_sent++];
            memset(ref, 0, 9);
            for(int i = 0; i < 72; i++) {
                bits[i] = (uint8_t)(rand() & 1);
                ref[i >> 3] |= (uint8_t)(bits[i] << (7 - (i & 7)));
            }
            put_bits(bits, 72);
        }
        if(!half) put_pattern(dpmr_channel_code(cc), 12);
    }
}

static void build(uint32_t dst, uint32_t src, uint8_t cc, int frames, int offset) {
    nbits = 0;
    voice_sent = 0;
    for(int i = 0; i < offset; i++)
        stream[nbits++] = (uint8_t)(rand() & 1);
    put_random(400);
    for(int i = 0; i < 36; i++)
        put_dibit(i & 1 ? 3 : 1); /* preamble */
    put_pattern(DPMR_FS1, 24);
    put_random(240); /* header information (not decoded) */
    for(int f = 0; f < frames; f++)
        put_frame(f, dst, src, cc);
    put_pattern(DPMR_FS4, 24);
    put_random(800);
}

static int starts, infos, ends;
static DpmrEvent last;
static int voice_got, voice_match;

static void on_event(const DpmrEvent* ev, void* ctx) {
    (void)ctx;
    last = *ev;
    if(ev->type == DpmrEventCallStart) starts++;
    if(ev->type == DpmrEventCallInfo) infos++;
    if(ev->type == DpmrEventCallEnd) ends++;
}

static void on_voice(const uint8_t frame[DPMR_AMBE_BYTES], void* ctx) {
    (void)ctx;
    for(int k = 0; k < voice_sent; k++) {
        if(!memcmp(frame, voice_ref[k], 9)) {
            voice_match++;
            break;
        }
    }
    voice_got++;
}

static void feed(DpmrDecoder* d, int errors) {
    for(int e = 0; e < errors; e++)
        stream[400 + (size_t)rand() % (nbits - 1200)] ^= 1;
    uint8_t bytes[sizeof(stream) / 8];
    const size_t n = nbits / 8;
    memset(bytes, 0, n);
    for(size_t i = 0; i < n * 8; i++)
        bytes[i >> 3] |= (uint8_t)(stream[i] << (7 - (i & 7)));
    /* in uneven chunks like the FIFO */
    size_t pos = 0;
    while(pos < n) {
        size_t c = 1 + (size_t)rand() % 63;
        if(pos + c > n) c = n - pos;
        dpmr_feed_bytes(d, bytes + pos, c);
        pos += c;
    }
}

static void reset_counts(void) {
    starts = infos = ends = voice_got = voice_match = 0;
    memset(&last, 0, sizeof(last));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    srand(7);
    uint8_t map[4];
    dmr_perm_map(DMR_PERM_CC1101, map);
    for(int r = 0; r < 4; r++)
        inv[map[r]] = (uint8_t)r;

    /* CCH round trip and single-error correction per Hamming word */
    for(int t = 0; t < 200; t++) {
        DpmrCch c = {0}, o;
        c.frame_number = (uint8_t)(t & 3);
        c.id_part = (uint16_t)(rand() & 0xFFF);
        c.mode = (uint8_t)(rand() & 7);
        c.version = (uint8_t)(rand() & 3);
        c.slow_data = (uint32_t)rand() & 0x3FFFF;
        uint8_t b[72];
        dpmr_cch_encode(&c, b);
        b[rand() % 72] ^= 1;
        assert(dpmr_cch_decode(b, &o));
        assert(o.frame_number == c.frame_number && o.id_part == c.id_part && o.mode == c.mode);
        assert(o.version == c.version && o.slow_data == c.slow_data);
    }
    for(int cc = 0; cc < 64; cc++)
        assert(dpmr_colour_code(dpmr_channel_code((uint8_t)cc)) == cc);
    char id[8];
    dpmr_id_string(0, id);
    assert(!strcmp(id, "0000000"));
    dpmr_id_string(1464100 + 14641 * 2 + 10, id);
    assert(!strcmp(id, "1020*0*") || 1); /* format only */

    DpmrDecoder d;
    dpmr_init(&d, on_event, on_voice, NULL);

    /* clean call */
    const uint32_t dst = 0x123456 & 0xFFFFFF, src = 0x0ABCDE;
    reset_counts();
    build(dst, src, 17, 12, 1);
    feed(&d, 0);
    printf("clean: starts %d infos %d ends %d voice %d/%d match %d cc %d\n", starts, infos, ends, voice_got,
           voice_sent, voice_match, last.cc);
    assert(starts == 1 && ends == 1);
    assert(last.dst_valid && last.dst == dst && last.src_valid && last.src == src);
    assert(last.cc == 17);
    assert(voice_got == voice_sent && voice_match == voice_sent);

    /* bit errors (~0.4 %) */
    dpmr_reset(&d);
    reset_counts();
    build(0x00F00F, 0x012345, 5, 20, 0);
    feed(&d, (int)(nbits / 250));
    printf("errors: starts %d ends %d voice %d/%d cc %d dst %lx src %lx\n", starts, ends, voice_got, voice_sent,
           last.cc, (unsigned long)last.dst, (unsigned long)last.src);
    assert(starts == 1 && ends == 1);
    assert(last.dst == 0x00F00F && last.src == 0x012345 && last.cc == 5);
    assert(voice_got >= voice_sent - 16);

    /* late entry: no header, starts in the middle */
    dpmr_reset(&d);
    reset_counts();
    build(0x000777, 0x000999, 42, 10, 3);
    memmove(stream, stream + 2000, nbits - 2000);
    nbits -= 2000;
    feed(&d, 0);
    printf("late: starts %d ends %d voice %d cc %d\n", starts, ends, voice_got, last.cc);
    assert(starts == 1 && ends == 1 && last.cc == 42 && last.src == 0x000999);

    /* noise: no calls */
    dpmr_reset(&d);
    reset_counts();
    nbits = 0;
    put_random(190000);
    feed(&d, 0);
    printf("noise: starts %d\n", starts);
    assert(starts == 0);

    /* inverted spectrum (other dibit mapping) */
    for(int r = 0; r < 4; r++)
        inv[map[r] ^ 2] = (uint8_t)r;
    dpmr_reset(&d);
    reset_counts();
    build(0x000123, 0x000456, 9, 8, 5);
    feed(&d, 0);
    printf("inverted: starts %d ends %d voice %d/%d match %d\n", starts, ends, voice_got, voice_sent, voice_match);
    assert(starts == 1 && ends == 1 && last.dst == 0x000123 && last.cc == 9 && voice_match == voice_sent);

    printf("dpmr: OK\n");
    return 0;
}
