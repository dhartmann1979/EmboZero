/* FRN for Embo Zero: speaker and microphone.
 *
 *   out thread  owns the speaker (I2S, 44.1 kHz). Plays received packets (8 kHz, 200 ms each) from a small ring with
 *               one packet of pre-buffer, upsampled with volume, plus short beeps.
 *   in thread   owns the PDM microphone. While PTT is down it records 16 kHz, filters to 8 kHz, applies gain/AGC,
 *               encodes 1600 samples into one 325-byte GSM packet (WAV49) and hands it to the client. */
#include "frn_audio.h"
#include "frn_dsp.h"

#include <furi.h>
#include <furi_hal_speaker.h>
#include <furi_hal_mic.h>
#include <gsm.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RING 6
#define OUT_CHUNK_IN 80 /* 10 ms at 8 kHz */

typedef enum {
    BeepNone,
    BeepGrant,
    BeepDenied,
    BeepConnect,
    BeepRoger,
} BeepKind;

struct FrnAudio {
    FrnAudioTxCb tx_cb;
    void* tx_ctx;

    /* receive ring */
    int16_t* ring; /* RING * FRN_PACKET_SAMPLES */
    volatile uint8_t head, tail, count;
    FuriMutex* ring_lock;
    FuriSemaphore* ring_sem;
    volatile bool rx_stream;
    volatile uint8_t beep;
    volatile float volume;
    volatile float rx_db;

    /* transmit */
    volatile bool ptt;
    volatile float tx_gain_db;
    volatile bool agc;
    volatile bool roger;
    volatile float tx_db;
    volatile bool mic_ok;

    volatile bool run;
    FuriThread* out;
    FuriThread* in;
};

/* ------------------------------------------------------------------ out */

static void play(FrnAudio* a, FrnUpsampler* up, const int16_t* pcm, size_t n) {
    int16_t out[OUT_CHUNK_IN * 6 + 4];
    const float v = a->volume;
    const float gain = 2.0f * v * v; /* 100 % = +6 dB, perceptually smooth */
    for(size_t i = 0; i < n && a->run; i += OUT_CHUNK_IN) {
        const size_t k = n - i < OUT_CHUNK_IN ? n - i : OUT_CHUNK_IN;
        const size_t m = frn_up_run(up, pcm + i, k, out, sizeof(out) / sizeof(out[0]), gain);
        if(!furi_hal_speaker_write_pcm(out, m)) break;
    }
}

static void play_beep(FrnAudio* a, FrnUpsampler* up, uint8_t kind) {
    int16_t* b = malloc(1600 * sizeof(int16_t));
    if(!b) return;
    const float amp = 0.25f;
    size_t n = 0;
    switch(kind) {
    case BeepGrant: /* two short rising beeps */
        frn_beep_8k(b, 480, 1200, amp);
        memset(b + 480, 0, 320 * sizeof(int16_t));
        frn_beep_8k(b + 800, 480, 1600, amp);
        n = 1280;
        break;
    case BeepDenied:
        frn_beep_8k(b, 1600, 420, amp);
        n = 1600;
        break;
    case BeepConnect:
        frn_beep_8k(b, 640, 880, amp);
        n = 640;
        break;
    default:
        break;
    }
    if(n) {
        /* beeps play at a fixed, comfortable level whatever the volume */
        const float saved = a->volume;
        a->volume = 0.6f;
        play(a, up, b, n);
        a->volume = saved;
    }
    free(b);
}

