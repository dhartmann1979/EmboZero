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
    SdrViewChannels,
} SdrViewId;

/* Decoders of the SDR app (menu entries after the spectrum sources). */
typedef enum {
    DecoderPocsag,
    DecoderMeshtastic,
    DecoderMeshcore,
    DecoderDmr,
    DecoderBle,
    DecoderNrf24,
    DecoderCount,
} DecoderId;

/* How the external LoRa node (Meshtastic / MeshCore) is reached. */
typedef enum {
    MeshLinkWifi, /* TCP over the Wi-Fi the T-Embed is connected to */
    MeshLinkUart, /* GPIO43/44 header (external-UART firmware profile) */
    MeshLinkCount,
} MeshLink;

#define SDR_HOST_LEN 40

/* Listening on the spectrum marker (CC1101 demodulator on the speaker). */
typedef enum {
    ListenOff,
    ListenFm, /* 2-FSK slicer: hard-limited FM audio */
    ListenAm, /* OOK slicer: carrier on/off, AM-ish */
    ListenCount,
} ListenMode;

/* Digital voice mode of the DMR decoder screen. */
typedef enum {
    SdrProtoDmr,
    SdrProtoDpmr,
    SdrProtoCount,
} SdrProto;

/* Saved settings (apps_data/sdr/sdr.conf). */
typedef struct {
    uint32_t pocsag_hz;
    uint8_t mesh_link;
    uint8_t mesh_baud; /* index into the baud table */
    char meshtastic_host[SDR_HOST_LEN];
    char meshcore_host[SDR_HOST_LEN];
    bool log_to_sd;

    /* audio */
    uint8_t volume; /* 0..10 */
    bool beep; /* short tone for every decoded message */

    /* spectrum */
    uint8_t spec_mode; /* DisplayMode */
    uint8_t spec_avg; /* 0 off, 1..3 = average over 2, 4, 8 sweeps */
    uint8_t spec_peak; /* peak hold: 0 endless, 1 slow decay, 2 fast decay */
    uint8_t spec_range; /* scale: 0 auto, 1 -110..-30, 2 -120..-20, 3 -100..-60 dBm */
    uint8_t spec_wf_speed; /* waterfall rows per sweep: 0 = 1, 1 = every 2nd sweep, 2 = every 4th */
    uint8_t cc_preset; /* CC1101 band */
    uint8_t listen; /* ListenMode */
    int8_t squelch; /* dBm, 0 = open */
    uint8_t marker_step; /* index: 1, 2, 4, 8 columns per detent */

    /* POCSAG */
    uint8_t pocsag_baud; /* 0 auto, 1 = 512, 2 = 1200, 3 = 2400 */
    bool pocsag_tone_only; /* also list tone-only pages */

    /* DMR */
    uint32_t dmr_hz;
    uint8_t dmr_cc; /* 0..15, 16 = all */
    uint8_t dmr_ts; /* 0 = both, 1, 2 */
    bool dmr_voice; /* voice on the speaker */
    bool dmr_data; /* list CSBK / data bursts */
    uint8_t dmr_step; /* 0 = 12.5 kHz, 1 = 6.25 kHz, 2 = 25 kHz */
    uint8_t dmr_proto; /* SdrProto */
    bool dmr_raw; /* record 30 s of raw demodulator data to the SD card (not saved) */

    /* protocol scanner */
    uint8_t scan_hop; /* 0 = hop over all bands, k = band k - 1 fixed */
} SdrSettings;

/* Where the OK menu (quick settings) was opened from. */
typedef enum {
    SdrCtxMain, /* main menu > Einstellungen: everything */
    SdrCtxSpectrum,
    SdrCtxScanner,
    SdrCtxDecoder,
} SdrSettingsContext;

struct RfSpectrumApp {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* menu;
    DialogEx* dialog;
    View* view;
    View* decoder_view;
    VariableItemList* settings_list;
    TextInput* text_input;
    Submenu* channel_menu; /* DMR/dPMR channel list */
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

    /* OK menu */
    SdrSettingsContext settings_ctx;
    uint8_t text_mode; /* what the text input edits (sdr_app.c) */
    bool resume_decoder; /* restart the decoder worker when the OK menu closes */
    volatile bool settings_dirty; /* workers re-read settings (frequency, filters) */
};

extern const SourceDriver source_cc1101;
extern const SourceDriver source_nrf24;
extern const SourceDriver source_espsdr;
extern const SourceDriver source_combined24;
extern const SourceDriver source_wifi;

View* spectrum_view_alloc(RfSpectrumApp* app);
const char* spectrum_source_name(SourceId source);

/* CC1101 window table (shared with the help text and the OK menu). */
uint8_t cc1101_preset_count(void);
const char* cc1101_preset_label(uint8_t preset);
/* Listening on the marker instead of sweeping (settings.listen). Returns false when the source should sweep. */
bool cc1101_listen(RfSpectrumApp* app, uint8_t marker, float* level, SpecWindow* win, char* info);

/* Decoders (decoder worker thread entry points). */
int32_t pocsag_worker(void* context);
int32_t mesh_worker(void* context);
int32_t dmr_worker(void* context);
int32_t ble_worker(void* context);
int32_t nrf24_sniff_worker(void* context);
const char* dmr_preset_name(uint32_t hz);
const char* dmr_preset_label(uint8_t i);
uint8_t dmr_preset_proto(uint8_t i);
uint8_t dmr_preset_count(void);
uint32_t dmr_preset_hz(uint8_t i);
uint8_t pocsag_preset_count(void);
uint32_t pocsag_preset_hz(uint8_t i);
const char* pocsag_preset_name(uint32_t hz);
uint32_t sdr_mesh_baud(uint8_t index);
uint8_t sdr_mesh_baud_count(void);

/* Settings and SD log (sdr_settings.c). */
void sdr_settings_load(SdrSettings* s);
void sdr_settings_save(const SdrSettings* s);
void sdr_log(RfSpectrumApp* app, const char* file, const char* line);
/* "HH:MM" of the RTC. */
void sdr_clock(char* out, size_t len);

/* Audio (sdr_audio.c): one thread owns the speaker and plays decoded voice, tones and the demodulator. */
bool sdr_audio_start(RfSpectrumApp* app);
void sdr_audio_stop(void);
/* AMBE+2 frame (9 bytes) to the N8 vocoder and the speaker. */
void sdr_audio_voice(const uint8_t frame[9]);
/* Short tone (message received). Ignored while voice plays. */
void sdr_audio_beep(uint16_t hz, uint16_t ms);
/* CC1101 GDO0 (demodulated data) on the speaker, or off. */
void sdr_audio_mirror(bool on);
/* Volume 0..10 from the settings, applied to everything. */
void sdr_audio_set_volume(uint8_t volume);
/* Frames decoded / lost since start (for the info line). */
uint32_t sdr_audio_frames(void);
bool sdr_audio_vocoder_ok(void);

/* OK menu (sdr_app.c): opens the settings for the current screen. */
void sdr_open_settings(RfSpectrumApp* app, SdrSettingsContext ctx);
/* Display helpers for the settings list. */
void sdr_format_mhz(char* out, size_t len, uint32_t hz);

/* Protocol scanner (scanner.c). */
View* scanner_view_alloc(RfSpectrumApp* app);
void scanner_view_free(RfSpectrumApp* app);

/* Radix-2 complex FFT, in place. n = 2^k <= 2048. */
void rf_fft(float* re, float* im, uint16_t n);
