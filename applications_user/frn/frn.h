/* FRN for Embo Zero: Free Radio Network client for the T-Embed (shared types).
 *
 * Protocol, defaults and the configuration format follow the N8-Client (github.com/dhartmann1979/N8-Client):
 *   lib/frn/frn_client.dart  protocol (login, poll "P", packet types 0..11, TX0/TX1/RX0)
 *   lib/frn/gsm610.dart      GSM 06.10 in WAV49 framing, 325 bytes = 1600 samples = 200 ms at 8 kHz
 *   lib/core/codeplug.dart   configuration ("Codeplug", JSON), kept on SD as /ext/apps_data/frn/codeplug.n8cp
 *   lib/core/cps_service.dart programming service (HTTP 47800, UDP search "N8CPS?1", PIN on the display)
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRN_APP_VERSION "1.0.0"

#define FRN_PACKET_BYTES   325
#define FRN_PACKET_SAMPLES 1600
#define FRN_RATE           8000

#define FRN_MAX_SERVERS  8
#define FRN_MAX_CHANNELS 32
#define FRN_MAX_STATIONS 64
#define FRN_MAX_ROOMS    48
#define FRN_MAX_HEARD    32
#define FRN_MAX_TEXTS    12

#define FRN_DIR        "/ext/apps_data/frn"
#define FRN_CODEPLUG   FRN_DIR "/codeplug.n8cp"
#define FRN_BACKUP     FRN_DIR "/codeplug-vorher.n8cp"

/* ------------------------------------------------------------------ configuration (Codeplug) */

typedef struct {
    char name[32];
    char host[64];
    uint16_t port;
    char backup_host[64];
    uint16_t backup_port;
    char room[48];
} FrnServer;

typedef struct {
    char name[24];
    uint8_t server; /* index into servers */
    char room[48];
    bool skip;
} FrnChannel;

typedef struct {
    /* account */
    char callsign[16];
    char op_name[32];
    char email[64];
    char password[64];
    char city[48];
    char country[32];
    char band[32];
    char description[48];
    /* servers and channels */
    FrnServer servers[FRN_MAX_SERVERS];
    uint8_t server_count;
    uint8_t server_index;
    FrnChannel channels[FRN_MAX_CHANNELS];
    uint8_t channel_count;
    uint8_t home_channel;
    int8_t channel; /* current channel, -1 = server profile and its room (device only, "emboChannel") */
    /* behaviour */
    bool auto_connect;
    bool use_backup;
    uint8_t status; /* 0 QRV · 1 QRL (not available) · 2 QRT (away) */
    float rx_volume; /* 0..1 */
    float tx_gain_db; /* -12..+24 */
    bool agc;
    bool grant_beep;
    bool roger_beep;
    uint16_t tx_timeout_sec;
    /* device */
    char alias[32]; /* deviceAlias */
    bool cps_wlan; /* answer the N8-Client over WLAN */
    bool cps_password; /* accept the FRN password over WLAN ("emboCpsPassword") */
    /* gateway FRN <-> PMR446 through the CC1101 (N8 keys opMode, gw*; device keys emboPmr*) */
    uint8_t op_mode; /* 0 client · 1 gateway */
    char gw_freq[16]; /* "446.00625" (MHz) */
    char gw_tone[8]; /* CTC · DCS · NONE */
    char gw_tone_val[12]; /* "88.5" */
    uint16_t gw_sql_hang_ms;
    uint16_t gw_tail_ms;
    uint16_t gw_lockout_ms;
    uint16_t gw_radio_timeout_sec;
    bool pmr_tx; /* transmit on PMR at all (off by default) */
    int16_t pmr_squelch_dbm;
    bool pmr_tone_squelch;
    uint8_t pmr_power; /* 0..3 */
    float pmr_tx_gain_db;
    int32_t pmr_afc_hz;
    bool pmr_monitor; /* play the gateway traffic on the speaker */
} FrnConfig;

void frn_config_defaults(FrnConfig* c);
/** Load the codeplug from SD (defaults when missing). Keeps the parsed JSON for unknown keys. */
bool frn_config_load(FrnConfig* c);
/** Save to SD; unknown keys of the loaded file stay. */
bool frn_config_save(const FrnConfig* c);
/** Codeplug JSON for the CPS service (caller frees). */
char* frn_config_to_json(const FrnConfig* c, bool with_password, const char* device_json);
/** Apply a codeplug JSON from the CPS service. Returns false on a format error (err filled). */
bool frn_config_from_json(FrnConfig* c, const char* json, bool take_password, char* err, size_t err_len);
void frn_config_free(void);

/** Server and room the client logs in with (current channel, else the server profile). */
const FrnServer* frn_config_server(const FrnConfig* c);
const char* frn_config_room(const FrnConfig* c);
const char* frn_config_channel_label(const FrnConfig* c, char* buf, size_t len);
bool frn_config_complete(const FrnConfig* c);

/* ------------------------------------------------------------------ protocol model */

typedef enum {
    FrnStateOffline,
    FrnStateConnecting,
    FrnStateLogin,
    FrnStateOnline,
    FrnStateError,
} FrnState;

typedef enum {
    FrnTxIdle,
    FrnTxWaiting,
    FrnTxOn,
} FrnTx;

typedef struct {
    char callsign[16];
    char name[32];
    char city[40];
    char country[24];
    char band[24];
    char id[24];
    char type[12];
    uint8_t status; /* 0 available · 1 not available · 2 away */
    bool muted;
} FrnStation;

typedef struct {
    char callsign[16];
    char name[32];
    char city[40];
    uint32_t start; /* ticks (ms) */
    uint32_t dur_ms;
    bool own;
} FrnHeard;

typedef struct {
    char from[24];
    char text[120];
    bool priv;
    uint32_t at;
} FrnText;

/** Pull a tag value out of an FRN line ("<ON>DL1AAA, Anke</ON>"). Returns false when missing. */
bool frn_tag(const char* line, const char* tag, char* out, size_t len);
/** Parse one line of the client list. */
void frn_station_parse(const char* line, FrnStation* st);
/** Remove HTML tags, <br> becomes a space. */
void frn_strip_html(char* s);
