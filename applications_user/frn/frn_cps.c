/* FRN for Embo Zero: N8 CPS programming service.
 *
 * Speaks the protocol of the N8-Client's programming service (lib/core/cps_service.dart), so "Gerät programmieren"
 * in the N8-Client desktop finds and programs the T-Embed over WLAN:
 *   UDP 47800   "N8CPS?1" -> short JSON description (only while the service runs)
 *   GET  /cps/info                 description
 *   POST /cps/session {name}       confirm on the device -> {pin:true, challenge} (always WLAN here)
 *   POST /cps/pin {challenge,pin}  PIN from the display (3 tries, 3 minutes) -> {token}
 *   GET  /cps/codeplug             codeplug, never with the FRN password over WLAN
 *   PUT  /cps/codeplug             apply (old state saved for /cps/undo); the password only if allowed on the device
 *   POST /cps/undo, POST /cps/end, GET /cps/wifi[?scan=1]
 * Every request after the PIN needs "Authorization: Bearer <token>". Sessions end after 10 minutes idle. */
#include "frn_cps.h"
#include "frn_net.h"
#include "frn_port.h"

#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SESSIONS 3
#define IDLE_MS      (10 * 60 * 1000)
#define PIN_MS       (3 * 60 * 1000)
#define MAX_BODY     (256 * 1024)

typedef struct {
    char token[33];
    uint32_t used;
} Session;

struct FrnCps {
    FrnCpsCallbacks cb;
    FrnThread* thread;
    volatile bool run;
    int tcp, udp;
    Session sessions[MAX_SESSIONS];
    char challenge[25];
    char pin[7];
    uint8_t pin_tries;
    uint32_t pin_at;
};

static void hex_token(char* out, size_t bytes) {
    static const char* h = "0123456789abcdef";
    for(size_t i = 0; i < bytes; i++) {
        const uint8_t b = (uint8_t)(frn_random() & 0xff);
        out[i * 2] = h[b >> 4];
        out[i * 2 + 1] = h[b & 15];
    }
    out[bytes * 2] = '\0';
}

/* ------------------------------------------------------------------ HTTP */

typedef struct {
    char method[8];
    char path[96];
    char query[96];
    char auth[80];
    char* body;
    size_t body_len;
    bool remote;
} Req;

static const char* status_text(int code) {
    switch(code) {
    case 200:
        return "OK";
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 409:
        return "Conflict";
    default:
        return "Error";
    }
}

static void respond(int fd, int code, const char* json) {
    char head[192];
    const size_t n = strlen(json);
    const int h = snprintf(
        head, sizeof(head),
        "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nCache-Control: no-store\r\n"
        "Content-Length: %u\r\nConnection: close\r\n\r\n",
        code, status_text(code), (unsigned)n);
    frn_net_send(fd, head, (size_t)h);
    frn_net_send(fd, json, n);
}

static void respond_error(int fd, int code, const char* msg) {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "error", msg);
    char* t = cJSON_PrintUnformatted(o);
    respond(fd, code, t ? t : "{}");
    cJSON_free(t);
    cJSON_Delete(o);
}

static void respond_obj(int fd, int code, cJSON* o) {
    char* t = cJSON_PrintUnformatted(o);
    respond(fd, code, t ? t : "{}");
    cJSON_free(t);
    cJSON_Delete(o);
}

