/* Audio of the SDR app. One thread owns the speaker (ownership is per thread) and plays, in this order of priority:
 *
 *   - DMR voice: AMBE+2 frames through the N8 vocoder (firmware component n8vocoder), 8 kHz -> 44.1 kHz
 *   - the CC1101 demodulator output (GDO0) while listening on the spectrum marker
 *   - short tones for decoded messages
 *
 * Producers only queue commands, so a radio worker never blocks on the I2S DMA. */
#include "rf_spectrum.h"

#include <n8vocoder/src/ambe2.h>
#include <furi_hal_speaker.h>
#include <furi_hal_resources.h>
#include <string.h>

#define TAG "SdrAudio"

#define QUEUE_LEN     24 /* 8 DMR bursts = 480 ms of voice */
#define OUT_RATE      44100
#define IN_RATE       8000
#define OUT_MAX       900 /* 160 samples * 44100 / 8000 = 882 */
/* the vocoder uses ~12 KB of stack (synthesis buffers on the stack); stacks live in PSRAM */
#define AUDIO_STACK   (16 * 1024)

typedef enum {
    CmdVoice,
    CmdBeep,
    CmdMirrorOn,
    CmdMirrorOff,
    CmdQuit,
} CmdType;

typedef struct {
    uint8_t type;
    uint8_t frame[9];
    uint16_t a;
    uint16_t b;
} AudioCmd;

typedef struct {
    FuriThread* thread;
    FuriMessageQueue* queue;
    volatile uint8_t volume; /* 0..10 */
    volatile uint32_t frames;
    volatile bool vocoder_ok;
    /* resampler state */
    int16_t last;
    uint32_t phase; /* position between two input samples, 16.16 */
} Audio;

static Audio* audio;

static float volume_gain(uint8_t v) {
    const float f = (float)v / 10.0f;
    return f * f * 1.6f; /* the vocoder output peaks well below full scale */
}

/* 8 kHz -> 44.1 kHz, linear interpolation, phase kept across frames. */
static size_t resample(Audio* a, const int16_t* in, size_t n, int16_t* out, float gain) {
    const uint32_t step = (uint32_t)(((uint64_t)IN_RATE << 16) / OUT_RATE);
    size_t o = 0;
    for(size_t i = 0; i < n; i++) {
        const int32_t x0 = a->last, x1 = in[i];
        while(a->phase < 0x10000u && o < OUT_MAX) {
            int32_t v = x0 + (int32_t)(((int64_t)(x1 - x0) * (int64_t)a->phase) >> 16);
            float g = (float)v * gain;
            if(g > 32767.0f) g = 32767.0f;
            if(g < -32768.0f) g = -32768.0f;
            out[o++] = (int16_t)g;
            a->phase += step;
        }
        a->phase -= 0x10000u;
        a->last = in[i];
    }
    return o;
}

