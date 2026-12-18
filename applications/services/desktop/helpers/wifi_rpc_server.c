/* RPC über WLAN mit Kopplung und mDNS – siehe wifi_rpc_server.h */

#include "wifi_rpc_server.h"

#include <furi.h>
#include <furi_hal_version.h>
#include <furi_hal_memory.h>
#include <rpc/rpc.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <toolbox/fw_version.h>
#include <wlan_hal.h>

#include <esp_random.h>
#include <nvs.h>
#include <mdns.h>
#include <lwip/sockets.h>
#include <string.h>
#include <stdio.h>

#define TAG "WifiRpc"

#define WIFI_RPC_OPT_OUT    "/ext/.no_wifi_rpc"
#define WIFI_RPC_SERVICE    "_tembed-rpc"
#define WIFI_RPC_NVS_NS     "tembed_rpc"
#define WIFI_RPC_NVS_KEY    "tokens"
#define WIFI_RPC_MAX_TOKENS 8
#define WIFI_RPC_TOKEN_LEN  16 /* Bytes, als 32 Hex-Zeichen uebertragen */

typedef struct {
    uint8_t token[WIFI_RPC_MAX_TOKENS][WIFI_RPC_TOKEN_LEN];
    uint8_t count;
} TokenStore;

typedef struct {
    int sock;
    volatile bool open;
} Conn;

static FuriThread* server_thread = NULL;
static bool mdns_up = false;

/* ---------- Schluessel (NVS) ---------- */

