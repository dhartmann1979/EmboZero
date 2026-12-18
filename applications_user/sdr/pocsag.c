/* POCSAG decoder, see pocsag.h. */
#include "pocsag.h"

#include <string.h>

#define BCH_POLY       0x769u /* x^10+x^9+x^8+x^6+x^5+x^3+1 */
#define MAX_RUN_BITS   40 /* longer runs: carrier lost */
#define HUNT_SYNC_ERR  1
#define BATCH_SYNC_ERR 3

static const uint16_t lane_baud[3] = {512, 1200, 2400};

static int popcount32(uint32_t v) {
    int n = 0;
    while(v) {
        v &= v - 1;
        n++;
    }
    return n;
}

/* Remainder of a 31-bit polynomial (bit 30 = highest) modulo the generator. */
static uint32_t bch_rem(uint32_t v) {
    for(int bit = 30; bit >= 10; bit--) {
        if(v & (1u << bit)) v ^= BCH_POLY << (bit - 10);
    }
    return v & 0x3FFu;
}

static uint32_t syndrome(uint32_t cw) {
    return bch_rem(cw >> 1);
}

uint32_t pocsag_bch_encode(uint32_t data21) {
    data21 &= 0x1FFFFFu;
    uint32_t cw = (data21 << 11) | (bch_rem(data21 << 10) << 1);
    if(popcount32(cw) & 1) cw |= 1u;
    return cw;
}

/* Syndromes of the single-bit errors at codeword bits 31..1. */
static uint32_t single_syn(int bit) {
    return syndrome(1u << bit);
}

int pocsag_bch_correct(uint32_t* cw) {
    const uint32_t s = syndrome(*cw);
    if(s == 0) return 0;
    for(int i = 1; i < 32; i++) {
        if(single_syn(i) == s) {
            *cw ^= 1u << i;
            return 1;
        }
    }
    for(int i = 1; i < 32; i++) {
        const uint32_t si = single_syn(i);
        for(int j = i + 1; j < 32; j++) {
            if((si ^ single_syn(j)) == s) {
                *cw ^= (1u << i) | (1u << j);
                return 2;
            }
        }
    }
    return -1;
}

/* ---------------------------------------------------------------- output */

static const char numeric_chars[] = "0123456789*U -)(";

static void text_put(char* out, size_t* n, const char* s) {
    while(*s && *n + 1 < POCSAG_TEXT) out[(*n)++] = *s++;
    out[*n] = '\0';
}

static void decode_numeric(const PocsagLane* l, char* out) {
    size_t n = 0;
    out[0] = '\0';
    for(uint16_t c = 0; c < l->data_count; c++) {
        const uint32_t d = l->data[c];
        for(int digit = 0; digit < 5; digit++) {
            const uint32_t nib = (d >> (16 - digit * 4)) & 0xF;
            /* transmitted LSB first: reverse the nibble */
            const uint32_t v = ((nib & 1) << 3) | ((nib & 2) << 1) | ((nib & 4) >> 1) |
                               ((nib & 8) >> 3);
            char s[2] = {l->data_bad[c] ? '?' : numeric_chars[v], 0};
            text_put(out, &n, s);
        }
    }
    /* trailing spaces are padding */
    while(n > 0 && out[n - 1] == ' ') out[--n] = '\0';
}

/* 7-bit alphanumeric, LSB first, packed over the 20 data bits of every
 * codeword. German national variant (DIN 66003) for [ \ ] { | } ~.
 * Returns the share of printable characters in percent. */
static int decode_alpha(const PocsagLane* l, char* out) {
    size_t n = 0;
    int total = 0, printable = 0;
    uint8_t ch = 0, bits = 0;
    out[0] = '\0';
    for(uint16_t c = 0; c < l->data_count; c++) {
        for(int b = 19; b >= 0; b--) {
            ch |= ((l->data[c] >> b) & 1) << bits;
            if(++bits < 7) continue;
            bits = 0;
            const uint8_t v = ch;
            ch = 0;
            if(v == 0 || v == 0x03 || v == 0x04 || v == 0x17) continue; /* NUL ETX EOT ETB */
            total++;
            char s[3] = {0};
            switch(v) {
            case '[':
                text_put(out, &n, "Ae");
                printable++;
                continue;
            case '\\':
                text_put(out, &n, "Oe");
                printable++;
                continue;
            case ']':
                text_put(out, &n, "Ue");
                printable++;
                continue;
            case '{':
                text_put(out, &n, "ae");
                printable++;
                continue;
            case '|':
                text_put(out, &n, "oe");
                printable++;
                continue;
            case '}':
                text_put(out, &n, "ue");
                printable++;
                continue;
            case '~':
                text_put(out, &n, "ss");
                printable++;
                continue;
            default:
                break;
            }
            if(v == '\n' || v == '\r') {
                s[0] = ' ';
                printable++;
            } else if(v >= 0x20 && v < 0x7F) {
                s[0] = (char)v;
                printable++;
            } else {
                s[0] = '.';
            }
            text_put(out, &n, s);
        }
    }
    while(n > 0 && out[n - 1] == ' ') out[--n] = '\0';
    return total ? printable * 100 / total : 0;
}

