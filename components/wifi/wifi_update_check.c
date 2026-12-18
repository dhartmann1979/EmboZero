#include "wifi_update_check.h"

#include <furi.h>
#include <storage/storage.h>
#include <toolbox/fw_version.h>
#include <notification/notification_messages.h>
#include <string.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <fw_ota/fw_update_source.h>

#define TAG "WifiUpdChk"
#define UPDATE_CHECK_OPT_OUT "/ext/.no_update_check"
#define UPDATE_CHECK_DELAY_MS 8000
#define UPDATE_CHECK_RETRY_MS (10 * 60 * 1000)
#define UPDATE_CHECK_MAX_TRIES 3

static volatile bool check_running = false;
static volatile bool check_done = false; // einmal pro Start erfolgreich geprueft
static volatile uint8_t check_tries = 0;
static volatile uint32_t check_next_tick = 0;
static char available_version[32] = {0};

static void trim(char* s) {
    size_t n = strlen(s);
    while(n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
    size_t i = 0;
    while(s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')
        i++;
    if(i) memmove(s, s + i, strlen(s + i) + 1);
}

static bool fetch_version(char* out, size_t out_size) {
    esp_http_client_config_t cfg = {
        .url = FW_UPDATE_BASE_URL "/version.txt",
        .timeout_ms = 15000,
        .transport_type = HTTP_TRANSPORT_OVER_SSL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .skip_cert_common_name_check = false,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if(!client) return false;
    bool ok = false;
    if(esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        if(esp_http_client_get_status_code(client) == 200) {
            int len = esp_http_client_read(client, out, (int)out_size - 1);
            if(len > 0) {
                out[len] = '\0';
                trim(out);
                ok = out[0] != '\0';
            }
        }
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ok;
}

static void check_task(void* arg) {
    UNUSED(arg);
    vTaskDelay(pdMS_TO_TICKS(UPDATE_CHECK_DELAY_MS)); // Verbindung/DHCP/DNS zur Ruhe kommen lassen

    char remote[32] = {0};
    if(fetch_version(remote, sizeof(remote))) {
        check_done = true;
        if(strcmp(remote, FURI_ESP32_VERSION) != 0) {
            strncpy(available_version, remote, sizeof(available_version) - 1);
            FURI_LOG_I(TAG, "Firmware %s verfuegbar (laeuft: %s)", remote, FURI_ESP32_VERSION);
            NotificationApp* n = furi_record_open(RECORD_NOTIFICATION);
            notification_message(n, &sequence_blink_cyan_100);
            furi_record_close(RECORD_NOTIFICATION);
        } else {
            available_version[0] = '\0';
            FURI_LOG_I(TAG, "Firmware aktuell (%s)", remote);
        }
    } else {
        FURI_LOG_W(TAG, "version.txt nicht erreichbar (Versuch %u)", check_tries);
        check_next_tick = furi_get_tick() + furi_ms_to_ticks(UPDATE_CHECK_RETRY_MS);
    }
    check_running = false;
    vTaskDelete(NULL);
}

bool wifi_update_check_busy(void) {
    return check_running;
}

void wifi_update_check_poll(bool connected) {
    if(!connected || check_done || check_running) return;
    if(check_tries >= UPDATE_CHECK_MAX_TRIES) return;
    if(check_next_tick && (int32_t)(furi_get_tick() - check_next_tick) < 0) return;

    if(check_tries == 0) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        bool opt_out = storage_file_exists(storage, UPDATE_CHECK_OPT_OUT);
        furi_record_close(RECORD_STORAGE);
        if(opt_out) {
            check_done = true;
            FURI_LOG_I(TAG, "abgeschaltet (%s)", UPDATE_CHECK_OPT_OUT);
            return;
        }
    }

    check_tries++;
    check_running = true;
    // Interner DRAM-Stack (TLS braucht etwas Stack); niedrige Prioritaet.
    if(xTaskCreate(check_task, "WifiUpdChk", 6144, NULL, 2, NULL) != pdPASS) {
        check_running = false;
    }
}

bool wifi_update_check_available(char* out, size_t out_size) {
    if(!available_version[0]) return false;
    if(out && out_size) {
        strncpy(out, available_version, out_size - 1);
        out[out_size - 1] = '\0';
    }
    return true;
}