static void tokens_load(TokenStore* t) {
    memset(t, 0, sizeof(*t));
    nvs_handle_t h;
    if(nvs_open(WIFI_RPC_NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = sizeof(*t);
    if(nvs_get_blob(h, WIFI_RPC_NVS_KEY, t, &len) != ESP_OK || len != sizeof(*t) ||
       t->count > WIFI_RPC_MAX_TOKENS) {
        memset(t, 0, sizeof(*t));
    }
    nvs_close(h);
}

/* Runs on an internal-RAM stack: nvs_commit switches the flash cache off, and this
 * server's Furi thread has its stack in PSRAM (DoubleException otherwise). */
static void tokens_save_internal(void* ctx) {
    TokenStore copy;
    memcpy(&copy, ctx, sizeof(copy));
    nvs_handle_t h;
    if(nvs_open(WIFI_RPC_NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if(nvs_set_blob(h, WIFI_RPC_NVS_KEY, &copy, sizeof(copy)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

static void tokens_save(const TokenStore* t) {
    if(!furi_hal_memory_run_internal(tokens_save_internal, (void*)t)) {
        FURI_LOG_E(TAG, "Schluessel nicht gespeichert (kein interner RAM)");
    }
}

void wifi_rpc_server_forget_all(void) {
    TokenStore t;
    memset(&t, 0, sizeof(t));
    tokens_save(&t);
}

static bool hex_to_token(const char* s, uint8_t out[WIFI_RPC_TOKEN_LEN]) {
    if(strlen(s) != WIFI_RPC_TOKEN_LEN * 2) return false;
    for(size_t i = 0; i < WIFI_RPC_TOKEN_LEN; i++) {
        unsigned v;
        if(sscanf(s + i * 2, "%2x", &v) != 1) return false;
        out[i] = (uint8_t)v;
    }
    return true;
}

static bool token_known(const char* hex) {
    uint8_t want[WIFI_RPC_TOKEN_LEN];
    if(!hex_to_token(hex, want)) return false;
    TokenStore t;
    tokens_load(&t);
    bool ok = false;
    for(uint8_t i = 0; i < t.count; i++) {
        /* Vergleich ohne fruehen Abbruch */
        uint8_t diff = 0;
        for(size_t k = 0; k < WIFI_RPC_TOKEN_LEN; k++) diff |= t.token[i][k] ^ want[k];
        ok |= (diff == 0);
    }
    return ok;
}

static void token_add(const uint8_t tok[WIFI_RPC_TOKEN_LEN]) {
    TokenStore t;
    tokens_load(&t);
    if(t.count == WIFI_RPC_MAX_TOKENS) {
        /* aeltesten verwerfen */
        memmove(t.token[0], t.token[1], (WIFI_RPC_MAX_TOKENS - 1) * WIFI_RPC_TOKEN_LEN);
        t.count--;
    }
    memcpy(t.token[t.count++], tok, WIFI_RPC_TOKEN_LEN);
    tokens_save(&t);
}

/* ---------- Socket-Helfer ---------- */

static bool send_all(int sock, const uint8_t* p, size_t len) {
    while(len > 0) {
        int n = send(sock, p, len, 0);
        if(n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool send_line(int sock, const char* s) {
    return send_all(sock, (const uint8_t*)s, strlen(s)) && send_all(sock, (const uint8_t*)"\n", 1);
}

/* Liest eine Zeile (ohne \n), max. len-1 Zeichen, mit Zeitlimit in Sekunden. */
static bool recv_line(int sock, char* buf, size_t len, int timeout_s) {
    struct timeval tv = {.tv_sec = timeout_s, .tv_usec = 0};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    size_t n = 0;
    while(n + 1 < len) {
        char c;
        int r = recv(sock, &c, 1, 0);
        if(r <= 0) return false;
        if(c == '\n') break;
        if(c != '\r') buf[n++] = c;
    }
    buf[n] = '\0';
    return true;
}

/* ---------- Kopplung ---------- */

static bool pair(int sock, const char* app_name) {
    uint32_t code = esp_random() % 1000000;
    char line[48];
    snprintf(line, sizeof(line), "WAIT %06lu", (unsigned long)code);
    if(!send_line(sock, line)) return false;

    char text[128];
    snprintf(
        text,
        sizeof(text),
        "%.24s\nmoechte sich per WLAN\nverbinden. Code: %06lu",
        app_name[0] ? app_name : "Studio",
        (unsigned long)code);
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* msg = dialog_message_alloc();
    dialog_message_set_header(msg, "App koppeln?", 64, 2, AlignCenter, AlignTop);
    dialog_message_set_text(msg, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(msg, "Nein", NULL, "Ja");
    DialogMessageButton b = dialog_message_show(dialogs, msg);
    dialog_message_free(msg);
    furi_record_close(RECORD_DIALOGS);

    if(b != DialogMessageButtonRight) {
        send_line(sock, "DENIED");
        FURI_LOG_I(TAG, "Kopplung abgelehnt");
        return false;
    }
    uint8_t tok[WIFI_RPC_TOKEN_LEN];
    esp_fill_random(tok, sizeof(tok));
    token_add(tok);
    char out[8 + WIFI_RPC_TOKEN_LEN * 2];
    strcpy(out, "OK ");
    for(size_t i = 0; i < WIFI_RPC_TOKEN_LEN; i++) sprintf(out + 3 + i * 2, "%02x", tok[i]);
    FURI_LOG_I(TAG, "App gekoppelt: %s", app_name);
    return send_line(sock, out);
}

/* ---------- RPC-Sitzung ---------- */

static void rpc_send_cb(void* ctx, uint8_t* bytes, size_t len) {
    Conn* c = ctx;
    if(c->open && !send_all(c->sock, bytes, len)) c->open = false;
}

static void rpc_closed_cb(void* ctx) {
    Conn* c = ctx;
    c->open = false;
    shutdown(c->sock, SHUT_RDWR);
}

static void serve_rpc(int sock) {
    Rpc* rpc = furi_record_open(RECORD_RPC);
    Conn conn = {.sock = sock, .open = true};
    RpcSession* s = rpc_session_open(rpc, RpcOwnerUart);
    if(!s) {
        send_line(sock, "BUSY");
        furi_record_close(RECORD_RPC);
        return;
    }
    rpc_session_set_context(s, &conn);
    rpc_session_set_send_bytes_callback(s, rpc_send_cb);
    rpc_session_set_close_callback(s, rpc_closed_cb);
    FURI_LOG_I(TAG, "RPC-Sitzung ueber WLAN");

    struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    uint8_t buf[512];
    while(conn.open && wlan_hal_is_connected()) {
        int n = recv(sock, buf, sizeof(buf), 0);
        if(n == 0) break;
        if(n < 0) {
            if(errno == EAGAIN || errno == EWOULDBLOCK) continue;
            break;
        }
        size_t fed = 0;
        while(fed < (size_t)n && conn.open) {
            fed += rpc_session_feed(s, buf + fed, (size_t)n - fed, furi_ms_to_ticks(100));
        }
    }
    conn.open = false;
    rpc_session_close(s);
    furi_record_close(RECORD_RPC);
    FURI_LOG_I(TAG, "RPC-Sitzung beendet");
}

static void handle_client(int sock) {
    int one = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    char line[160];
    if(!recv_line(sock, line, sizeof(line), 10)) return;
    char* save = NULL;
    char* magic = strtok_r(line, " ", &save);
    char* key = strtok_r(NULL, " ", &save);
    char* name = strtok_r(NULL, "", &save);
    if(!magic || strcmp(magic, "TEMBED1") != 0 || !key) return;
    if(strcmp(key, "PAIR") == 0) {
        if(!pair(sock, name ? name : "")) return;
    } else if(token_known(key)) {
        if(!send_line(sock, "OK")) return;
    } else {
        send_line(sock, "DENIED");
        return;
    }
    serve_rpc(sock);
}

/* ---------- mDNS ---------- */

static void mdns_announce(void) {
    if(mdns_up && mdns_service_exists(WIFI_RPC_SERVICE, "_tcp", NULL)) return;
    esp_err_t e = mdns_init();
    if(e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
        FURI_LOG_W(TAG, "mdns_init: %s", esp_err_to_name(e));
        return;
    }
    const uint8_t* mac = furi_hal_version_get_ble_mac();
    char host[24];
    snprintf(host, sizeof(host), "tembed-%02x%02x", mac[1], mac[0]);
    char inst[48];
    const char* dev = furi_hal_version_get_name_ptr();
    snprintf(inst, sizeof(inst), "T-Embed %s", dev ? dev : host);
    /* Andere Apps (z. B. AirPrint) setzen evtl. ihren eigenen Hostnamen – dann den lassen. */
    if(e == ESP_OK) mdns_hostname_set(host);
    mdns_txt_item_t txt[] = {
        {"fw", FURI_ESP32_VERSION},
        {"name", dev ? dev : ""},
        {"proto", "1"},
    };
    if(mdns_service_add(inst, WIFI_RPC_SERVICE, "_tcp", WIFI_RPC_PORT, txt, 3) == ESP_OK) {
        mdns_up = true;
        FURI_LOG_I(TAG, "mDNS: %s.%s._tcp Port %d", inst, WIFI_RPC_SERVICE, WIFI_RPC_PORT);
    }
}

/* ---------- Server-Thread ---------- */

static int32_t server_main(void* ctx) {
    UNUSED(ctx);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool opt_out = storage_file_exists(storage, WIFI_RPC_OPT_OUT);
    furi_record_close(RECORD_STORAGE);
    if(opt_out) {
        FURI_LOG_I(TAG, "abgeschaltet (%s)", WIFI_RPC_OPT_OUT);
        return 0;
    }

    int listen_sock = -1;
    while(true) {
        if(!wlan_hal_is_connected()) {
            if(listen_sock >= 0) {
                close(listen_sock);
                listen_sock = -1;
            }
            mdns_up = false;
            furi_delay_ms(2000);
            continue;
        }
        if(listen_sock < 0) {
            listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            int one = 1;
            setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            struct sockaddr_in a = {
                .sin_family = AF_INET,
                .sin_port = htons(WIFI_RPC_PORT),
                .sin_addr.s_addr = htonl(INADDR_ANY),
            };
            if(bind(listen_sock, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(listen_sock, 1) != 0) {
                FURI_LOG_W(TAG, "Port %d nicht verfuegbar", WIFI_RPC_PORT);
                close(listen_sock);
                listen_sock = -1;
                furi_delay_ms(5000);
                continue;
            }
            struct timeval tv = {.tv_sec = 2, .tv_usec = 0};
            setsockopt(listen_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            FURI_LOG_I(TAG, "lauscht auf Port %d", WIFI_RPC_PORT);
        }
        mdns_announce();
        int c = accept(listen_sock, NULL, NULL);
        if(c < 0) continue; /* Zeitlimit: WLAN-Zustand und mDNS neu pruefen */
        handle_client(c);
        close(c);
    }
    return 0;
}

void wifi_rpc_server_start(void) {
    if(server_thread) return;
    server_thread = furi_thread_alloc_ex("WifiRpcSrv", 5 * 1024, server_main, NULL);
    furi_thread_start(server_thread);
}