static void lane_emit(PocsagDecoder* d, PocsagLane* l) {
    if(!l->msg_open) return;
    l->msg_open = false;

    PocsagMessage msg;
    memset(&msg, 0, sizeof(msg));
    msg.address = l->msg_address;
    msg.function = l->msg_function;
    msg.baud = l->baud;
    msg.corrected = l->msg_corrected;
    msg.broken = l->msg_broken;

    if(l->data_count == 0) {
        msg.tone_only = true;
    } else {
        char alpha[POCSAG_TEXT];
        const int share = decode_alpha(l, alpha);
        bool use_alpha;
        if(l->msg_function == 3) {
            use_alpha = true;
        } else if(l->msg_function == 0) {
            use_alpha = l->data_count >= 3 && share >= 95;
        } else {
            use_alpha = share >= 90;
        }
        msg.alpha = use_alpha;
        if(use_alpha) {
            memcpy(msg.text, alpha, sizeof(msg.text));
        } else {
            decode_numeric(l, msg.text);
        }
    }
    l->data_count = 0;
    d->messages++;
    if(d->cb) d->cb(&msg, d->ctx);
}

/* ------------------------------------------------------------- codewords */

static void lane_codeword(PocsagDecoder* d, PocsagLane* l, uint32_t cw) {
    const uint8_t frame = l->cw_index / 2;
    const int fixed = pocsag_bch_correct(&cw);

    if(fixed >= 0 && cw == POCSAG_IDLE) {
        lane_emit(d, l);
        return;
    }
    if(fixed >= 0 && !(cw & 0x80000000u)) {
        /* address codeword: starts a new message */
        lane_emit(d, l);
        l->msg_open = true;
        l->msg_address = (((cw >> 13) & 0x3FFFFu) << 3) | frame;
        l->msg_function = (cw >> 11) & 3;
        l->msg_corrected = fixed > 0 ? 1 : 0;
        l->msg_broken = 0;
        l->data_count = 0;
        return;
    }
    if(!l->msg_open) return; /* data without a known address */
    if(l->data_count >= POCSAG_MAX_DATA_CW) {
        lane_emit(d, l);
        return;
    }
    l->data[l->data_count] = (cw >> 11) & 0xFFFFFu;
    l->data_bad[l->data_count] = fixed < 0;
    l->data_count++;
    if(fixed > 0) l->msg_corrected++;
    if(fixed < 0) {
        l->msg_broken++;
        /* too many broken codewords: the batch is noise */
        if(l->msg_broken > 4) {
            l->msg_open = false;
            l->data_count = 0;
        }
    }
}

static void lane_lost(PocsagDecoder* d, PocsagLane* l) {
    lane_emit(d, l);
    if(d->active_lane == (int8_t)(l - d->lane)) d->active_lane = -1;
    l->state = PocsagHunt;
    l->shift = 0;
    l->cw_bits = 0;
    l->sync_bits = 0;
}

static void lane_bit(PocsagDecoder* d, PocsagLane* l, bool raw) {
    switch(l->state) {
    case PocsagHunt:
        l->shift = (l->shift << 1) | (raw ? 1u : 0u);
        if(popcount32(l->shift ^ POCSAG_SYNC) <= HUNT_SYNC_ERR) {
            l->inverted = false;
        } else if(popcount32(~l->shift ^ POCSAG_SYNC) <= HUNT_SYNC_ERR) {
            l->inverted = true;
        } else {
            break;
        }
        /* another lane is already decoding this transmission */
        if(d->active_lane >= 0 && d->active_lane != (int8_t)(l - d->lane)) break;
        d->active_lane = (int8_t)(l - d->lane);
        d->batches++;
        l->state = PocsagBatch;
        l->cw = 0;
        l->cw_bits = 0;
        l->cw_index = 0;
        break;
    case PocsagBatch: {
        const bool bit = raw ^ l->inverted;
        l->cw = (l->cw << 1) | (bit ? 1u : 0u);
        if(++l->cw_bits < 32) break;
        lane_codeword(d, l, l->cw);
        l->cw = 0;
        l->cw_bits = 0;
        if(++l->cw_index >= 16) {
            l->state = PocsagNextSync;
            l->shift = 0;
            l->sync_bits = 0;
        }
        break;
    }
    case PocsagNextSync: {
        const bool bit = raw ^ l->inverted;
        l->shift = (l->shift << 1) | (bit ? 1u : 0u);
        if(++l->sync_bits < 32) break;
        if(popcount32(l->shift ^ POCSAG_SYNC) <= BATCH_SYNC_ERR) {
            d->batches++;
            l->state = PocsagBatch;
            l->cw = 0;
            l->cw_bits = 0;
            l->cw_index = 0;
        } else {
            lane_lost(d, l);
        }
        break;
    }
    }
}

/* ----------------------------------------------------------------- public */

void pocsag_init(PocsagDecoder* d, PocsagCallback cb, void* ctx) {
    memset(d, 0, sizeof(*d));
    d->cb = cb;
    d->ctx = ctx;
    pocsag_reset(d);
}

void pocsag_reset(PocsagDecoder* d) {
    for(int i = 0; i < 3; i++) {
        PocsagLane* l = &d->lane[i];
        memset(l, 0, sizeof(*l));
        l->baud = lane_baud[i];
        l->period_ns = 1000000000u / lane_baud[i];
        l->state = PocsagHunt;
    }
    d->active_lane = -1;
}

void pocsag_feed(PocsagDecoder* d, bool level, uint32_t duration_us) {
    for(int i = 0; i < 3; i++) {
        if(d->lane_mask && !(d->lane_mask & (1u << i))) continue;
        PocsagLane* l = &d->lane[i];
        const uint64_t ns = (uint64_t)duration_us * 1000u;
        uint32_t bits = (uint32_t)((ns + l->period_ns / 2) / l->period_ns);
        if(bits == 0) continue; /* glitch shorter than half a bit */
        if(bits > MAX_RUN_BITS) {
            if(l->state != PocsagHunt) lane_lost(d, l);
            l->shift = 0;
            continue;
        }
        while(bits--) lane_bit(d, l, level);
    }
}

void pocsag_flush(PocsagDecoder* d) {
    for(int i = 0; i < 3; i++) lane_lost(d, &d->lane[i]);
}