static int32_t out_thread(void* ctx) {
    FrnAudio* a = ctx;
    if(!furi_hal_speaker_acquire(1000)) {
        FURI_LOG_E("FRN", "speaker busy");
        return 0;
    }
    FrnUpsampler up = {0};
    bool playing = false;
    uint32_t wait_since = 0;
    int16_t* pkt = malloc(FRN_PACKET_SAMPLES * sizeof(int16_t));
    while(a->run && pkt) {
        const uint8_t beep = a->beep;
        if(beep != BeepNone && !playing) {
            a->beep = BeepNone;
            play_beep(a, &up, beep);
            continue;
        }
        furi_semaphore_acquire(a->ring_sem, 20);
        furi_mutex_acquire(a->ring_lock, FuriWaitForever);
        const uint8_t count = a->count;
        furi_mutex_release(a->ring_lock);
        if(!playing) {
            if(count == 0) continue;
            /* pre-buffer: start with two packets, or one after 250 ms (short overs) */
            if(!wait_since) wait_since = furi_get_tick();
            if(count < 2 && a->rx_stream && furi_get_tick() - wait_since < 250) continue;
            playing = true;
            wait_since = 0;
        }
        if(count == 0) {
            playing = false; /* underrun or end of the over */
            a->rx_db = -90.f;
            continue;
        }
        furi_mutex_acquire(a->ring_lock, FuriWaitForever);
        memcpy(pkt, a->ring + a->tail * FRN_PACKET_SAMPLES, FRN_PACKET_SAMPLES * sizeof(int16_t));
        a->tail = (uint8_t)((a->tail + 1) % RING);
        a->count--;
        furi_mutex_release(a->ring_lock);
        a->rx_db = frn_level_db(pkt, FRN_PACKET_SAMPLES);
        play(a, &up, pkt, FRN_PACKET_SAMPLES);
    }
    free(pkt);
    furi_hal_speaker_release();
    return 0;
}

/* ------------------------------------------------------------------ in */

static void encode_send(FrnAudio* a, gsm enc, int16_t* pcm, uint8_t* pkt) {
    for(int k = 0; k < 5; k++) {
        gsm_encode(enc, pcm + k * 320, pkt + k * 65);
        gsm_encode(enc, pcm + k * 320 + 160, pkt + k * 65 + 32);
    }
    if(a->tx_cb) a->tx_cb(a->tx_ctx, pkt);
}

static int32_t in_thread(void* ctx) {
    FrnAudio* a = ctx;
    if(!furi_hal_mic_is_available() || !furi_hal_mic_acquire(1000)) {
        a->mic_ok = false;
        return 0;
    }
    a->mic_ok = true;
    int16_t* raw = malloc(320 * sizeof(int16_t));
    /* one packet plus room for a whole mic block and the roger beep */
    int16_t* pcm = malloc((FRN_PACKET_SAMPLES + 1024) * sizeof(int16_t));
    uint8_t* pkt = malloc(FRN_PACKET_BYTES);
    FrnMicChain* mc = malloc(sizeof(FrnMicChain));
    while(a->run && raw && pcm && pkt && mc) {
        if(!a->ptt) {
            furi_delay_ms(10);
            continue;
        }
        if(!furi_hal_mic_start(FRN_MIC_RATE)) {
            a->mic_ok = false;
            while(a->ptt && a->run) furi_delay_ms(20);
            if(a->tx_cb) a->tx_cb(a->tx_ctx, NULL);
            continue;
        }
        gsm enc = gsm_create();
        int one = 1;
        gsm_option(enc, GSM_OPT_WAV49, &one);
        frn_mic_init(mc, a->tx_gain_db, a->agc);
        size_t fill = 0;
        /* the first 40 ms of a PDM mic are settling noise */
        for(int i = 0; i < 2; i++) furi_hal_mic_read(raw, 320, 100);
        while(a->ptt && a->run && enc) {
            const size_t got = furi_hal_mic_read(raw, 320, 100);
            if(got < 2) continue;
            frn_mic_set(mc, a->tx_gain_db, a->agc);
            const size_t n8 = frn_mic_run(mc, raw, got & ~1u, pcm + fill);
            fill += n8;
            a->tx_db = mc->peak > 0 ? 20.f * log10f(mc->peak) : -90.f;
            if(fill >= FRN_PACKET_SAMPLES) {
                encode_send(a, enc, pcm, pkt);
                fill -= FRN_PACKET_SAMPLES;
                memmove(pcm, pcm + FRN_PACKET_SAMPLES, fill * sizeof(int16_t));
            }
        }
        furi_hal_mic_stop();
        if(enc) {
            if(a->roger) {
                /* roger beep at the end of the over: 120 ms, 1750 Hz */
                if(fill > FRN_PACKET_SAMPLES - 960) {
                    memset(pcm + fill, 0, (FRN_PACKET_SAMPLES - fill) * sizeof(int16_t));
                    encode_send(a, enc, pcm, pkt);
                    fill = 0;
                }
                frn_beep_8k(pcm + fill, 960, 1750, 0.3f);
                fill += 960;
            }
            if(fill) {
                memset(pcm + fill, 0, (FRN_PACKET_SAMPLES - fill) * sizeof(int16_t));
                encode_send(a, enc, pcm, pkt);
            }
            gsm_destroy(enc);
        }
        a->tx_db = -90.f;
        if(a->tx_cb) a->tx_cb(a->tx_ctx, NULL); /* over complete: the client may send RX0 now */
    }
    free(raw);
    free(pcm);
    free(pkt);
    free(mc);
    furi_hal_mic_release();
    return 0;
}