static int32_t audio_thread(void* context) {
    Audio* a = context;
    if(!furi_hal_speaker_acquire(1000)) {
        FURI_LOG_E(TAG, "speaker busy");
        AudioCmd c;
        while(furi_message_queue_get(a->queue, &c, FuriWaitForever) == FuriStatusOk) {
            if(c.type == CmdQuit) break;
        }
        return 0;
    }

    ambe2_decoder* dec = NULL;
    int16_t pcm[160];
    int16_t* out = malloc(OUT_MAX * sizeof(int16_t));
    bool mirror = false;
    uint32_t beep_until = 0;
    uint32_t voice_until = 0;

    AudioCmd c;
    while(true) {
        const uint32_t wait = beep_until ? 10 : 100;
        const bool got = furi_message_queue_get(a->queue, &c, wait) == FuriStatusOk;
        const uint32_t now = furi_get_tick();
        if(beep_until && (int32_t)(now - beep_until) >= 0) {
            beep_until = 0;
            furi_hal_speaker_stop();
            if(mirror) furi_hal_speaker_start_gdo_mirror(&gpio_cc1101_g0, (float)a->volume / 10.0f);
        }
        if(!got) continue;
        if(c.type == CmdQuit) break;

        switch(c.type) {
        case CmdVoice: {
            if(!dec) {
                dec = ambe2_decoder_new();
                a->vocoder_ok = dec != NULL;
                if(!dec) break;
            }
            if(beep_until || mirror) {
                furi_hal_speaker_stop(); /* PCM needs the speaker idle */
                beep_until = 0;
            }
            ambe2_decode_packed(dec, c.frame, pcm);
            a->frames++;
            const size_t n = out ? resample(a, pcm, 160, out, volume_gain(a->volume)) : 0;
            if(n && a->volume) furi_hal_speaker_write_pcm(out, n); /* blocks ~20 ms: paces the queue */
            voice_until = now + 300;
            break;
        }
        case CmdBeep:
            if((int32_t)(now - voice_until) < 0 || !a->volume) break;
            furi_hal_speaker_start((float)c.a, (float)a->volume / 14.0f);
            beep_until = now + c.b;
            break;
        case CmdMirrorOn:
            mirror = true;
            if(!beep_until && a->volume)
                furi_hal_speaker_start_gdo_mirror(&gpio_cc1101_g0, (float)a->volume / 10.0f);
            break;
        case CmdMirrorOff:
            if(mirror && !beep_until) furi_hal_speaker_stop();
            mirror = false;
            break;
        default:
            break;
        }
    }

    furi_hal_speaker_stop();
    furi_hal_speaker_release();
    if(dec) ambe2_decoder_free(dec);
    free(out);
    return 0;
}

bool sdr_audio_start(RfSpectrumApp* app) {
    if(audio) return true;
    Audio* a = calloc(1, sizeof(Audio));
    if(!a) return false;
    a->queue = furi_message_queue_alloc(QUEUE_LEN, sizeof(AudioCmd));
    a->volume = app->settings.volume;
    a->thread = furi_thread_alloc_ex("SdrAudio", AUDIO_STACK, audio_thread, a);
    if(!a->queue || !a->thread) {
        if(a->queue) furi_message_queue_free(a->queue);
        if(a->thread) furi_thread_free(a->thread);
        free(a);
        return false;
    }
    furi_thread_set_priority(a->thread, FuriThreadPriorityHigh);
    audio = a;
    furi_thread_start(a->thread);
    return true;
}

void sdr_audio_stop(void) {
    Audio* a = audio;
    if(!a) return;
    AudioCmd c = {.type = CmdQuit};
    /* make room: the quit command must get in */
    AudioCmd drop;
    while(furi_message_queue_put(a->queue, &c, 0) != FuriStatusOk) {
        furi_message_queue_get(a->queue, &drop, 0);
    }
    furi_thread_join(a->thread);
    furi_thread_free(a->thread);
    furi_message_queue_free(a->queue);
    audio = NULL;
    free(a);
}

void sdr_audio_voice(const uint8_t frame[9]) {
    Audio* a = audio;
    if(!a) return;
    AudioCmd c = {.type = CmdVoice};
    memcpy(c.frame, frame, 9);
    /* a full queue means the vocoder fell behind: drop the frame, the decoder conceals it */
    furi_message_queue_put(a->queue, &c, 0);
}

void sdr_audio_beep(uint16_t hz, uint16_t ms) {
    Audio* a = audio;
    if(!a) return;
    AudioCmd c = {.type = CmdBeep, .a = hz, .b = ms};
    furi_message_queue_put(a->queue, &c, 0);
}

void sdr_audio_mirror(bool on) {
    Audio* a = audio;
    if(!a) return;
    AudioCmd c = {.type = on ? CmdMirrorOn : CmdMirrorOff};
    furi_message_queue_put(a->queue, &c, 10);
}

void sdr_audio_set_volume(uint8_t volume) {
    if(audio) audio->volume = volume > 10 ? 10 : volume;
}

uint32_t sdr_audio_frames(void) {
    return audio ? audio->frames : 0;
}

bool sdr_audio_vocoder_ok(void) {
    return audio ? audio->vocoder_ok : false;
}