static bool ieq_prefix(const char* s, const char* p) {
    for(; *p; s++, p++) {
        char a = *s, b = *p;
        if(a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if(b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if(a != b) return false;
    }
    return true;
}

/* Read request line, headers and body (with timeout). */
static bool read_request(FrnCps* s, int fd, Req* r) {
    char* head = malloc(4096);
    if(!head) return false;
    size_t n = 0;
    const uint32_t t0 = frn_ms();
    char* end = NULL;
    while(!end) {
        if(!s->run || frn_ms() - t0 > 10000 || n >= 4095) {
            free(head);
            return false;
        }
        const int k = frn_net_recv(fd, (uint8_t*)head + n, 4095 - n);
        if(k < 0) {
            free(head);
            return false;
        }
        if(k == 0) {
            frn_sleep(5);
            continue;
        }
        n += (size_t)k;
        head[n] = '\0';
        end = strstr(head, "\r\n\r\n");
    }
    const size_t head_len = (size_t)(end - head) + 4;
    /* request line */
    char target[200] = "";
    sscanf(head, "%7s %199s", r->method, target);
    char* q = strchr(target, '?');
    if(q) {
        *q = '\0';
        snprintf(r->query, sizeof(r->query), "%s", q + 1);
    }
    snprintf(r->path, sizeof(r->path), "%s", target);
    size_t clen = 0;
    for(char* line = strstr(head, "\r\n"); line && line < end; line = strstr(line + 2, "\r\n")) {
        const char* l = line + 2;
        if(ieq_prefix(l, "content-length:")) clen = (size_t)strtoul(l + 15, NULL, 10);
        if(ieq_prefix(l, "authorization:")) {
            const char* v = l + 14;
            while(*v == ' ') v++;
            size_t m = 0;
            while(v[m] && v[m] != '\r' && m < sizeof(r->auth) - 1) {
                r->auth[m] = v[m];
                m++;
            }
            r->auth[m] = '\0';
        }
    }
    if(clen > MAX_BODY) {
        free(head);
        return false;
    }
    r->body = malloc(clen + 1);
    if(!r->body) {
        free(head);
        return false;
    }
    size_t have = n - head_len;
    if(have > clen) have = clen;
    memcpy(r->body, head + head_len, have);
    free(head);
    while(have < clen) {
        if(!s->run || frn_ms() - t0 > 20000) return false;
        const int k = frn_net_recv(fd, (uint8_t*)r->body + have, clen - have);
        if(k < 0) return false;
        if(k == 0) {
            frn_sleep(5);
            continue;
        }
        have += (size_t)k;
    }
    r->body[clen] = '\0';
    r->body_len = clen;
    return true;
}

static Session* find_session(FrnCps* s, const char* auth) {
    if(strncmp(auth, "Bearer ", 7) != 0) return NULL;
    const char* t = auth + 7;
    const uint32_t now = frn_ms();
    for(int i = 0; i < MAX_SESSIONS; i++) {
        Session* x = &s->sessions[i];
        if(!x->token[0]) continue;
        if(now - x->used > IDLE_MS) {
            x->token[0] = '\0';
            continue;
        }
        if(strcmp(x->token, t) == 0) {
            x->used = now;
            return x;
        }
    }
    return NULL;
}

static Session* new_session(FrnCps* s) {
    Session* best = &s->sessions[0];
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(!s->sessions[i].token[0]) {
            best = &s->sessions[i];
            break;
        }
        if(s->sessions[i].used < best->used) best = &s->sessions[i];
    }
    hex_token(best->token, 16);
    best->used = frn_ms();
    return best;
}

static void hide_pin(FrnCps* s) {
    if(s->challenge[0] && s->cb.show_pin) s->cb.show_pin(s->cb.ctx, "");
    s->challenge[0] = '\0';
    s->pin[0] = '\0';
}

static void handle(FrnCps* s, int fd, Req* r) {
    const bool get = strcmp(r->method, "GET") == 0;
    const bool post = strcmp(r->method, "POST") == 0;
    const bool put = strcmp(r->method, "PUT") == 0;

    if(get && strcmp(r->path, "/cps/info") == 0) {
        char* info = s->cb.info(s->cb.ctx);
        respond(fd, 200, info ? info : "{}");
        free(info);
        return;
    }

    if(post && strcmp(r->path, "/cps/session") == 0) {
        cJSON* b = cJSON_Parse(r->body);
        char who[40] = "Ein Rechner";
        const cJSON* nm = cJSON_GetObjectItemCaseSensitive(b, "name");
        if(cJSON_IsString(nm) && nm->valuestring[0]) {
            size_t k = 0;
            for(const char* p = nm->valuestring; *p && k < sizeof(who) - 1; p++)
                if((unsigned char)*p >= 0x20 && *p != '<' && *p != '>') who[k++] = *p;
            who[k] = '\0';
        }
        cJSON_Delete(b);
        hide_pin(s);
        if(!s->cb.confirm(s->cb.ctx, who, r->remote)) {
            respond_error(fd, 403, "Am Gerät abgelehnt");
            return;
        }
        if(!r->remote) {
            cJSON* o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "token", new_session(s)->token);
            respond_obj(fd, 200, o);
            return;
        }
        snprintf(s->pin, sizeof(s->pin), "%06lu", (unsigned long)(frn_random() % 1000000u));
        hex_token(s->challenge, 12);
        s->pin_tries = 0;
        s->pin_at = frn_ms();
        if(s->cb.show_pin) s->cb.show_pin(s->cb.ctx, s->pin);
        cJSON* o = cJSON_CreateObject();
        cJSON_AddTrueToObject(o, "pin");
        cJSON_AddStringToObject(o, "challenge", s->challenge);
        respond_obj(fd, 200, o);
        return;
    }

    if(post && strcmp(r->path, "/cps/pin") == 0) {
        cJSON* b = cJSON_Parse(r->body);
        const cJSON* ch = cJSON_GetObjectItemCaseSensitive(b, "challenge");
        const cJSON* pin = cJSON_GetObjectItemCaseSensitive(b, "pin");
        const bool known = s->challenge[0] && cJSON_IsString(ch) && strcmp(ch->valuestring, s->challenge) == 0 &&
                           frn_ms() - s->pin_at < PIN_MS;
        const bool right = known && cJSON_IsString(pin) && strcmp(pin->valuestring, s->pin) == 0;
        cJSON_Delete(b);
        if(!known) {
            respond_error(fd, 403, "Anfrage abgelaufen - bitte neu verbinden");
            return;
        }
        if(!right) {
            if(++s->pin_tries >= 3) {
                hide_pin(s);
                respond_error(fd, 403, "PIN dreimal falsch - bitte neu verbinden");
            } else {
                respond_error(fd, 401, "PIN falsch");
            }
            return;
        }
        hide_pin(s);
        cJSON* o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "token", new_session(s)->token);
        respond_obj(fd, 200, o);
        if(s->cb.notice) s->cb.notice(s->cb.ctx, "Gerät programmieren: Rechner verbunden (WLAN)");
        return;
    }

    Session* ses = find_session(s, r->auth);
    if(!ses) {
        respond_error(fd, 401, "Keine Sitzung - bitte neu verbinden");
        return;
    }

    if(get && strcmp(r->path, "/cps/codeplug") == 0) {
        char* cp = s->cb.read_codeplug(s->cb.ctx, !r->remote);
        if(cp)
            respond(fd, 200, cp);
        else
            respond_error(fd, 400, "Codeplug nicht lesbar");
        free(cp);
        return;
    }
    if(put && strcmp(r->path, "/cps/codeplug") == 0) {
        char err[96] = "";
        bool pw = false;
        if(!s->cb.write_codeplug(s->cb.ctx, r->body, r->remote, &pw, err, sizeof(err))) {
            respond_error(fd, 400, err[0] ? err : "Codeplug nicht übernommen");
            return;
        }
        cJSON* o = cJSON_CreateObject();
        cJSON_AddTrueToObject(o, "ok");
        cJSON_AddBoolToObject(o, "password", pw);
        respond_obj(fd, 200, o);
        return;
    }
    if(post && strcmp(r->path, "/cps/undo") == 0) {
        if(!s->cb.undo(s->cb.ctx)) {
            respond_error(fd, 404, "Kein gesicherter Stand");
            return;
        }
        cJSON* o = cJSON_CreateObject();
        cJSON_AddTrueToObject(o, "ok");
        respond_obj(fd, 200, o);
        return;
    }
    if(get && strcmp(r->path, "/cps/wifi") == 0) {
        char* w = s->cb.wifi(s->cb.ctx, strstr(r->query, "scan=1") != NULL);
        respond(fd, 200, w ? w : "{\"state\":{}}");
        free(w);
        return;
    }
    if((post || strcmp(r->method, "DELETE") == 0) && strcmp(r->path, "/cps/wifi") == 0) {
        respond_error(fd, 403, "WLAN richtest du im Embo Zero Studio oder unter Einstellungen > WLAN ein");
        return;
    }
    if(post && strcmp(r->path, "/cps/end") == 0) {
        ses->token[0] = '\0';
        cJSON* o = cJSON_CreateObject();
        cJSON_AddTrueToObject(o, "ok");
        respond_obj(fd, 200, o);
        if(s->cb.notice) s->cb.notice(s->cb.ctx, "Gerät programmieren: Verbindung beendet");
        return;
    }
    if(strncmp(r->path, "/cps/learn", 10) == 0 || strncmp(r->path, "/cps/keys", 9) == 0 ||
       strncmp(r->path, "/cps/led", 8) == 0) {
        respond_error(fd, 404, "Am T-Embed nicht vorhanden (feste Tasten: OK = PTT, Drehrad = Lautstärke)");
        return;
    }
    respond_error(fd, 404, "unbekannt");
}

