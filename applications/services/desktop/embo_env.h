/* Embo looks around: Wi-Fi surroundings as a sense of place.
 *
 * Every scan lists the access points nearby. Their BSSIDs (hashed) form a
 * fingerprint; a fingerprint that overlaps a known place enough is that place
 * again, otherwise Embo has found a new place. Between two scans at the same
 * place the time counts as time spent there (per hour of day as well), so
 * Embo learns where he spends most of his time and guesses which place is
 * home (most time at night). Nothing is sent anywhere: only hashes of the
 * BSSIDs and the name of the strongest network are kept, on the SD card
 * (/ext/embo/places.dat).
 *
 * Scans run automatically every 10 minutes, but only while Wi-Fi is already
 * on and no app is open, so the radio is never switched on behind the user's
 * back. "Umschauen" on the Embo screen scans at once and switches Wi-Fi on
 * for the scan if needed.
 *
 * Also kept here: a 24 h history of Embo's needs (every 15 min) for graphs. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EMBO_ENV_PLACES      12
#define EMBO_ENV_PLACE_APS   16
#define EMBO_ENV_SCAN_APS    12
#define EMBO_ENV_NAME_LEN    24
#define EMBO_ENV_HIST        96 /* 24 h at 15 min */
#define EMBO_ENV_HIST_STEP_S (15u * 60u)
#define EMBO_ENV_SAME_GAP_S  (30u * 60u) /* longer between scans: not counted */

typedef struct {
    uint32_t ap[EMBO_ENV_PLACE_APS]; /* BSSID hashes, 0 = free */
    uint8_t ap_seen[EMBO_ENV_PLACE_APS];
    char name[EMBO_ENV_NAME_LEN]; /* strongest network when found, or the owner's name */
    uint32_t first_ts;
    uint32_t last_ts;
    uint32_t minutes;
    uint16_t visits;
    uint16_t scans;
    uint16_t hour_min[24]; /* minutes per hour of the day */
    uint8_t named; /* name set by the owner */
    uint8_t reserved[3];
} EmboPlace;

typedef struct {
    uint8_t satiety, mood, energy;
    int8_t place; /* -1 none */
} EmboHistSample;

typedef struct {
    EmboPlace places[EMBO_ENV_PLACES];
    uint8_t count;
    int8_t current; /* -1: unknown / out of range of any network */
    uint16_t last_aps;
    uint32_t last_scan_ts;
    uint32_t arrived_ts;
    uint32_t scans_total;
    uint32_t hist_ts; /* time of the newest sample */
    uint16_t hist_count;
    uint16_t hist_head; /* index of the next sample */
    EmboHistSample hist[EMBO_ENV_HIST];
} EmboEnv;

typedef struct {
    char ssid[33];
    int8_t rssi;
    uint8_t channel;
    uint8_t bssid[6];
} EmboScanAp;

typedef enum {
    EmboEnvResultNone, /* no networks: nothing learnt */
    EmboEnvResultKnown, /* known place, still there */
    EmboEnvResultArrived, /* known place, just arrived */
    EmboEnvResultNew, /* a new place */
} EmboEnvResult;

/* ---- pure logic (host tests) ---- */
void embo_env_reset(EmboEnv* e);
uint32_t embo_env_hash_bssid(const uint8_t bssid[6]);
/* Best matching place for a fingerprint (overlap of the hashes); -1 if none. */
int embo_env_match(const EmboEnv* e, const uint32_t* ap, size_t n, int* score_pct);
/* Learn one scan (aps sorted by strength, strongest first). `hour` is the
 * local hour or -1. Returns what happened; *place gets the place index. */
EmboEnvResult embo_env_learn(
    EmboEnv* e,
    const EmboScanAp* aps,
    size_t n,
    uint32_t now,
    int hour,
    int* place);
/* Index of the place Embo thinks is home (most minutes between 22 and 6 h,
 * at least an hour), or -1. */
int embo_env_home(const EmboEnv* e);
/* Display name: "Zuhause" for the home guess unless named, else the name. */
const char* embo_env_label(const EmboEnv* e, int idx);
/* Append a needs sample if 15 min have passed (fills gaps with the same values). */
void embo_env_hist_add(EmboEnv* e, uint32_t now, uint8_t satiety, uint8_t mood, uint8_t energy);
/* i = 0 oldest .. hist_count-1 newest */
const EmboHistSample* embo_env_hist_get(const EmboEnv* e, size_t i);
void embo_env_rename(EmboEnv* e, int idx, const char* name);
void embo_env_forget(EmboEnv* e, int idx);

/* ---- firmware ---- */
void embo_env_init(void);
/* Copy of the state (for the pet screen and the Studio). */
void embo_env_get(EmboEnv* out);
/* Networks of the last scan (strongest first); returns the count. */
size_t embo_env_last_scan(EmboScanAp* out, size_t max);
/* Ask for a scan now (runs in the background). allow_radio_on: may switch
 * Wi-Fi on just for the scan. Returns false if one is already running. */
bool embo_env_scan_request(bool allow_radio_on);
bool embo_env_scan_busy(void);
/* Result of the last finished scan (for the reaction on the pet screen). */
EmboEnvResult embo_env_last_result(uint32_t* seq);
/* Commands from the Studio: "scan", "rename.<i>.<name>", "forget.<i>". */
const char* embo_env_command(const char* cmd);

#ifdef __cplusplus
}
#endif
