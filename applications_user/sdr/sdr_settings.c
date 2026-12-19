/* Settings (apps_data/sdr/sdr.conf, key=value lines) and SD logs. */
#include "rf_spectrum.h"

#include <furi_hal_rtc.h>
#include <storage/storage.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define SDR_DIR  EXT_PATH("apps_data/sdr")
#define SDR_CONF EXT_PATH("apps_data/sdr/sdr.conf")

static void defaults(SdrSettings* s) {
    memset(s, 0, sizeof(*s));
    s->pocsag_hz = 439987500;
    s->mesh_link = MeshLinkWifi;
    s->mesh_baud = 0;
    s->log_to_sd = true;
    s->volume = 6;
    s->beep = true;
    s->spec_mode = 3; /* DisplaySplit */
    s->spec_avg = 0;
    s->spec_peak = 1;
    s->spec_range = 0;
    s->listen = ListenOff;
    s->squelch = 0;
    s->marker_step = 1;
    s->pocsag_tone_only = true;
    s->dmr_hz = 433450000;
    s->dmr_cc = 16;
    s->dmr_ts = 0;
    s->dmr_voice = true;
    s->dmr_data = false;
    s->dmr_proto = SdrProtoDmr;
}

/* Numeric settings: key, offset, size (1 or 4 bytes), signed, maximum. */
typedef struct {
    const char* key;
    size_t offset;
    uint8_t size;
    bool is_signed;
    int32_t min;
    int32_t max;
} NumKey;

#define NK(name, field, lo, hi) \
    {name, offsetof(SdrSettings, field), sizeof(((SdrSettings*)0)->field), false, lo, hi}
#define NKS(name, field, lo, hi) \
    {name, offsetof(SdrSettings, field), sizeof(((SdrSettings*)0)->field), true, lo, hi}

static const NumKey num_keys[] = {
    NK("volume", volume, 0, 10),
    NK("beep", beep, 0, 1),
    NK("spec_mode", spec_mode, 0, 3),
    NK("spec_avg", spec_avg, 0, 3),
    NK("spec_peak", spec_peak, 0, 2),
    NK("spec_range", spec_range, 0, 3),
    NK("spec_wf_speed", spec_wf_speed, 0, 2),
    NK("cc_preset", cc_preset, 0, 63),
    NK("listen", listen, 0, ListenCount - 1),
    NKS("squelch", squelch, -120, 0),
    NK("marker_step", marker_step, 0, 3),
    NK("pocsag_baud", pocsag_baud, 0, 3),
    NK("pocsag_tone_only", pocsag_tone_only, 0, 1),
    NK("dmr_cc", dmr_cc, 0, 16),
    NK("dmr_ts", dmr_ts, 0, 2),
    NK("dmr_voice", dmr_voice, 0, 1),
    NK("dmr_data", dmr_data, 0, 1),
    NK("dmr_step", dmr_step, 0, 2),
    NK("dmr_proto", dmr_proto, 0, 1),
    NK("scan_hop", scan_hop, 0, 6),
};

static void num_set(SdrSettings* s, const NumKey* k, long v) {
    if(v < k->min || v > k->max) return;
    uint8_t* p = (uint8_t*)s + k->offset;
    if(k->size == 1) {
        if(k->is_signed) {
            *(int8_t*)p = (int8_t)v;
        } else {
            *p = (uint8_t)v;
        }
    }
}

static long num_get(const SdrSettings* s, const NumKey* k) {
    const uint8_t* p = (const uint8_t*)s + k->offset;
    if(k->size == 1) return k->is_signed ? (long)*(const int8_t*)p : (long)*p;
    return 0;
}

static void apply(SdrSettings* s, const char* key, const char* value) {
    if(!strcmp(key, "pocsag_hz")) {
        s->pocsag_hz = (uint32_t)strtoul(value, NULL, 10);
    } else if(!strcmp(key, "mesh_link")) {
        const int v = atoi(value);
        if(v >= 0 && v < MeshLinkCount) s->mesh_link = (uint8_t)v;
    } else if(!strcmp(key, "mesh_baud")) {
        const int v = atoi(value);
        if(v >= 0 && v < sdr_mesh_baud_count()) s->mesh_baud = (uint8_t)v;
    } else if(!strcmp(key, "meshtastic_host")) {
        snprintf(s->meshtastic_host, sizeof(s->meshtastic_host), "%s", value);
    } else if(!strcmp(key, "meshcore_host")) {
        snprintf(s->meshcore_host, sizeof(s->meshcore_host), "%s", value);
    } else if(!strcmp(key, "log_to_sd")) {
        s->log_to_sd = atoi(value) != 0;
    } else if(!strcmp(key, "dmr_hz")) {
        s->dmr_hz = (uint32_t)strtoul(value, NULL, 10);
    } else {
        for(size_t i = 0; i < COUNT_OF(num_keys); i++) {
            if(!strcmp(key, num_keys[i].key)) {
                num_set(s, &num_keys[i], strtol(value, NULL, 10));
                break;
            }
        }
    }
}

void sdr_settings_load(SdrSettings* s) {
    defaults(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SDR_CONF, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[1024];
        const size_t n = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[n] = '\0';
        char* line = buf;
        while(line && *line) {
            char* next = strchr(line, '\n');
            if(next) *next++ = '\0';
            char* cr = strchr(line, '\r');
            if(cr) *cr = '\0';
            char* eq = strchr(line, '=');
            if(eq) {
                *eq = '\0';
                apply(s, line, eq + 1);
            }
            line = next;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void sdr_settings_save(const SdrSettings* s) {
    char buf[1024];
    int n = snprintf(
        buf,
        sizeof(buf),
        "pocsag_hz=%lu\nmesh_link=%u\nmesh_baud=%u\nmeshtastic_host=%s\nmeshcore_host=%s\n"
        "log_to_sd=%u\ndmr_hz=%lu\n",
        (unsigned long)s->pocsag_hz,
        s->mesh_link,
        s->mesh_baud,
        s->meshtastic_host,
        s->meshcore_host,
        s->log_to_sd ? 1u : 0u,
        (unsigned long)s->dmr_hz);
    for(size_t i = 0; i < COUNT_OF(num_keys) && n > 0 && n < (int)sizeof(buf); i++) {
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%s=%ld\n", num_keys[i].key, num_get(s, &num_keys[i]));
    }
    if(n < 0) return;
    if(n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SDR_DIR);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SDR_CONF, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, buf, (size_t)n);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void sdr_clock(char* out, size_t len) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    snprintf(out, len, "%02u:%02u", dt.hour, dt.minute);
}

/* One line per event: "YYYY-MM-DD HH:MM:SS;<line>". */
void sdr_log(RfSpectrumApp* app, const char* name, const char* line) {
    UNUSED(app);
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char path[64], stamp[24];
    snprintf(path, sizeof(path), "%s/%s", SDR_DIR, name);
    snprintf(
        stamp,
        sizeof(stamp),
        "%04u-%02u-%02u %02u:%02u:%02u;",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SDR_DIR);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        storage_file_write(file, stamp, strlen(stamp));
        storage_file_write(file, line, strlen(line));
        storage_file_write(file, "\n", 1);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}
