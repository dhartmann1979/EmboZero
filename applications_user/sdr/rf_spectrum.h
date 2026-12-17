#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>

/* Columns of the model (HD: 256 bins over 286 panel pixels). The CC1101
 * sweeps SPEC_W points itself; the other sources deliver SPEC_SRC_W points
 * and the worker spreads them over SPEC_W. */
#define SPEC_W     256
#define SPEC_SRC_W 128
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

/* Views of the SDR app. */
typedef enum {
    SdrViewMenu,
    SdrViewSpectrum,
    SdrViewDialog,
    SdrViewDecoder,
    SdrViewSettings,
    SdrViewTextInput,
    SdrViewHelp,
    SdrViewScanner,
} SdrViewId;

/* Decoders of the SDR app (menu entries after the spectrum sources). */
typedef enum {
    DecoderPocsag,
    DecoderMeshtastic,
    DecoderMeshcore,
    DecoderCount,
} DecoderId;

/* How the external LoRa node (Meshtastic / MeshCore) is reached. */
typedef enum {
    MeshLinkWifi, /* TCP over the Wi-Fi the T-Embed is connected to */
    MeshLinkUart, /* GPIO43/44 header (external-UART firmware profile) */
    MeshLinkCount,
} MeshLink;

#define SDR_HOST_LEN 40

/* Saved settings (apps_data/sdr/sdr.conf). */
typedef struct {
    uint32_t pocsag_hz;
    uint8_t mesh_link;
    uint8_t mesh_baud; /* index into the baud table */
    char meshtastic_host[SDR_HOST_LEN];
    char meshcore_host[SDR_HOST_LEN];
    bool log_to_sd;
} SdrSettings;

struct RfSpectrumApp {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* menu;
    DialogEx* dialog;
    View* view;
    View* decoder_view;
    VariableItemList* settings_list;
    TextInput* text_input;
    Widget* help;
    char text_buf[SDR_HOST_LEN];
    uint8_t text_target; /* DecoderMeshtastic / DecoderMeshcore */

    SdrSettings settings;
    DecoderId decoder;
    FuriThread* dec_worker;
    volatile bool dec_run;
    volatile int8_t dec_key; /* Left/Right request for the worker: -1 / +1, +-2 = long */

    FuriThread* worker;
    volatile bool worker_run;
    SourceId source;

    /* Requests from the GUI, consumed by the worker. */
    volatile int8_t zoom_request; /* -1 / +1 */
    uint8_t cc1101_preset; /* index into the CC1101 window table */
    uint8_t sdr_rate; /* EspSdrRate */

    void* source_ctx; /* per-source scratch, owned by the worker */

    View* scanner_view; /* protocol scanner (scanner.c) */
    void* scanner; /* its state, owned by scanner.c */
};

extern const SourceDriver source_cc1101;
extern const SourceDriver source_nrf24;
extern const SourceDriver source_espsdr;
extern const SourceDriver source_combined24;
extern const SourceDriver source_wifi;

View* spectrum_view_alloc(RfSpectrumApp* app);
const char* spectrum_source_name(SourceId source);

/* CC1101 window table (shared with the help text). */
uint8_t cc1101_preset_count(void);

/* Decoders (decoder worker thread entry points). */
int32_t pocsag_worker(void* context);
int32_t mesh_worker(void* context);
const char* pocsag_preset_name(uint32_t hz);
uint32_t sdr_mesh_baud(uint8_t index);
uint8_t sdr_mesh_baud_count(void);

/* Settings and SD log (sdr_settings.c). */
void sdr_settings_load(SdrSettings* s);
void sdr_settings_save(const SdrSettings* s);
void sdr_log(RfSpectrumApp* app, const char* file, const char* line);
/* "HH:MM" of the RTC. */
void sdr_clock(char* out, size_t len);

/* Protocol scanner (scanner.c). */
View* scanner_view_alloc(RfSpectrumApp* app);
void scanner_view_free(RfSpectrumApp* app);

/* Radix-2 complex FFT, in place. n = 2^k <= 2048. */
void rf_fft(float* re, float* im, uint16_t n);
