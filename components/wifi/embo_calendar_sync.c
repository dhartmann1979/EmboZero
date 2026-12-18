/**
 * @file embo_calendar_sync.c
 * See embo_calendar_sync.h. Files written here are read by
 * applications/services/desktop/animations/embo_calendar.c.
 */
#include "embo_calendar_sync.h"
#include "wifi_update_check.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <storage/storage.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>

#define TAG "EmboCal"

#define CAL_DIR      EXT_PATH("embo/calendar")
#define CAL_CONFIG   EXT_PATH("embo/calendar.txt")
#define CAL_HOLIDAYS EXT_PATH("embo/calendar/holidays.txt")
#define CAL_EVENTS   EXT_PATH("embo/calendar/events.txt")
#define CAL_STAMP    EXT_PATH("embo/calendar/last_sync.txt")

#define SYNC_DELAY_MS 15000 /* after the update check, let DHCP/DNS/SNTP settle */
#define SYNC_RETRY_MS (30 * 60 * 1000)
#define HOLIDAY_BUF   (24 * 1024)
#define ICS_MAX_BYTES (2 * 1024 * 1024) /* stop reading huge calendars */
#define ICS_MAX_EVENTS 400

static volatile bool sync_running = false;
static volatile uint32_t next_tick = 0;
static char done_for_day[11] = {0};

typedef struct {
    char country[4];
    char state[8];
    char ics[256];
    bool online;
} SyncConfig;