static void answer_probe(FrnCps* s) {
    uint8_t buf[80];
    uint32_t ip;
    uint16_t port;
    const int n = frn_net_udp_recv(s->udp, buf, sizeof(buf) - 1, &ip, &port);
    if(n <= 0 || n > 64) return;
    buf[n] = '\0';
    const char* p = (const char*)buf;
    while(*p == ' ' || *p == '\r' || *p == '\n') p++;
    if(strncmp(p, "N8CPS?", 6) != 0) return;
    char* info = s->cb.info(s->cb.ctx);
    if(!info) return;
    cJSON* in = cJSON_Parse(info);
    free(info);
    cJSON* o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "n8cps", 1);
    cJSON_AddNumberToObject(o, "port", FRN_CPS_PORT);
    static const char* keys[] = {"app", "version", "vendor", "model", "label", "poc", "mini", "alias", "wlan", "id"};
    for(size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const cJSON* v = cJSON_GetObjectItemCaseSensitive(in, keys[i]);
        if(v) cJSON_AddItemToObject(o, keys[i], cJSON_Duplicate(v, true));
    }
    cJSON_Delete(in);
    char* t = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if(t) frn_net_udp_send(s->udp, t, strlen(t), ip, port);
    cJSON_free(t);
}

static int32_t cps_thread(void* ctx) {
    FrnCps* s = ctx;
    while(s->run) {
        if(s->udp >= 0) answer_probe(s);
        if(s->challenge[0] && frn_ms() - s->pin_at > PIN_MS) hide_pin(s);
        uint32_t ip = 0;
        const int fd = frn_net_accept(s->tcp, &ip);
        if(fd < 0) {
            frn_sleep(30);
            continue;
        }
        Req r;
        memset(&r, 0, sizeof(r));
        /* The T-Embed has no USB forwarding like ADB: every session comes over WLAN and needs the PIN. */
        r.remote = true;
        (void)ip;
        if(read_request(s, fd, &r)) {
            handle(s, fd, &r);
            frn_sleep(20); /* let lwip flush before closing */
        }
        free(r.body);
        frn_net_close(fd);
    }
    hide_pin(s);
    return 0;
}

FrnCps* frn_cps_start(const FrnCpsCallbacks* cb) {
    FrnCps* s = calloc(1, sizeof(FrnCps));
    if(!s) return NULL;
    s->cb = *cb;
    s->tcp = frn_net_listen(FRN_CPS_PORT, true);
    if(s->tcp < 0) {
        free(s);
        return NULL;
    }
    s->udp = frn_net_udp(FRN_CPS_PORT);
    s->run = true;
    s->thread = frn_thread_start("FrnCps", 6 * 1024, cps_thread, s);
    frn_log("CPS service on port %d", FRN_CPS_PORT);
    return s;
}

void frn_cps_stop(FrnCps* s) {
    if(!s) return;
    s->run = false;
    frn_thread_join(s->thread);
    frn_net_close(s->tcp);
    if(s->udp >= 0) frn_net_close(s->udp);
    free(s);
}

bool frn_cps_session_open(FrnCps* s) {
    if(!s) return false;
    const uint32_t now = frn_ms();
    for(int i = 0; i < MAX_SESSIONS; i++)
        if(s->sessions[i].token[0] && now - s->sessions[i].used < IDLE_MS) return true;
    return false;
}
