#include "embo_env.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define MATCH_MIN_PCT 50 /* overlap of the smaller set */

void embo_env_reset(EmboEnv* e) {
    memset(e, 0, sizeof(*e));
    e->current = -1;
}

uint32_t embo_env_hash_bssid(const uint8_t b[6]) {
    /* FNV-1a, never 0 (0 marks a free slot) */
    uint32_t h = 2166136261u;
    for(int i = 0; i < 6; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h ? h : 1;
}

static size_t place_size(const EmboPlace* p) {
    size_t n = 0;
    for(size_t i = 0; i < EMBO_ENV_PLACE_APS; i++)
        if(p->ap[i]) n++;
    return n;
}

static int place_find_ap(const EmboPlace* p, uint32_t h) {
    for(int i = 0; i < EMBO_ENV_PLACE_APS; i++)
        if(p->ap[i] == h) return i;
    return -1;
}

int embo_env_match(const EmboEnv* e, const uint32_t* ap, size_t n, int* score_pct) {
    int best = -1, best_pct = 0;
    size_t best_inter = 0;
    for(int i = 0; i < e->count; i++) {
        const EmboPlace* p = &e->places[i];
        const size_t ps = place_size(p);
        if(!ps || !n) continue;
        size_t inter = 0;
        for(size_t k = 0; k < n; k++)
            if(place_find_ap(p, ap[k]) >= 0) inter++;
        const size_t small = ps < n ? ps : n;
        const int pct = (int)(inter * 100 / small);
        /* one shared network is enough only if one side has just that one */
        if(inter == 0 || (inter < 2 && small > 1)) continue;
        if(pct > best_pct || (pct == best_pct && inter > best_inter)) {
            best = i;
            best_pct = pct;
            best_inter = inter;
        }
    }
    if(best_pct < MATCH_MIN_PCT) best = -1;
    if(score_pct) *score_pct = best >= 0 ? best_pct : 0;
    return best;
}

static void place_learn_aps(EmboPlace* p, const uint32_t* ap, size_t n) {
    for(size_t k = 0; k < n; k++) {
        int i = place_find_ap(p, ap[k]);
        if(i >= 0) {
            if(p->ap_seen[i] < 255) p->ap_seen[i]++;
            continue;
        }
        /* free slot, else replace the least seen network */
        int slot = -1;
        for(int j = 0; j < EMBO_ENV_PLACE_APS; j++) {
            if(!p->ap[j]) {
                slot = j;
                break;
            }
            if(slot < 0 || p->ap_seen[j] < p->ap_seen[slot]) slot = j;
        }
        p->ap[slot] = ap[k];
        p->ap_seen[slot] = 1;
    }
}

static void copy_name(char* dst, const char* src) {
    size_t i = 0;
    for(; src[i] && i < EMBO_ENV_NAME_LEN - 1; i++) {
        const unsigned char c = (unsigned char)src[i];
        dst[i] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
    }
    dst[i] = 0;
}

static int new_place_slot(EmboEnv* e) {
    if(e->count < EMBO_ENV_PLACES) return e->count++;
    /* full: replace the place with the least time that the owner did not name
     * and that is not where Embo is right now */
    int slot = -1;
    for(int i = 0; i < EMBO_ENV_PLACES; i++) {
        if(e->places[i].named || i == e->current) continue;
        if(slot < 0 || e->places[i].minutes < e->places[slot].minutes) slot = i;
    }
    if(slot < 0) slot = e->current == 0 ? 1 : 0;
    return slot;
}

EmboEnvResult embo_env_learn(
    EmboEnv* e,
    const EmboScanAp* aps,
    size_t n,
    uint32_t now,
    int hour,
    int* place) {
    if(place) *place = -1;
    if(n == 0) {
        /* no networks at all: somewhere new and quiet, nothing to learn */
        e->current = -1;
        e->last_aps = 0;
        e->last_scan_ts = now;
        e->scans_total++;
        return EmboEnvResultNone;
    }
    if(n > EMBO_ENV_SCAN_APS) n = EMBO_ENV_SCAN_APS;
    uint32_t h[EMBO_ENV_SCAN_APS];
    for(size_t k = 0; k < n; k++)
        h[k] = embo_env_hash_bssid(aps[k].bssid);

    EmboEnvResult r;
    int idx = embo_env_match(e, h, n, NULL);
    if(idx < 0) {
        idx = new_place_slot(e);
        EmboPlace* p = &e->places[idx];
        memset(p, 0, sizeof(*p));
        const char* nm = "Ort";
        for(size_t k = 0; k < n; k++)
            if(aps[k].ssid[0]) {
                nm = aps[k].ssid;
                break;
            }
        copy_name(p->name, nm);
        p->first_ts = now;
        p->visits = 1;
        r = EmboEnvResultNew;
        e->arrived_ts = now;
    } else if(idx != e->current) {
        e->places[idx].visits++;
        e->arrived_ts = now;
        r = EmboEnvResultArrived;
    } else {
        r = EmboEnvResultKnown;
        const uint32_t gap = now - e->last_scan_ts;
        if(e->last_scan_ts && now > e->last_scan_ts && gap <= EMBO_ENV_SAME_GAP_S) {
            const uint32_t m = (gap + 30) / 60;
            EmboPlace* p = &e->places[idx];
            p->minutes += m;
            if(hour >= 0 && hour < 24) {
                const uint32_t v = p->hour_min[hour] + m;
                p->hour_min[hour] = v > 0xFFFF ? 0xFFFF : (uint16_t)v;
            }
        }
    }
    EmboPlace* p = &e->places[idx];
    place_learn_aps(p, h, n);
    if(p->scans < 0xFFFF) p->scans++;
    p->last_ts = now;
    e->current = (int8_t)idx;
    e->last_aps = (uint16_t)n;
    e->last_scan_ts = now;
    e->scans_total++;
    if(place) *place = idx;
    return r;
}

int embo_env_home(const EmboEnv* e) {
    int best = -1;
    uint32_t best_min = 60;
    for(int i = 0; i < e->count; i++) {
        uint32_t night = 0;
        for(int hh = 0; hh < 24; hh++)
            if(hh >= 22 || hh < 6) night += e->places[i].hour_min[hh];
        if(night >= best_min) {
            best_min = night;
            best = i;
        }
    }
    return best;
}

const char* embo_env_label(const EmboEnv* e, int idx) {
    if(idx < 0 || idx >= e->count) return "unterwegs";
    const EmboPlace* p = &e->places[idx];
    if(!p->named && idx == embo_env_home(e)) return "Zuhause";
    return p->name[0] ? p->name : "Ort";
}

void embo_env_hist_add(EmboEnv* e, uint32_t now, uint8_t satiety, uint8_t mood, uint8_t energy) {
    const EmboHistSample s = {satiety, mood, energy, e->current};
    if(e->hist_count && now >= e->hist_ts && now - e->hist_ts < EMBO_ENV_HIST_STEP_S) return;
    if(!e->hist_count || now < e->hist_ts) {
        e->hist[e->hist_head] = s;
        e->hist_head = (e->hist_head + 1) % EMBO_ENV_HIST;
        if(e->hist_count < EMBO_ENV_HIST) e->hist_count++;
        e->hist_ts = now;
        return;
    }
    /* device was off for a while: repeat the newest values for the gap */
    uint32_t steps = (now - e->hist_ts) / EMBO_ENV_HIST_STEP_S;
    if(steps > EMBO_ENV_HIST) steps = EMBO_ENV_HIST;
    const EmboHistSample* prev = embo_env_hist_get(e, e->hist_count - 1);
    const EmboHistSample fill = {prev->satiety, prev->mood, prev->energy, -1};
    for(uint32_t i = 0; i < steps; i++) {
        e->hist[e->hist_head] = i + 1 == steps ? s : fill;
        e->hist_head = (e->hist_head + 1) % EMBO_ENV_HIST;
        if(e->hist_count < EMBO_ENV_HIST) e->hist_count++;
    }
    e->hist_ts += steps * EMBO_ENV_HIST_STEP_S;
}

const EmboHistSample* embo_env_hist_get(const EmboEnv* e, size_t i) {
    const size_t start = (e->hist_head + EMBO_ENV_HIST - e->hist_count) % EMBO_ENV_HIST;
    return &e->hist[(start + i) % EMBO_ENV_HIST];
}

void embo_env_rename(EmboEnv* e, int idx, const char* name) {
    if(idx < 0 || idx >= e->count) return;
    EmboPlace* p = &e->places[idx];
    if(name && name[0]) {
        copy_name(p->name, name);
        p->named = 1;
    } else {
        p->named = 0;
    }
}

void embo_env_forget(EmboEnv* e, int idx) {
    if(idx < 0 || idx >= e->count) return;
    for(int i = idx; i + 1 < e->count; i++)
        e->places[i] = e->places[i + 1];
    e->count--;
    memset(&e->places[e->count], 0, sizeof(EmboPlace));
    if(e->current == idx) {
        e->current = -1;
    } else if(e->current > idx) {
        e->current--;
    }
    for(size_t i = 0; i < EMBO_ENV_HIST; i++) {
        if(e->hist[i].place == idx) {
            e->hist[i].place = -1;
        } else if(e->hist[i].place > idx) {
            e->hist[i].place--;
        }
    }
}

/* ------------------------------------------------------------------ */
#ifndef EMBO_ENV_HOST
#include "embo_pet.h"
#include <furi.h>
#include <furi_hal_rtc.h>
#include <storage/storage.h>
#include <loader/loader.h>
#include <esp_heap_caps.h>
#include <wlan_hal.h>
#include <rpc_stats.h>

#define TAG         "EmboEnv"
#define ENV_DIR     EXT_PATH("embo")
#define ENV_FILE    EXT_PATH("embo/places.dat")
#define ENV_MAGIC   0x56454245u /* "EBEV" */
#define ENV_VERSION 1u
#define AUTO_SCAN_S (10u * 60u)
#define TICK_MS     (60u * 1000u)

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t size;
} EmboEnvFileHeader;