/* ------------------------------------------------------------------ public */

FrnAudio* frn_audio_alloc(FrnAudioTxCb tx_cb, void* ctx) {
    FrnAudio* a = calloc(1, sizeof(FrnAudio));
    a->tx_cb = tx_cb;
    a->tx_ctx = ctx;
    a->ring = malloc(RING * FRN_PACKET_SAMPLES * sizeof(int16_t));
    a->ring_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    a->ring_sem = furi_semaphore_alloc(RING + 4, 0);
    a->volume = 0.7f;
    a->agc = true;
    a->rx_db = a->tx_db = -90.f;
    a->mic_ok = furi_hal_mic_is_available();
    a->run = true;
    a->out = furi_thread_alloc_ex("FrnOut", 4 * 1024, out_thread, a);
    furi_thread_set_priority(a->out, FuriThreadPriorityHigh);
    furi_thread_start(a->out);
    /* GSM encoding needs about 3 KB of stack */
    a->in = furi_thread_alloc_ex("FrnIn", 8 * 1024, in_thread, a);
    furi_thread_set_priority(a->in, FuriThreadPriorityHigh);
    furi_thread_start(a->in);
    return a;
}

void frn_audio_free(FrnAudio* a) {
    if(!a) return;
    a->ptt = false;
    a->run = false;
    furi_semaphore_release(a->ring_sem);
    furi_thread_join(a->out);
    furi_thread_free(a->out);
    furi_thread_join(a->in);
    furi_thread_free(a->in);
    furi_semaphore_free(a->ring_sem);
    furi_mutex_free(a->ring_lock);
    free(a->ring);
    free(a);
}

void frn_audio_rx_push(FrnAudio* a, const int16_t* pcm, size_t n) {
    if(!a->ring || n != FRN_PACKET_SAMPLES) return;
    a->rx_stream = true;
    furi_mutex_acquire(a->ring_lock, FuriWaitForever);
    if(a->count == RING) {
        /* too far behind (network burst): drop the oldest packet */
        a->tail = (uint8_t)((a->tail + 1) % RING);
        a->count--;
    }
    memcpy(a->ring + a->head * FRN_PACKET_SAMPLES, pcm, n * sizeof(int16_t));
    a->head = (uint8_t)((a->head + 1) % RING);
    a->count++;
    furi_mutex_release(a->ring_lock);
    furi_semaphore_release(a->ring_sem);
}

void frn_audio_rx_end(FrnAudio* a) {
    a->rx_stream = false;
    furi_semaphore_release(a->ring_sem);
}

void frn_audio_rx_flush(FrnAudio* a) {
    furi_mutex_acquire(a->ring_lock, FuriWaitForever);
    a->head = a->tail = a->count = 0;
    furi_mutex_release(a->ring_lock);
}

void frn_audio_set_volume(FrnAudio* a, float v) {
    a->volume = v < 0 ? 0 : (v > 1 ? 1 : v);
}

void frn_audio_set_tx(FrnAudio* a, float gain_db, bool agc, bool roger) {
    a->tx_gain_db = gain_db;
    a->agc = agc;
    a->roger = roger;
}

void frn_audio_ptt(FrnAudio* a, bool on) {
    if(on) frn_audio_rx_flush(a);
    a->ptt = on;
}

void frn_audio_beep_grant(FrnAudio* a) {
    a->beep = BeepGrant;
    furi_semaphore_release(a->ring_sem);
}

void frn_audio_beep_denied(FrnAudio* a) {
    a->beep = BeepDenied;
    furi_semaphore_release(a->ring_sem);
}

void frn_audio_beep_connect(FrnAudio* a) {
    a->beep = BeepConnect;
    furi_semaphore_release(a->ring_sem);
}

float frn_audio_rx_db(FrnAudio* a) {
    return a->rx_db;
}

float frn_audio_tx_db(FrnAudio* a) {
    return a->tx_db;
}

bool frn_audio_mic_ok(FrnAudio* a) {
    return a->mic_ok;
}
