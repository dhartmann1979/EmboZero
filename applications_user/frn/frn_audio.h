/* FRN for Embo Zero: speaker and microphone threads (see frn_audio.c). */
#pragma once
#include "frn.h"

typedef struct FrnAudio FrnAudio;
/** One encoded packet (325 bytes) while PTT is down; NULL once the over is complete after PTT release. */
typedef void (*FrnAudioTxCb)(void* ctx, const uint8_t* pkt);

FrnAudio* frn_audio_alloc(FrnAudioTxCb tx_cb, void* ctx);
void frn_audio_free(FrnAudio* a);

void frn_audio_rx_push(FrnAudio* a, const int16_t* pcm, size_t n);
void frn_audio_rx_end(FrnAudio* a);
void frn_audio_rx_flush(FrnAudio* a);
void frn_audio_set_volume(FrnAudio* a, float v);
void frn_audio_set_tx(FrnAudio* a, float gain_db, bool agc, bool roger);
void frn_audio_ptt(FrnAudio* a, bool on);
void frn_audio_beep_grant(FrnAudio* a);
void frn_audio_beep_denied(FrnAudio* a);
void frn_audio_beep_connect(FrnAudio* a);
float frn_audio_rx_db(FrnAudio* a);
float frn_audio_tx_db(FrnAudio* a);
bool frn_audio_mic_ok(FrnAudio* a);