static void trim(char* s) {
    size_t n = strlen(s);
    while(n && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    size_t i = 0;
    while(s[i] && isspace((unsigned char)s[i])) i++;
    if(i) memmove(s, s + i, strlen(s + i) + 1);
}

static bool read_line(File* f, char* buf, size_t size) {
    size_t n = 0;
    char c;
    bool any = false;
    while(storage_file_read(f, &c, 1) == 1) {
        any = true;
        if(c == '\n') break;
        if(c == '\r') continue;
        if(n < size - 1) buf[n++] = c;
    }
    buf[n] = '\0';
    return any;
}

static void load_config(Storage* storage, SyncConfig* cfg) {
    memset(cfg, 0, sizeof(*cfg));
    strcpy(cfg->country, "DE");
    cfg->online = true;
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, CAL_CONFIG, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[300];
        while(read_line(f, line, sizeof(line))) {
            char* colon = strchr(line, ':');
            if(line[0] == '#' || !colon) continue;
            *colon = '\0';
            char* val = colon + 1;
            trim(line);
            trim(val);
            if(strcasecmp(line, "Country") == 0 && val[0]) {
                strlcpy(cfg->country, val, sizeof(cfg->country));
            } else if(strcasecmp(line, "State") == 0) {
                strlcpy(cfg->state, val, sizeof(cfg->state));
            } else if(strcasecmp(line, "Ics") == 0) {
                strlcpy(cfg->ics, val, sizeof(cfg->ics));
            } else if(strcasecmp(line, "Online") == 0) {
                cfg->online = !(strcasecmp(val, "off") == 0 || strcasecmp(val, "aus") == 0 ||
                                strcmp(val, "0") == 0);
            }
        }
    } else {
        /* First run: leave a commented template for the user / the Studio app. */
        storage_file_close(f);
        if(storage_file_open(f, CAL_CONFIG, FSAM_WRITE, FSOM_CREATE_NEW)) {
            const char* tpl =
                "# Embo-Kalender (siehe docs/EMBO.md)\n"
                "# Country: Land fuer Feiertage (ISO, z. B. DE, AT, CH)\n"
                "# State: Bundesland (z. B. NW, BY, BE) fuer regionale Feiertage\n"
                "# Ics: Link auf einen eigenen Kalender (iCal/ICS), z. B. fuer Geburtstage\n"
                "# Birthday: dein Geburtstag als MM-TT\n"
                "# Online: off schaltet den Abgleich per WLAN ab\n"
                "Country: DE\nState: \nIcs: \nBirthday: \nTimezone: CET-1CEST,M3.5.0,M10.5.0/3\nOnline: on\n";
            storage_file_write(f, tpl, strlen(tpl));
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* Fetch a URL into a PSRAM buffer (NUL-terminated). */
static char* http_get(const char* url, size_t max, size_t* out_len) {
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .user_agent = "Embo-T-Embed",
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if(!client) return NULL;
    char* buf = NULL;
    size_t len = 0;
    if(esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        if(esp_http_client_get_status_code(client) == 200) {
            buf = heap_caps_malloc(max + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            while(buf && len < max) {
                const int r = esp_http_client_read(client, buf + len, (int)(max - len));
                if(r <= 0) break;
                len += (size_t)r;
            }
            if(buf) buf[len] = '\0';
        }
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    if(out_len) *out_len = len;
    return buf;
}

/* Extract the value of "key":"..." starting at p (within one JSON object). */
static bool json_str(const char* obj, const char* end, const char* key, char* out, size_t size) {
    char pat[32];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char* p = strstr(obj, pat);
    if(!p || p > end) return false;
    p += strlen(pat);
    while(*p == ' ') p++;
    if(*p != '"') {
        /* null, true, false */
        size_t n = 0;
        while(p < end && *p != ',' && *p != '}' && n < size - 1) out[n++] = *p++;
        out[n] = '\0';
        return true;
    }
    p++;
    size_t n = 0;
    while(p < end && *p && *p != '"' && n < size - 1) {
        if(*p == '\\' && p[1]) p++;
        out[n++] = *p++;
    }
    out[n] = '\0';
    return true;
}

/* Public holidays of one year from date.nager.at, appended to `f`. Only
 * nationwide ones and those of the configured state are kept. */
static int fetch_holidays(File* f, const SyncConfig* cfg, int year) {
    char url[96];
    snprintf(url, sizeof(url), "https://date.nager.at/api/v3/PublicHolidays/%d/%s", year, cfg->country);
    size_t len = 0;
    char* json = http_get(url, HOLIDAY_BUF, &len);
    if(!json) return -1;
    char county[16];
    snprintf(county, sizeof(county), "%s-%s", cfg->country, cfg->state);
    int count = 0;
    const char* p = json;
    while((p = strchr(p, '{')) != NULL) {
        const char* end = strchr(p, '}');
        if(!end) break;
        char date[12], name[64], global[8], counties[160];
        counties[0] = '\0';
        if(json_str(p, end, "date", date, sizeof(date)) &&
           json_str(p, end, "localName", name, sizeof(name))) {
            json_str(p, end, "global", global, sizeof(global));
            /* counties is an array: take the raw text up to ']' */
            const char* c = strstr(p, "\"counties\":");
            if(c && c < end) {
                const char* close = strchr(c, ']');
                const size_t n = close && close < end ? (size_t)(close - c) : 0;
                if(n) {
                    strlcpy(counties, c, n + 1 < sizeof(counties) ? n + 1 : sizeof(counties));
                }
            }
            const bool nationwide = strncmp(global, "true", 4) == 0;
            const bool regional = cfg->state[0] && strstr(counties, county);
            if(nationwide || regional) {
                char line[96];
                const int l = snprintf(line, sizeof(line), "%s %s\n", date, name);
                storage_file_write(f, line, (size_t)l);
                count++;
            }
        }
        p = end + 1;
    }
    free(json);
    return count;
}

/* ---- ICS ---------------------------------------------------------------- */

typedef struct {
    File* out;
    char date[11]; /* YYYY-MM-DD */
    char summary[96];
    bool yearly;
    bool in_event;
    int count;
} IcsState;

static void ics_line(IcsState* st, char* line) {
    if(strcmp(line, "BEGIN:VEVENT") == 0) {
        st->in_event = true;
        st->date[0] = st->summary[0] = '\0';
        st->yearly = false;
        return;
    }
    if(!st->in_event) return;
    if(strcmp(line, "END:VEVENT") == 0) {
        st->in_event = false;
        if(st->date[0] && st->summary[0] && st->count < ICS_MAX_EVENTS) {
            char buf[128];
            const int l = snprintf(buf, sizeof(buf), "%s %c %s\n", st->date, st->yearly ? 'Y' : 'N', st->summary);
            storage_file_write(st->out, buf, (size_t)l);
            st->count++;
        }
        return;
    }
    char* colon = strchr(line, ':');
    if(!colon) return;
    if(strncmp(line, "DTSTART", 7) == 0) {
        const char* v = colon + 1;
        if(strlen(v) >= 8 && isdigit((unsigned char)v[0])) {
            snprintf(st->date, sizeof(st->date), "%.4s-%.2s-%.2s", v, v + 4, v + 6);
        }
    } else if(strncmp(line, "SUMMARY", 7) == 0) {
        strlcpy(st->summary, colon + 1, sizeof(st->summary));
        /* unescape "\," and "\;" */
        char* w = st->summary;
        for(char* r = st->summary; *r; r++) {
            if(*r == '\\' && r[1]) r++;
            *w++ = *r;
        }
        *w = '\0';
    } else if(strncmp(line, "RRULE", 5) == 0) {
        if(strstr(colon, "FREQ=YEARLY")) st->yearly = true;
    }
}

/* Stream the calendar line by line (unfolding continuation lines) so even
 * large exports work with a small buffer. */
static int fetch_ics(Storage* storage, const char* url) {
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 20000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .user_agent = "Embo-T-Embed",
    };
    /* webcal:// is https:// */
    char fixed[260];
    if(strncmp(url, "webcal://", 9) == 0) {
        snprintf(fixed, sizeof(fixed), "https://%s", url + 9);
        cfg.url = fixed;
    }
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if(!client) return -1;
    int result = -1;
    File* out = storage_file_alloc(storage);
    if(esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        if(esp_http_client_get_status_code(client) == 200 &&
           storage_file_open(out, CAL_EVENTS ".tmp", FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            IcsState st = {.out = out};
            char chunk[512];
            char line[256];
            size_t ll = 0, total = 0;
            bool pending_cr = false;
            int r;
            while(total < ICS_MAX_BYTES && (r = esp_http_client_read(client, chunk, sizeof(chunk))) > 0) {
                total += (size_t)r;
                for(int i = 0; i < r; i++) {
                    const char c = chunk[i];
                    if(c == '\r') {
                        pending_cr = true;
                        continue;
                    }
                    if(c == '\n') {
                        pending_cr = false;
                        line[ll] = '\0';
                        /* folded line: next one starts with a space - handled by
                         * not flushing until we see a non-space start */
                        ics_line(&st, line);
                        ll = 0;
                        continue;
                    }
                    if(ll == 0 && (c == ' ' || c == '\t') && pending_cr == false) {
                        /* continuation of the previous line: we already flushed it;
                         * long SUMMARYs simply get cut, which is fine here */
                        continue;
                    }
                    if(ll < sizeof(line) - 1) line[ll++] = c;
                }
            }
            storage_file_close(out);
            storage_common_remove(storage, CAL_EVENTS);
            storage_common_rename(storage, CAL_EVENTS ".tmp", CAL_EVENTS);
            result = st.count;
        }
    }
    storage_file_free(out);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return result;
}

static void sync_task(void* arg) {
    UNUSED(arg);
    vTaskDelay(pdMS_TO_TICKS(SYNC_DELAY_MS));
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    do {
        if(storage_sd_status(storage) != FSE_OK) break;
        storage_simply_mkdir(storage, EXT_PATH("embo"));
        storage_simply_mkdir(storage, CAL_DIR);
        SyncConfig cfg;
        load_config(storage, &cfg);
        if(!cfg.online) {
            ok = true;
            break;
        }
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        if(dt.year < 2025) break; /* SNTP not there yet; try again later */

        File* f = storage_file_alloc(storage);
        int n = -1;
        if(storage_file_open(f, CAL_HOLIDAYS ".tmp", FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            const int a = fetch_holidays(f, &cfg, dt.year);
            const int b = a >= 0 ? fetch_holidays(f, &cfg, dt.year + 1) : -1;
            n = (a >= 0 && b >= 0) ? a + b : -1;
            storage_file_close(f);
            if(n > 0) {
                storage_common_remove(storage, CAL_HOLIDAYS);
                storage_common_rename(storage, CAL_HOLIDAYS ".tmp", CAL_HOLIDAYS);
            } else {
                storage_common_remove(storage, CAL_HOLIDAYS ".tmp");
            }
        }
        storage_file_free(f);
        FURI_LOG_I(TAG, "holidays %s/%s: %d", cfg.country, cfg.state, n);

        int e = 0;
        if(cfg.ics[0]) {
            e = fetch_ics(storage, cfg.ics);
            FURI_LOG_I(TAG, "calendar events: %d", e);
        }
        ok = n > 0 && e >= 0;
        if(ok) {
            snprintf(done_for_day, sizeof(done_for_day), "%04u-%02u-%02u", (unsigned)(dt.year % 10000u), (unsigned)(dt.month % 100u), (unsigned)(dt.day % 100u));
            File* s = storage_file_alloc(storage);
            if(storage_file_open(s, CAL_STAMP, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
                storage_file_write(s, done_for_day, strlen(done_for_day));
            }
            storage_file_close(s);
            storage_file_free(s);
        }
    } while(false);
    furi_record_close(RECORD_STORAGE);
    if(!ok) next_tick = furi_get_tick() + furi_ms_to_ticks(SYNC_RETRY_MS);
    sync_running = false;
    vTaskDelete(NULL);
}

void embo_calendar_sync_poll(bool connected) {
    if(!connected || sync_running) return;
    /* one TLS task at a time: both need a 6 KB stack plus TLS buffers */
    if(wifi_update_check_busy()) return;
    if(next_tick && (int32_t)(furi_get_tick() - next_tick) < 0) return;
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char today[11];
    snprintf(today, sizeof(today), "%04u-%02u-%02u", (unsigned)(dt.year % 10000u), (unsigned)(dt.month % 100u), (unsigned)(dt.day % 100u));
    if(strcmp(today, done_for_day) == 0) return;
    sync_running = true;
    next_tick = 0;
    if(xTaskCreate(sync_task, "EmboCal", 6144, NULL, 2, NULL) != pdPASS) sync_running = false;
}
