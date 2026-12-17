/* Settings (apps_data/sdr/sdr.conf, key=value lines) and SD logs. */
#include "rf_spectrum.h"

#include <furi_hal_rtc.h>
#include <storage/storage.h>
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
    }
}

void sdr_settings_load(SdrSettings* s) {
    defaults(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SDR_CONF, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[512];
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
    char buf[512];
    const int n = snprintf(
        buf,
        sizeof(buf),
        "pocsag_hz=%lu\nmesh_link=%u\nmesh_baud=%u\nmeshtastic_host=%s\nmeshcore_host=%s\n"
        "log_to_sd=%u\n",
        (unsigned long)s->pocsag_hz,
        s->mesh_link,
        s->mesh_baud,
        s->meshtastic_host,
        s->meshcore_host,
        s->log_to_sd ? 1u : 0u);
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
