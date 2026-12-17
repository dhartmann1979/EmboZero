/* Host test: encode POCSAG transmissions, slice them into runs, decode. */
#include "../pocsag.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t bits_out[20000];
static size_t nbits;

static void put_cw(uint32_t cw) {
    for(int b = 31; b >= 0; b--) bits_out[nbits++] = (cw >> b) & 1;
}

/* codeword list -> batches (address placed in its frame) */
static void encode(uint32_t ric, int func, const uint32_t* data, int ndata) {
    nbits = 0;
    for(int i = 0; i < 576; i++) bits_out[nbits++] = (i & 1) ? 0 : 1; /* preamble 1010.. */
    uint32_t cws[512];
    int n = 0;
    int frame = ric & 7;
    for(int i = 0; i < frame * 2; i++) cws[n++] = POCSAG_IDLE;
    cws[n++] = pocsag_bch_encode(((ric >> 3) << 2) | (uint32_t)func);
    for(int i = 0; i < ndata; i++) cws[n++] = pocsag_bch_encode((1u << 20) | data[i]);
    cws[n++] = POCSAG_IDLE;
    while(n % 16) cws[n++] = POCSAG_IDLE;
    for(int i = 0; i < n; i++) {
        if(i % 16 == 0) put_cw(POCSAG_SYNC);
        put_cw(cws[i]);
    }
}

static int numeric_words(const char* digits, uint32_t* out) {
    const char* tab = "0123456789*U -)(";
    int nd = strlen(digits), nw = 0;
    for(int i = 0; i < nd || i % 5; i++) {
        int v = i < nd ? (int)(strchr(tab, digits[i]) - tab) : 12; /* space pad */
        int rev = ((v & 1) << 3) | ((v & 2) << 1) | ((v & 4) >> 1) | ((v & 8) >> 3);
        if(i % 5 == 0) out[nw++] = 0;
        out[nw - 1] |= (uint32_t)rev << (16 - (i % 5) * 4);
    }
    return nw;
}

static int alpha_words(const char* text, uint32_t* out) {
    int nbit = 0;
    uint32_t stream[400];
    int len = strlen(text);
    for(int i = 0; i <= len; i++) {
        int c = i < len ? text[i] : 0x04;
        for(int b = 0; b < 7; b++) stream[nbit++] = (c >> b) & 1;
    }
    int nw = (nbit + 19) / 20;
    for(int w = 0; w < nw; w++) {
        out[w] = 0;
        for(int b = 0; b < 20; b++) {
            int idx = w * 20 + b;
            uint32_t bit = idx < nbit ? stream[idx] : 0;
            out[w] |= bit << (19 - b);
        }
    }
    return nw;
}

static PocsagMessage got[8];
static int ngot;
static void cb(const PocsagMessage* m, void* ctx) {
    (void)ctx;
    got[ngot++] = *m;
}

static void play(PocsagDecoder* d, int baud, int invert, int jitter_pct, int flips) {
    /* random bit errors */
    /* two bit errors in each of `flips` different codewords after the sync */
    for(int i = 0; i < flips; i++) {
        size_t cw = 576 + 32 + (size_t)(i * 3) * 32;
        bits_out[cw + 1 + rand() % 15] ^= 1;
        bits_out[cw + 17 + rand() % 14] ^= 1;
    }
    double period = 1e6 / baud;
    pocsag_feed(d, 0, 50000); /* noise gap before */
    size_t i = 0;
    while(i < nbits) {
        size_t j = i;
        while(j < nbits && bits_out[j] == bits_out[i]) j++;
        double dur = (j - i) * period;
        dur *= 1.0 + ((rand() % (2 * jitter_pct + 1)) - jitter_pct) / 100.0 / (j - i);
        pocsag_feed(d, bits_out[i] ^ invert, (uint32_t)dur);
        i = j;
    }
    pocsag_feed(d, 0, 100000);
    pocsag_flush(d);
}

int main(void) {
    PocsagDecoder d;
    srand(1);
    uint32_t w[100];
    int bauds[3] = {512, 1200, 2400};

    /* BCH: every 1- and 2-bit error is repaired */
    uint32_t ref = pocsag_bch_encode(0x12345);
    for(int i = 1; i < 32; i++)
        for(int j = i; j < 32; j++) {
            uint32_t c = ref ^ (1u << i) ^ (i != j ? (1u << j) : 0);
            int r = pocsag_bch_correct(&c);
            assert(r >= 1 && (c >> 1) == (ref >> 1));
        }

    for(int bi = 0; bi < 3; bi++)
        for(int inv = 0; inv < 2; inv++) {
            pocsag_init(&d, cb, NULL);
            ngot = 0;
            int nw = numeric_words("0123456789-U", w);
            encode(1234567, 0, w, nw);
            play(&d, bauds[bi], inv, 8, 0);
            assert(ngot == 1);
            assert(got[0].address == 1234567);
            assert(got[0].baud == bauds[bi]);
            assert(!got[0].alpha);
            if(strcmp(got[0].text, "0123456789-U")) {
                printf("numeric got '%s'\n", got[0].text);
                return 1;
            }

            pocsag_init(&d, cb, NULL);
            ngot = 0;
            nw = alpha_words("Einsatz: Brand Kueche {} Hauptstr. 12", w);
            encode(208, 3, w, nw);
            play(&d, bauds[bi], inv, 8, 4);
            assert(ngot == 1);
            assert(got[0].address == 208 && got[0].function == 3 && got[0].alpha);
            if(strcmp(got[0].text, "Einsatz: Brand Kueche aeue Hauptstr. 12")) {
                printf("alpha got '%s'\n", got[0].text);
                return 1;
            }
            assert(got[0].corrected >= 4);

            /* tone only */
            pocsag_init(&d, cb, NULL);
            ngot = 0;
            encode(77, 1, w, 0);
            play(&d, bauds[bi], inv, 5, 0);
            assert(ngot == 1 && got[0].tone_only && got[0].address == 77);
        }

    /* pure noise produces nothing */
    pocsag_init(&d, cb, NULL);
    ngot = 0;
    for(int i = 0; i < 200000; i++) pocsag_feed(&d, i & 1, 50 + rand() % 3000);
    pocsag_flush(&d);
    printf("noise messages: %d\n", ngot);
    assert(ngot == 0);
    printf("pocsag: OK\n");
    return 0;
}
