#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/dialog_ex.h>

/* One value per screen column. */
#define SPEC_W     128
/* Waterfall history (rows). */
#define WF_ROWS    44
/* Marker for "no data in this column". */
#define SPEC_NONE  (-999.0f)

typedef enum {
    SourceCc1101,
    SourceNrf24,
    SourceEspSdr,
    SourceCombined24,
    SourceWifi,
    SourceCount,
} SourceId;

typedef enum {
    DisplaySpectrum, /* live trace */
    DisplayPeak, /* live trace + peak hold */
    DisplayWaterfall, /* waterfall + marker readout */
    DisplaySplit, /* small trace above waterfall */
    DisplayCount,
} DisplayMode;

/* Frequency window and scale of one sweep, set by the source. */
typedef struct {
    uint32_t f_start_khz; /* left edge of column 0 */
    uint32_t f_step_hz; /* width of one column */
    float db_min; /* bottom of the scale */
    float db_max; /* top of the scale */
    const char* unit; /* "dBm", "dBFS", "%" */
    char title[24]; /* header, e.g. "CC1101 433.92" */
} SpecWindow;

/* View model (locking). */
typedef struct {
    SourceId source;
    DisplayMode mode;
    SpecWindow win;
    float level[SPEC_W];
    float peak[SPEC_W];
    uint8_t overlay[SPEC_W]; /* nRF24 activity 0..100 in the combined view */
    bool has_overlay;
    uint8_t wf[WF_ROWS][SPEC_W]; /* 0..255 normalised */
    uint8_t wf_head; /* index of the newest row */
    uint16_t wf_count;
    uint8_t marker;
    uint32_t sweeps;
    char status[32]; /* error / hint, shown instead of the graph when set */
    char info[16]; /* small extra text in the footer (gain, APs) */
} SpecModel;

typedef struct RfSpectrumApp RfSpectrumApp;

/* Source driver. All callbacks run on the worker thread. */
typedef struct {
    const char* name;
    /* Prepare hardware. On failure write a short reason into err. */
    bool (*start)(RfSpectrumApp* app, char* err, size_t err_len);
    /* One full sweep into level[SPEC_W] (SPEC_NONE for gaps) and win. */
    bool (*sweep)(RfSpectrumApp* app, float* level, uint8_t* overlay, SpecWindow* win, char* info);
    void (*stop)(RfSpectrumApp* app);
} SourceDriver;

struct RfSpectrumApp {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* menu;
    DialogEx* dialog;
    View* view;

    FuriThread* worker;
    volatile bool worker_run;
    SourceId source;

    /* Requests from the GUI, consumed by the worker. */
    volatile int8_t zoom_request; /* -1 / +1 */
    uint8_t cc1101_preset; /* index into the CC1101 window table */
    uint8_t sdr_rate; /* EspSdrRate */

    void* source_ctx; /* per-source scratch, owned by the worker */
};

extern const SourceDriver source_cc1101;
extern const SourceDriver source_nrf24;
extern const SourceDriver source_espsdr;
extern const SourceDriver source_combined24;
extern const SourceDriver source_wifi;

/* CC1101 window table (shared with the help text). */
uint8_t cc1101_preset_count(void);

/* Radix-2 complex FFT, in place. n = 2^k <= 2048. */
void rf_fft(float* re, float* im, uint16_t n);
