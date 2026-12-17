#pragma once
/* Protocol scanner: model shared by the radio part (scanner.c) and the
 * drawing (scanner_hd.c). */
#include "rf_spectrum.h"
#include <lib/subghz/devices/preset.h>

#define SCAN_MAX 14
#define PULSE_N 40

typedef enum {
    KindStatic,
    KindDynamic,
    KindOther,
    KindUnknown,
} ScanKind;

typedef struct {
    uint32_t hz;
    FuriHalSubGhzPreset preset;
    const char* preset_name; /* as written to .sub files */
    const char* mod;
    uint8_t band; /* pill index */
} Hop;

extern const Hop scan_hops[];
#define HOP_N 6
extern const char* const scan_band_names[4];


typedef struct {
    char name[22];
    char info[44];
    char detail[180];
    uint32_t hz;
    uint8_t hop;
    uint8_t kind;
    int8_t rssi;
    uint16_t count;
    uint32_t last; /* tick */
    uint32_t key; /* identity: hash of the decoded text / pulse timing */
    uint16_t pulses[PULSE_N];
    uint8_t pulse_n;
    bool pulse_level; /* level of pulses[0] */
    FuriString* sub; /* serialised .sub content (known protocols), may be NULL */
} ScanEntry;

typedef struct {
    ScanEntry e[SCAN_MAX];
    uint8_t n;
    uint8_t sel;
    uint8_t top;
    bool detail;
    int8_t fixed; /* -1 = hopping, else hop index */
    uint8_t hop;
    int8_t rssi;
    char toast[28];
    uint32_t toast_until;
} ScanModel;


uint8_t scan_confidence(const ScanEntry* e);
void scanner_draw(Canvas* canvas, void* model);