static FuriMutex* env_mutex = NULL;
static EmboEnv* env = NULL; /* PSRAM */
static EmboScanAp* last_scan = NULL;
static size_t last_scan_n = 0;
static bool loaded = false;
static bool dirty = false;
static FuriThread* worker = NULL;
static FuriTimer* tick_timer = NULL;
static volatile bool req_scan = false;
static volatile bool req_radio = false;
static volatile bool busy = false;
static volatile uint32_t result_seq = 0;
static volatile EmboEnvResult result_last = EmboEnvResultNone;
static uint32_t last_auto_try = 0;

static void now_and_hour(uint32_t* now, int* hour) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    *now = furi_hal_rtc_get_timestamp();
    *hour = (dt.year >= 2025 && dt.year < 2100) ? dt.hour : -1;
}

static void env_load(void) {
    loaded = true;
    if(!furi_record_exists(RECORD_STORAGE)) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    EmboEnvFileHeader hd;
    if(storage_file_open(f, ENV_FILE, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, &hd, sizeof(hd)) == sizeof(hd) && hd.magic == ENV_MAGIC &&
       hd.version == ENV_VERSION && hd.size == sizeof(EmboEnv)) {
        EmboEnv* tmp = heap_caps_malloc(sizeof(EmboEnv), MALLOC_CAP_SPIRAM);
        if(tmp && storage_file_read(f, tmp, sizeof(EmboEnv)) == sizeof(EmboEnv) &&
           tmp->count <= EMBO_ENV_PLACES && tmp->hist_count <= EMBO_ENV_HIST &&
           tmp->hist_head < EMBO_ENV_HIST) {
            *env = *tmp;
            if(env->current >= env->count) env->current = -1;
        }
        free(tmp);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void env_save(void) {
    if(!furi_record_exists(RECORD_STORAGE)) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(storage_sd_status(storage) == FSE_OK) {
        storage_simply_mkdir(storage, ENV_DIR);
        File* f = storage_file_alloc(storage);
        const EmboEnvFileHeader hd = {ENV_MAGIC, ENV_VERSION, sizeof(EmboEnv)};
        if(storage_file_open(f, ENV_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(f, &hd, sizeof(hd));
            storage_file_write(f, env, sizeof(EmboEnv));
            dirty = false;
        }
        storage_file_close(f);
        storage_file_free(f);
    }
    furi_record_close(RECORD_STORAGE);
}

static int cmp_rssi(const void* a, const void* b) {
    return ((const EmboScanAp*)b)->rssi - ((const EmboScanAp*)a)->rssi;
}

/* Scan in the worker thread. Returns false if the radio could not be used
 * (then nothing is learnt). */
static bool env_scan(bool allow_radio_on) {
    bool started_here = false;
    if(!wlan_hal_is_started()) {
        if(!allow_radio_on) return false;
        if(!wlan_hal_start()) return false;
        started_here = true;
    }
    wifi_ap_record_t* rec = NULL;
    uint16_t cnt = 0;
    wlan_hal_scan(&rec, &cnt, 40);
    if(started_here) wlan_hal_stop();

    EmboScanAp* aps = heap_caps_calloc(cnt ? cnt : 1, sizeof(EmboScanAp), MALLOC_CAP_SPIRAM);
    size_t n = 0;
    if(aps) {
        for(uint16_t i = 0; i < cnt; i++) {
            EmboScanAp* a = &aps[n];
            memcpy(a->bssid, rec[i].bssid, 6);
            /* locally administered addresses (phone hotspots, randomised
             * MACs) travel with people and say nothing about the place */
            if(rec[i].bssid[0] & 0x02) continue;
            snprintf(a->ssid, sizeof(a->ssid), "%s", (const char*)rec[i].ssid);
            a->rssi = rec[i].rssi;
            a->channel = rec[i].primary;
            n++;
        }
        qsort(aps, n, sizeof(EmboScanAp), cmp_rssi);
    }
    free(rec);
    if(!aps) return false;
    /* a scan that the radio refused (another app owns it) returns nothing:
     * only an explicit scan may conclude "no networks here" */
    if(n == 0 && cnt == 0 && !allow_radio_on) {
        free(aps);
        return false;
    }

    uint32_t now;
    int hour;
    now_and_hour(&now, &hour);
    int place = -1;
    furi_mutex_acquire(env_mutex, FuriWaitForever);
    const EmboEnvResult r = embo_env_learn(env, aps, n, now, hour, &place);
    const size_t keep = n < EMBO_ENV_SCAN_APS ? n : EMBO_ENV_SCAN_APS;
    if(last_scan) memcpy(last_scan, aps, keep * sizeof(EmboScanAp));
    last_scan_n = keep;
    dirty = true;
    furi_mutex_release(env_mutex);
    free(aps);

    FURI_LOG_I(TAG, "scan: %u networks (%u used) -> place %d result %d", cnt, (unsigned)n, place, r);
    if(r == EmboEnvResultNew) embo_pet_add_mood(8); /* curious about new places */
    result_last = r;
    result_seq++;
    return true;
}

static int32_t env_worker(void* ctx) {
    UNUSED(ctx);
    busy = true;
    if(!loaded) {
        furi_mutex_acquire(env_mutex, FuriWaitForever);
        env_load();
        furi_mutex_release(env_mutex);
    }
    /* needs history */
    EmboPet pet;
    embo_pet_get(&pet);
    uint32_t now;
    int hour;
    now_and_hour(&now, &hour);
    furi_mutex_acquire(env_mutex, FuriWaitForever);
    const uint16_t before = env->hist_count;
    const uint32_t before_ts = env->hist_ts;
    embo_env_hist_add(
        env, now, (uint8_t)(pet.satiety + 0.5f), (uint8_t)(pet.mood + 0.5f), (uint8_t)(pet.energy + 0.5f));
    if(env->hist_count != before || env->hist_ts != before_ts) dirty = true;
    furi_mutex_release(env_mutex);

    if(req_scan) {
        const bool radio = req_radio;
        req_scan = false;
        req_radio = false;
        if(!env_scan(radio)) {
            result_last = EmboEnvResultNone;
            result_seq++;
        }
    } else if(now - last_auto_try >= AUTO_SCAN_S || now < last_auto_try) {
        /* automatic: only with Wi-Fi already on and no app open (a scan
         * interrupts traffic for a moment, e.g. FRN audio) */
        last_auto_try = now;
        Loader* loader = furi_record_open(RECORD_LOADER);
        const bool idle = !loader_is_locked(loader);
        furi_record_close(RECORD_LOADER);
        if(idle && wlan_hal_is_started()) env_scan(false);
    }

    if(dirty) {
        furi_mutex_acquire(env_mutex, FuriWaitForever);
        env_save();
        furi_mutex_release(env_mutex);
    }
    busy = false;
    return 0;
}

static void env_kick(void) {
    if(!worker) return;
    if(furi_thread_get_state(worker) != FuriThreadStateStopped) return;
    furi_thread_start(worker);
}

static void env_tick(void* ctx) {
    UNUSED(ctx);
    env_kick();
}

/* ---- Studio: "embopet" property category ---- */
static void list_u8(FuriString* v, const EmboEnv* e, int which) {
    furi_string_reset(v);
    for(size_t i = 0; i < e->hist_count; i++) {
        const EmboHistSample* h = embo_env_hist_get(e, i);
        const int x = which == 0 ? h->satiety : which == 1 ? h->mood : which == 2 ? h->energy : h->place;
        furi_string_cat_printf(v, i ? ",%d" : "%d", x);
    }
}

static void embo_env_rpc_get(PropertyValueCallback out, char sep, void* context) {
    FuriString* key = furi_string_alloc();
    FuriString* value = furi_string_alloc();
    FuriString* list = furi_string_alloc();
    PropertyValueContext ctx = {
        .key = key, .value = value, .out = out, .sep = sep, .last = false, .context = context};
    EmboEnv* e = heap_caps_malloc(sizeof(EmboEnv), MALLOC_CAP_SPIRAM);
    EmboScanAp scan[EMBO_ENV_SCAN_APS];
    size_t scan_n = 0;
    if(e) {
        embo_env_get(e);
        scan_n = embo_env_last_scan(scan, EMBO_ENV_SCAN_APS);
    }
    EmboPet pet;
    embo_pet_get(&pet);
    uint32_t now;
    int hour;
    now_and_hour(&now, &hour);

    property_value_out(&ctx, NULL, 2, "format", "major", "1");
    property_value_out(&ctx, "%lu", 2, "time", "now", (unsigned long)now);
    property_value_out(&ctx, "%d", 2, "pet", "satiety", (int)(pet.satiety + 0.5f));
    property_value_out(&ctx, "%d", 2, "pet", "mood", (int)(pet.mood + 0.5f));
    property_value_out(&ctx, "%d", 2, "pet", "energy", (int)(pet.energy + 0.5f));
    property_value_out(&ctx, NULL, 2, "pet", "sleeping", pet.sleeping ? "1" : "0");
    property_value_out(&ctx, "%d", 2, "pet", "look", (int)embo_pet_look(&pet));
    property_value_out(&ctx, "%lu", 2, "pet", "born", (unsigned long)pet.born_ts);
    property_value_out(&ctx, "%lu", 2, "pet", "last_pet", (unsigned long)pet.last_pet_ts);
    if(e) {
        property_value_out(&ctx, NULL, 2, "env", "wifi", wlan_hal_is_started() ? "1" : "0");
        property_value_out(&ctx, NULL, 2, "env", "busy", embo_env_scan_busy() ? "1" : "0");
        property_value_out(&ctx, "%d", 2, "env", "current", (int)e->current);
        property_value_out(&ctx, NULL, 2, "env", "label", embo_env_label(e, e->current));
        property_value_out(&ctx, "%d", 2, "env", "home", embo_env_home(e));
        property_value_out(&ctx, "%lu", 2, "env", "arrived", (unsigned long)e->arrived_ts);
        property_value_out(&ctx, "%lu", 2, "env", "last_scan", (unsigned long)e->last_scan_ts);
        property_value_out(&ctx, "%u", 2, "env", "last_aps", (unsigned)e->last_aps);
        property_value_out(&ctx, "%lu", 2, "env", "scans", (unsigned long)e->scans_total);
        property_value_out(&ctx, "%u", 2, "env", "count", (unsigned)e->count);
        char idx[8];
        for(int i = 0; i < e->count; i++) {
            const EmboPlace* p = &e->places[i];
            snprintf(idx, sizeof(idx), "%d", i);
            property_value_out(&ctx, NULL, 3, "place", idx, "name", p->name);
            property_value_out(&ctx, NULL, 3, "place", idx, "label", embo_env_label(e, i));
            property_value_out(&ctx, NULL, 3, "place", idx, "named", p->named ? "1" : "0");
            property_value_out(&ctx, "%lu", 3, "place", idx, "minutes", (unsigned long)p->minutes);
            property_value_out(&ctx, "%u", 3, "place", idx, "visits", (unsigned)p->visits);
            property_value_out(&ctx, "%u", 3, "place", idx, "scans", (unsigned)p->scans);
            property_value_out(&ctx, "%lu", 3, "place", idx, "first", (unsigned long)p->first_ts);
            property_value_out(&ctx, "%lu", 3, "place", idx, "last", (unsigned long)p->last_ts);
            size_t aps = 0;
            for(size_t k = 0; k < EMBO_ENV_PLACE_APS; k++)
                if(p->ap[k]) aps++;
            property_value_out(&ctx, "%u", 3, "place", idx, "networks", (unsigned)aps);
            furi_string_reset(list);
            for(int hh = 0; hh < 24; hh++)
                furi_string_cat_printf(list, hh ? ",%u" : "%u", p->hour_min[hh]);
            property_value_out(&ctx, NULL, 3, "place", idx, "hours", furi_string_get_cstr(list));
        }
        for(size_t i = 0; i < scan_n; i++) {
            snprintf(idx, sizeof(idx), "%u", (unsigned)i);
            property_value_out(&ctx, NULL, 3, "scan", idx, "ssid", scan[i].ssid);
            property_value_out(&ctx, "%d", 3, "scan", idx, "rssi", (int)scan[i].rssi);
            property_value_out(&ctx, "%u", 3, "scan", idx, "ch", (unsigned)scan[i].channel);
        }
        property_value_out(&ctx, "%u", 2, "hist", "step", (unsigned)EMBO_ENV_HIST_STEP_S);
        property_value_out(&ctx, "%lu", 2, "hist", "end", (unsigned long)e->hist_ts);
        static const char* const names[4] = {"satiety", "mood", "energy", "place"};
        for(int w = 0; w < 4; w++) {
            list_u8(list, e, w);
            property_value_out(&ctx, NULL, 2, "hist", names[w], furi_string_get_cstr(list));
        }
    }
    ctx.last = true;
    property_value_out(&ctx, "%u", 2, "hist", "count", e ? (unsigned)e->hist_count : 0u);
    free(e);
    furi_string_free(list);
    furi_string_free(key);
    furi_string_free(value);
}

/* "embo.pet.<action>" and "embo.env.<command>" from the Studio */
static const char* embo_env_rpc_command(const char* cmd) {
    if(!strncmp(cmd, "pet.", 4)) {
        const char* a = cmd + 4;
        EmboPetAction act;
        if(!strcmp(a, "feed")) {
            act = EmboPetFeed;
        } else if(!strcmp(a, "pet")) {
            act = EmboPetPet;
        } else if(!strcmp(a, "play")) {
            act = EmboPetPlay;
        } else if(!strcmp(a, "sleep")) {
            act = EmboPetSleep;
        } else {
            return "unknown";
        }
        static const char* const res[] = {"ok", "full", "too_tired", "woke_up", "fell_asleep", "little"};
        const EmboPetResult r = embo_pet_do(act);
        return (unsigned)r < sizeof(res) / sizeof(res[0]) ? res[r] : "ok";
    }
    if(!strncmp(cmd, "env.", 4)) return embo_env_command(cmd + 4);
    return "unknown";
}

void embo_env_init(void) {
    if(env_mutex) return;
    env = heap_caps_calloc(1, sizeof(EmboEnv), MALLOC_CAP_SPIRAM);
    last_scan = heap_caps_calloc(EMBO_ENV_SCAN_APS, sizeof(EmboScanAp), MALLOC_CAP_SPIRAM);
    if(!env) return;
    embo_env_reset(env);
    env_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    /* the stack exists only while the worker runs */
    worker = furi_thread_alloc_ex("EmboEnv", 4096, env_worker, NULL);
    furi_thread_set_priority(worker, FuriThreadPriorityLow);
    tick_timer = furi_timer_alloc(env_tick, FuriTimerTypePeriodic, NULL);
    furi_timer_start(tick_timer, furi_ms_to_ticks(TICK_MS));
    rpc_embo_pet_register(embo_env_rpc_get, embo_env_rpc_command);
}

void embo_env_get(EmboEnv* out) {
    if(!env_mutex) {
        embo_env_reset(out);
        return;
    }
    furi_mutex_acquire(env_mutex, FuriWaitForever);
    if(!loaded) env_load();
    *out = *env;
    furi_mutex_release(env_mutex);
}

size_t embo_env_last_scan(EmboScanAp* out, size_t max) {
    if(!env_mutex || !last_scan) return 0;
    furi_mutex_acquire(env_mutex, FuriWaitForever);
    const size_t n = last_scan_n < max ? last_scan_n : max;
    memcpy(out, last_scan, n * sizeof(EmboScanAp));
    furi_mutex_release(env_mutex);
    return n;
}

bool embo_env_scan_request(bool allow_radio_on) {
    if(!worker || busy || req_scan) return false;
    req_radio = allow_radio_on;
    req_scan = true;
    if(furi_thread_get_state(worker) == FuriThreadStateStopped) {
        env_kick();
    }
    return true;
}

bool embo_env_scan_busy(void) {
    return req_scan || busy;
}

EmboEnvResult embo_env_last_result(uint32_t* seq) {
    if(seq) *seq = result_seq;
    return result_last;
}

const char* embo_env_command(const char* cmd) {
    if(!env_mutex) return "off";
    if(!strcmp(cmd, "scan")) {
        /* from the Studio: never switch the radio on (it may run over BLE) */
        if(!wlan_hal_is_started()) return "wifi_off";
        return embo_env_scan_request(false) ? "ok" : "busy";
    }
    if(!strncmp(cmd, "rename.", 7) || !strncmp(cmd, "forget.", 7)) {
        char* end = NULL;
        const long idx = strtol(cmd + 7, &end, 10);
        furi_mutex_acquire(env_mutex, FuriWaitForever);
        if(!loaded) env_load();
        const bool ok = end && end != cmd + 7 && idx >= 0 && idx < env->count;
        if(ok) {
            if(cmd[0] == 'r') {
                embo_env_rename(env, (int)idx, *end == '.' ? end + 1 : "");
            } else {
                embo_env_forget(env, (int)idx);
            }
            env_save();
        }
        furi_mutex_release(env_mutex);
        return ok ? "ok" : "invalid";
    }
    return "unknown";
}
#endif
