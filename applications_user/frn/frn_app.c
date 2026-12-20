/* FRN for Embo Zero: Free Radio Network on the T-Embed.
 *
 *   OK held        PTT (send while held)
 *   OK 2× tapped   menu with all settings
 *   wheel          volume (on the radio page), scroll (on the list pages)
 *   Back           next page (radio · heard · in the room · messages · info), held: leave the app
 *
 * The configuration is an N8-Client codeplug on SD (frn_config.c). The N8-Client in CPS mode programs it over WLAN
 * (frn_cps.c), the Embo Zero Studio over USB. */
#include "frn.h"
#include "frn_audio.h"
#include "frn_client.h"
#include "frn_cps.h"
#include "frn_net.h"
#include "frn_port.h"
#include "frn_view.h"

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/hd_canvas/hdc_app.h>
#include <wifi/wlan_hal.h>
#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "FRN"

#define ACCENT_RGB    0x5AB4F0u
#define TAP_MS        450
#define RAW_PTT_MS    250
#define TOAST_MS      3500
#define VOLUME_SHOW_MS 1500

typedef enum {
    ViewMain,
    ViewMenu,
    ViewList,
    ViewText,
} ViewId;

typedef enum {
    EvRedraw = 100,
    EvConfirm,
    EvReconnect,
    EvExit,
} EvId;

typedef enum {
    ListNone,
    ListChannel,
    ListRoom,
    ListStatus,
    ListAccount,
    ListServer,
} ListKind;

typedef enum {
    FieldCallsign,
    FieldName,
    FieldEmail,
    FieldPassword,
    FieldCity,
    FieldCountry,
    FieldBand,
    FieldDescription,
    FieldHost,
    FieldPort,
    FieldBackupHost,
    FieldBackupPort,
    FieldRoom,
    FieldServerName,
    FieldAlias,
} Field;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    View* main;
    Submenu* menu;
    Submenu* list;
    TextInput* text;
    ViewId current;
    ListKind list_kind;
    Field field;
    char text_buf[72];

    FuriMutex* cfg_lock;
    FrnConfig cfg;
    FrnClient* client;
    FrnAudio* audio;
    FrnCps* cps;

    /* ui state */
    FrnPage page;
    int16_t sel[FrnPageCount];
    volatile bool redraw_pending;
    char toast[96];
    uint32_t toast_at;
    uint32_t volume_at;
    uint8_t menu_sel;

    /* keys */
    bool ptt;
    bool raw_ok, raw_prev, raw_enabled;
    uint32_t raw_press_at, ptt_on_at, ptt_off_at, long_seen_at;
    uint8_t taps;
    uint32_t tap_at;

    /* CPS overlays */
    volatile bool confirm;
    volatile bool confirm_answer;
    char confirm_who[40];
    FuriSemaphore* confirm_sem;
    char pin[8];
} FrnApp;

static FrnApp* g_app; /* the draw callback gets no context */
static const GpioPin ok_pin = {.port = NULL, .pin = 0}; /* encoder push = BOOT (IO0), active low */

/* ------------------------------------------------------------------ helpers */

static void redraw(FrnApp* app) {
    if(app->redraw_pending) return;
    app->redraw_pending = true;
    view_dispatcher_send_custom_event(app->vd, EvRedraw);
}

static void toast(FrnApp* app, const char* t) {
    snprintf(app->toast, sizeof(app->toast), "%s", t);
    app->toast_at = furi_get_tick();
    redraw(app);
}

static void cfg_lock(FrnApp* app) {
    furi_mutex_acquire(app->cfg_lock, FuriWaitForever);
}

static void cfg_unlock(FrnApp* app) {
    furi_mutex_release(app->cfg_lock);
}

static void save(FrnApp* app) {
    cfg_lock(app);
    if(!frn_config_save(&app->cfg)) FURI_LOG_W(TAG, "codeplug not saved");
    cfg_unlock(app);
}

static void apply_audio(FrnApp* app) {
    frn_audio_set_volume(app->audio, app->cfg.rx_volume);
    frn_audio_set_tx(app->audio, app->cfg.tx_gain_db, app->cfg.agc, app->cfg.roger_beep);
}

static void build_login(const FrnConfig* c, FrnLogin* l) {
    const FrnServer* s = frn_config_server(c);
    memset(l, 0, sizeof(*l));
    snprintf(l->host, sizeof(l->host), "%s", s->host);
    l->port = s->port ? s->port : 10024;
    snprintf(l->backup_host, sizeof(l->backup_host), "%s", s->backup_host);
    l->backup_port = s->backup_port;
    l->use_backup = c->use_backup;
    snprintf(l->email, sizeof(l->email), "%s", c->email);
    snprintf(l->password, sizeof(l->password), "%s", c->password);
    snprintf(l->on, sizeof(l->on), "%s, %s", c->callsign, c->op_name);
    snprintf(l->band, sizeof(l->band), "%s", c->band);
    snprintf(l->description, sizeof(l->description), "%s", c->description);
    snprintf(l->country, sizeof(l->country), "%s", c->country);
    snprintf(l->city, sizeof(l->city), "%s", c->city);
    snprintf(l->room, sizeof(l->room), "%s", frn_config_room(c));
    l->status = c->status;
}

static void connect(FrnApp* app) {
    cfg_lock(app);
    const bool ok = frn_config_complete(&app->cfg);
    FrnLogin l;
    build_login(&app->cfg, &l);
    cfg_unlock(app);
    if(!ok) {
        toast(app, "Konto unvollständig: Menü > Konto, Studio oder N8-Client");
        return;
    }
    frn_client_connect(app->client, &l);
    memset(&l, 0, sizeof(l));
}

/* ------------------------------------------------------------------ client callbacks (network thread) */

static void cb_voice(void* ctx, const int16_t* pcm, size_t n) {
    FrnApp* app = ctx;
    if(!app->ptt) frn_audio_rx_push(app->audio, pcm, n);
}

static void cb_rx_start(void* ctx) {
    redraw(ctx);
}

static void cb_rx_end(void* ctx) {
    FrnApp* app = ctx;
    frn_audio_rx_end(app->audio);
    redraw(app);
}

static void cb_tx_state(void* ctx, FrnTx tx, const char* reason) {
    FrnApp* app = ctx;
    if(tx == FrnTxOn && app->cfg.grant_beep) frn_audio_beep_grant(app->audio);
    if(tx == FrnTxIdle && reason && strcmp(reason, "keine Freigabe") == 0) frn_audio_beep_denied(app->audio);
    redraw(app);
}

static void cb_changed(void* ctx) {
    redraw(ctx);
}

static void cb_notice(void* ctx, const char* text) {
    toast(ctx, text);
}

/* audio thread */
static void cb_tx_packet(void* ctx, const uint8_t* pkt) {
    FrnApp* app = ctx;
    if(pkt)
        frn_client_tx_packet(app->client, pkt);
    else
        frn_client_tx_end(app->client);
}

/* ------------------------------------------------------------------ CPS callbacks (CPS thread) */

static bool cps_confirm(void* ctx, const char* who, bool remote) {
    UNUSED(remote);
    FrnApp* app = ctx;
    snprintf(app->confirm_who, sizeof(app->confirm_who), "%s", who);
    while(furi_semaphore_acquire(app->confirm_sem, 0) == FuriStatusOk) {
    }
    app->confirm_answer = false;
    app->confirm = true;
    view_dispatcher_send_custom_event(app->vd, EvConfirm);
    const bool got = furi_semaphore_acquire(app->confirm_sem, 60000) == FuriStatusOk;
    app->confirm = false;
    redraw(app);
    return got && app->confirm_answer;
}

static void cps_show_pin(void* ctx, const char* pin) {
    FrnApp* app = ctx;
    snprintf(app->pin, sizeof(app->pin), "%s", pin);
    if(pin[0]) view_dispatcher_send_custom_event(app->vd, EvConfirm); /* back to the main view */
    redraw(app);
}

static char* device_json(FrnApp* app) {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "app", "Embo Zero FRN");
    cJSON_AddNumberToObject(o, "n8cps", 1);
    cJSON_AddStringToObject(o, "version", FRN_APP_VERSION);
    cJSON_AddStringToObject(o, "vendor", "LilyGo");
    cJSON_AddStringToObject(o, "model", "T-Embed CC1101");
    cJSON_AddStringToObject(o, "label", "Embo Zero (T-Embed)");
    cJSON_AddStringToObject(o, "android", "");
    cJSON_AddTrueToObject(o, "poc");
    cJSON_AddTrueToObject(o, "mini");
    cJSON_AddStringToObject(o, "alias", app->cfg.alias);
    cJSON_AddBoolToObject(o, "wlan", app->cfg.cps_wlan);
    cJSON_AddStringToObject(o, "firmware", "Embo Zero");
    cJSON_AddBoolToObject(o, "passwordOverWlan", app->cfg.cps_password);
    cJSON* d = cJSON_AddObjectToObject(o, "display");
    cJSON_AddNumberToObject(d, "width", 320);
    cJSON_AddNumberToObject(d, "height", 170);
    cJSON_AddStringToObject(d, "label", "320 x 170");
    cJSON_AddStringToObject(d, "class", "mini");
    char* t = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return t;
}

static char* cps_info(void* ctx) {
    return device_json(ctx);
}

static char* cps_read(void* ctx, bool with_password) {
    FrnApp* app = ctx;
    char* dev = device_json(app);
    cfg_lock(app);
    char* t = frn_config_to_json(&app->cfg, with_password, dev);
    cfg_unlock(app);
    cJSON_free(dev);
    return t;
}

static bool login_differs(const FrnConfig* a, const FrnConfig* b) {
    FrnLogin* l = malloc(2 * sizeof(FrnLogin));
    if(!l) return true;
    build_login(a, &l[0]);
    build_login(b, &l[1]);
    const bool d = memcmp(&l[0], &l[1], sizeof(FrnLogin)) != 0;
    memset(l, 0, 2 * sizeof(FrnLogin));
    free(l);
    return d;
}

static bool cps_write(void* ctx, const char* json, bool remote, bool* pw, char* err, size_t err_len) {
    FrnApp* app = ctx;
    cfg_lock(app);
    /* keep the old state for "undo" */
    char* old = frn_config_to_json(&app->cfg, true, NULL);
    if(old) {
        frn_file_write(FRN_BACKUP, old, strlen(old));
        cJSON_free(old);
    }
    FrnConfig* before = malloc(sizeof(FrnConfig));
    if(!before) {
        cfg_unlock(app);
        snprintf(err, err_len, "Kein Speicher");
        return false;
    }
    *before = app->cfg;
    const bool take_pw = !remote || app->cfg.cps_password;
    bool ok = frn_config_from_json(&app->cfg, json, take_pw, err, err_len);
    if(ok) ok = frn_config_save(&app->cfg);
    const bool reconnect = ok && login_differs(before, &app->cfg);
    *pw = take_pw && strcmp(before->password, app->cfg.password) != 0;
    memset(before, 0, sizeof(FrnConfig));
    free(before);
    cfg_unlock(app);
    if(ok) {
        apply_audio(app);
        toast(app, "Einstellungen vom Rechner übernommen");
        if(reconnect) view_dispatcher_send_custom_event(app->vd, EvReconnect);
    }
    return ok;
}

static bool cps_undo(void* ctx) {
    FrnApp* app = ctx;
    char* t = frn_file_read(FRN_BACKUP, 256 * 1024);
    if(!t) return false;
    char err[64];
    cfg_lock(app);
    bool ok = frn_config_from_json(&app->cfg, t, true, err, sizeof(err)) && frn_config_save(&app->cfg);
    cfg_unlock(app);
    free(t);
    if(ok) {
        apply_audio(app);
        toast(app, "Vorheriger Stand wiederhergestellt");
        view_dispatcher_send_custom_event(app->vd, EvReconnect);
    }
    return ok;
}

static char* cps_wifi(void* ctx, bool scan) {
    UNUSED(ctx);
    cJSON* o = cJSON_CreateObject();
    cJSON* st = cJSON_AddObjectToObject(o, "state");
    const bool up = frn_net_wifi_up();
    cJSON_AddTrueToObject(st, "supported");
    cJSON_AddBoolToObject(st, "enabled", up);
    wifi_ap_record_t ap;
    if(up && wlan_hal_get_connected_ap(&ap)) {
        cJSON_AddStringToObject(st, "ssid", (const char*)ap.ssid);
        char b[20];
        snprintf(b, sizeof(b), "%02x:%02x:%02x:%02x:%02x:%02x", ap.bssid[0], ap.bssid[1], ap.bssid[2], ap.bssid[3], ap.bssid[4], ap.bssid[5]);
        cJSON_AddStringToObject(st, "bssid", b);
        cJSON_AddNumberToObject(st, "rssi", ap.rssi);
        cJSON_AddNumberToObject(st, "freq", ap.primary <= 13 ? 2407 + 5 * ap.primary : 2484);
    }
    const uint32_t ip = frn_net_own_ip();
    if(ip) {
        char b[20];
        snprintf(b, sizeof(b), "%lu.%lu.%lu.%lu", (unsigned long)(ip & 255), (unsigned long)((ip >> 8) & 255),
                 (unsigned long)((ip >> 16) & 255), (unsigned long)(ip >> 24));
        cJSON_AddStringToObject(st, "ip", b);
    }
    if(scan) cJSON_AddArrayToObject(o, "nets");
    char* t = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return t;
}

static void cps_notice(void* ctx, const char* t) {
    toast(ctx, t);
}

static void cps_update(FrnApp* app) {
    const bool want = app->cfg.cps_wlan;
    if(want && !app->cps) {
        const FrnCpsCallbacks cb = {
            cps_confirm, cps_show_pin, cps_read, cps_write, cps_undo, cps_info, cps_wifi, cps_notice, app};
        app->cps = frn_cps_start(&cb);
        if(!app->cps) toast(app, "Programmier-Dienst: Port 47800 belegt");
    } else if(!want && app->cps) {
        frn_cps_stop(app->cps);
        app->cps = NULL;
        app->pin[0] = '\0';
    }
}

/* ------------------------------------------------------------------ PTT */

static void ptt_on(FrnApp* app) {
    if(app->ptt) return;
    FrnModel* m = frn_client_model(app->client);
    if(m->state != FrnStateOnline) {
        frn_audio_beep_denied(app->audio);
        toast(app, "Nicht verbunden - 2× OK: Menü > Verbinden");
        return;
    }
    app->ptt = true;
    app->ptt_on_at = furi_get_tick();
    frn_client_tx_begin(app->client);
    frn_audio_ptt(app->audio, true);
    redraw(app);
}

static void ptt_off(FrnApp* app) {
    if(!app->ptt) return;
    app->ptt = false;
    app->ptt_off_at = furi_get_tick();
    frn_audio_ptt(app->audio, false);
    /* with a microphone the audio thread ends the over after its last packet (cb_tx_packet NULL) */
    if(!frn_audio_mic_ok(app->audio)) frn_client_tx_end(app->client);
    redraw(app);
}

/* ------------------------------------------------------------------ view state */

static void fmt_mmss(char* b, size_t n, uint32_t ms) {
    snprintf(b, n, "%lu:%02lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60));
}

static void fill_view(FrnApp* app, FrnView* v, FrnModel* m) {
    const FrnConfig* c = &app->cfg;
    const uint32_t now = furi_get_tick();
    memset(v, 0, sizeof(*v));
    v->page = app->page;
    v->sel = app->sel[app->page];
    v->now = now;
    v->m = m;
    v->volume = c->rx_volume;
    v->show_volume = app->volume_at && now - app->volume_at < VOLUME_SHOW_MS;
    snprintf(v->pin, sizeof(v->pin), "%s", app->pin);
    v->confirm = app->confirm;
    snprintf(v->confirm_who, sizeof(v->confirm_who), "%s", app->confirm_who);
    if(app->toast[0] && now - app->toast_at < TOAST_MS) snprintf(v->toast, sizeof(v->toast), "%s", app->toast);

    char chan[40];
    frn_config_channel_label(c, chan, sizeof(chan));
    if(c->channel >= 0)
        snprintf(v->channel, sizeof(v->channel), "%d %s", c->channel + 1, chan);
    else
        snprintf(v->channel, sizeof(v->channel), "%s", chan);
    const FrnServer* srv = frn_config_server(c);
    static const char* st_name[] = {"QRV", "QRL", "QRT"};
    const bool online = m->state == FrnStateOnline;
    const bool rx = m->rx_active;
    const FrnTx tx = m->tx;

    snprintf(v->chips[0], sizeof(v->chips[0]), "FRN");
    snprintf(v->chips[1], sizeof(v->chips[1]), "%s", st_name[c->status % 3]);
    v->chip_n = 2;
    if(tx == FrnTxOn || tx == FrnTxWaiting) {
        snprintf(v->badge, sizeof(v->badge), "TX");
        v->state_kind = tx == FrnTxOn ? 2 : 3;
        snprintf(v->big, sizeof(v->big), "%s", c->callsign);
        snprintf(v->sub, sizeof(v->sub), "an %s", frn_config_room(c));
        if(tx == FrnTxOn) {
            const uint32_t el = now - m->tx_start;
            snprintf(v->state, sizeof(v->state), "SPRICHT");
            fmt_mmss(v->timer, sizeof(v->timer), el);
            const uint32_t lim = (uint32_t)c->tx_timeout_sec * 1000;
            char a[12], b[12];
            fmt_mmss(a, sizeof(a), el < lim ? lim - el : 0);
            fmt_mmss(b, sizeof(b), lim);
            snprintf(v->line2, sizeof(v->line2), "%s übrig von %s", a, b);
        } else {
            snprintf(v->state, sizeof(v->state), "Warte auf Freigabe …");
        }
        v->level_tx = true;
        v->level_db = frn_audio_tx_db(app->audio);
    } else if(rx) {
        const FrnStation* st = frn_client_station(app->client, m->rx_index);
        snprintf(v->badge, sizeof(v->badge), "RX");
        v->state_kind = 1;
        if(st) {
            snprintf(v->big, sizeof(v->big), "%s", st->callsign);
            if(st->name[0] && st->city[0])
                snprintf(v->sub, sizeof(v->sub), "%s · %s", st->name, st->city);
            else
                snprintf(v->sub, sizeof(v->sub), "%s", st->name[0] ? st->name : st->city);
            snprintf(v->chips[2], sizeof(v->chips[2]), "%s", st->type);
            if(st->country[0]) snprintf(v->chips[3], sizeof(v->chips[3]), "%s", st->country);
            v->chip_n = st->country[0] ? 4 : 3;
        } else {
            snprintf(v->big, sizeof(v->big), "Station #%d", m->rx_index);
        }
        snprintf(v->state, sizeof(v->state), "Empfang");
        fmt_mmss(v->timer, sizeof(v->timer), now - m->rx_start);
        snprintf(v->line2, sizeof(v->line2), "heute %u Durchgänge · %s", m->rx_today, chan);
        v->level_db = frn_audio_rx_db(app->audio);
    } else {
        snprintf(v->badge, sizeof(v->badge), online ? "RX" : "OFF");
        snprintf(v->big, sizeof(v->big), "%s", frn_config_room(c)[0] ? frn_config_room(c) : "Embo Zero FRN");
        snprintf(v->sub, sizeof(v->sub), "%s", srv->name[0] ? srv->name : srv->host);
        v->level_db = -90;
        switch(m->state) {
        case FrnStateOnline:
            v->state_kind = 0;
            snprintf(v->state, sizeof(v->state), "BEREIT");
            snprintf(v->line2, sizeof(v->line2), "%s · %u Stationen · %d ms", m->access, m->station_count, (int)m->rtt_ms);
            snprintf(v->chips[2], sizeof(v->chips[2]), "%u St.", m->station_count);
            v->chip_n = 3;
            break;
        case FrnStateConnecting:
        case FrnStateLogin:
            v->state_kind = 3;
            snprintf(v->state, sizeof(v->state), m->state == FrnStateLogin ? "Anmelden …" : "Verbinde …");
            snprintf(v->line2, sizeof(v->line2), "%s", m->detail);
            break;
        case FrnStateError:
            v->state_kind = 4;
            snprintf(v->state, sizeof(v->state), "Fehler");
            snprintf(v->line2, sizeof(v->line2), "%s - 2× OK: Menü", m->detail);
            break;
        default:
            v->state_kind = 4;
            snprintf(v->state, sizeof(v->state), "Nicht verbunden");
            snprintf(v->line2, sizeof(v->line2), "%s",
                     frn_config_complete(c) ? "2× OK: Menü > Verbinden" : "Konto fehlt: Menü, Embo Zero Studio oder N8-Client (CPS)");
            break;
        }
    }
    /* last heard (not the one talking right now) */
    for(int i = 0; i < m->heard_count; i++) {
        const FrnHeard* h = &m->heard[i];
        const bool live = i == 0 && ((rx && !h->own) || (tx == FrnTxOn && h->own));
        if(live) continue;
        snprintf(v->last, sizeof(v->last), "Zuletzt %s %s", h->callsign, h->name);
        const uint32_t ago = (now - h->start) / 1000;
        if(ago < 60)
            snprintf(v->last_ago, sizeof(v->last_ago), "vor %lu s", (unsigned long)ago);
        else if(ago < 3600)
            snprintf(v->last_ago, sizeof(v->last_ago), "vor %lu min", (unsigned long)(ago / 60));
        else
            snprintf(v->last_ago, sizeof(v->last_ago), "vor %lu h", (unsigned long)(ago / 3600));
        break;
    }
    snprintf(v->hint_left, sizeof(v->hint_left), "%s",
             app->page == FrnPageRadio ? "OK halten: Senden · 2× OK: Menü" : "2× OK: Menü · Zurück: Seite");
    if(m->text_unread && app->page != FrnPageTexts)
        snprintf(v->hint_right, sizeof(v->hint_right), "Text %u · Vol %d %%", m->text_unread, (int)(c->rx_volume * 100 + .5f));
    else
        snprintf(v->hint_right, sizeof(v->hint_right), "Vol %d %%", (int)(c->rx_volume * 100 + .5f));

    if(app->page == FrnPageInfo) {
        int n = 0;
#define ROW(k, ...)                                                          \
    do {                                                                     \
        snprintf(v->info[n][0], sizeof(v->info[0][0]), "%s", k);             \
        snprintf(v->info[n][1], sizeof(v->info[0][1]), __VA_ARGS__);         \
        n++;                                                                 \
    } while(0)
        ROW("Station", "%s", c->callsign[0] ? c->callsign : "-");
        ROW("Server", "%s:%u", m->host[0] ? m->host : srv->host, m->port ? m->port : srv->port);
        ROW("Raum", "%s", frn_config_room(c));
        ROW("Zugang", "%s", m->access[0] ? m->access : "-");
        ROW("Server-Version", "%s", m->server_version[0] ? m->server_version : "-");
        ROW("Antwortzeit", "%d ms", (int)m->rtt_ms);
        ROW("Verbindungen", "%lu", (unsigned long)m->connects);
        ROW("Daten", "%lu / %lu KB", (unsigned long)(m->bytes_in / 1024), (unsigned long)(m->bytes_out / 1024));
        ROW("Heute gehört", "%u ×", m->rx_today);
        char t[12];
        fmt_mmss(t, sizeof(t), m->tx_total_ms);
        ROW("Eigene TX", "%s", t);
        const uint32_t ip = frn_net_own_ip();
        if(ip)
            ROW("IP-Adresse", "%lu.%lu.%lu.%lu", (unsigned long)(ip & 255), (unsigned long)((ip >> 8) & 255),
                (unsigned long)((ip >> 16) & 255), (unsigned long)(ip >> 24));
        else
            ROW("WLAN", "nicht verbunden");
        ROW("Programmieren", "%s", !c->cps_wlan ? "aus" : frn_cps_session_open(app->cps) ? "Rechner verbunden" : "bereit (47800)");
        ROW("Mikrofon", "%s", frn_audio_mic_ok(app->audio) ? "PDM, 16 kHz" : "nicht verfügbar");
        ROW("App", "Embo Zero FRN %s", FRN_APP_VERSION);
        v->info_n = (uint8_t)n;
#undef ROW
    }
}

static void draw_mono(Canvas* canvas, const FrnView* v) {
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, v->badge);
    canvas_draw_str(canvas, 24, 10, v->channel);
    canvas_draw_str(canvas, 2, 26, v->big);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 37, v->sub);
    char b[48];
    snprintf(b, sizeof(b), "%s %s", v->state, v->timer);
    canvas_draw_str(canvas, 2, 48, b);
    canvas_draw_str(canvas, 2, 60, v->pin[0] ? v->pin : v->hint_right);
}

static void main_draw(Canvas* canvas, void* model) {
    UNUSED(model);
    FrnApp* app = g_app;
    if(!app) return;
    FrnView* v = malloc(sizeof(FrnView));
    if(!v) return;
    app->redraw_pending = false;
    frn_client_lock(app->client);
    fill_view(app, v, frn_client_model(app->client));
    const int rows = frn_view_rows(v);
    if(app->sel[app->page] >= rows) app->sel[app->page] = rows ? rows - 1 : 0;
    v->sel = app->sel[app->page];
    if(frn_view_draw_hd(v))
        canvas_clear(canvas);
    else
        draw_mono(canvas, v);
    frn_client_unlock(app->client);
    free(v);
}

/* ------------------------------------------------------------------ menu */

typedef enum {
    MConnect,
    MChannel,
    MRoom,
    MStatus,
    MVolume,
    MMic,
    MAgc,
    MGrant,
    MRoger,
    MTxLimit,
    MAuto,
    MBackup,
    MAccount,
    MServer,
    MCps,
    MCpsPw,
    MReload,
    MExit,
} MenuId;

static void menu_cb(void* ctx, uint32_t index);

static void menu_build(FrnApp* app) {
    const FrnConfig* c = &app->cfg;
    FrnModel* m = frn_client_model(app->client);
    static const char* st_name[] = {"QRV (verfügbar)", "QRL (nicht verfügbar)", "QRT (abwesend)"};
    char b[64], ch[40];
    submenu_reset(app->menu);
    submenu_set_header(app->menu, "FRN · Menü");
    const bool on = frn_client_wants_online(app->client) || m->state == FrnStateOnline;
    submenu_add_item(app->menu, on ? "Trennen" : "Verbinden", MConnect, menu_cb, app);
    snprintf(b, sizeof(b), "Kanal: %s", frn_config_channel_label(c, ch, sizeof(ch)));
    submenu_add_item(app->menu, b, MChannel, menu_cb, app);
    snprintf(b, sizeof(b), "Raum wählen (%u)", m->room_count);
    submenu_add_item(app->menu, b, MRoom, menu_cb, app);
    snprintf(b, sizeof(b), "Betriebsart: %s", st_name[c->status % 3]);
    submenu_add_item(app->menu, b, MStatus, menu_cb, app);
    snprintf(b, sizeof(b), "Lautstärke: %d %%", (int)(c->rx_volume * 100 + .5f));
    submenu_add_item(app->menu, b, MVolume, menu_cb, app);
    snprintf(b, sizeof(b), "Mikrofon: %+d dB", (int)c->tx_gain_db);
    submenu_add_item(app->menu, b, MMic, menu_cb, app);
    snprintf(b, sizeof(b), "Automatik-Pegel (AGC): %s", c->agc ? "an" : "aus");
    submenu_add_item(app->menu, b, MAgc, menu_cb, app);
    snprintf(b, sizeof(b), "Freigabe-Ton: %s", c->grant_beep ? "an" : "aus");
    submenu_add_item(app->menu, b, MGrant, menu_cb, app);
    snprintf(b, sizeof(b), "Roger-Piep: %s", c->roger_beep ? "an" : "aus");
    submenu_add_item(app->menu, b, MRoger, menu_cb, app);
    snprintf(b, sizeof(b), "Sendezeit-Limit: %u s", c->tx_timeout_sec);
    submenu_add_item(app->menu, b, MTxLimit, menu_cb, app);
    snprintf(b, sizeof(b), "Beim Start verbinden: %s", c->auto_connect ? "an" : "aus");
    submenu_add_item(app->menu, b, MAuto, menu_cb, app);
    snprintf(b, sizeof(b), "Backup-Server: %s", c->use_backup ? "an" : "aus");
    submenu_add_item(app->menu, b, MBackup, menu_cb, app);
    snprintf(b, sizeof(b), "Konto: %s", c->callsign[0] ? c->callsign : "eintragen");
    submenu_add_item(app->menu, b, MAccount, menu_cb, app);
    snprintf(b, sizeof(b), "Server: %s", frn_config_server(c)->host);
    submenu_add_item(app->menu, b, MServer, menu_cb, app);
    snprintf(b, sizeof(b), "N8-Client (CPS über WLAN): %s", c->cps_wlan ? "an" : "aus");
    submenu_add_item(app->menu, b, MCps, menu_cb, app);
    snprintf(b, sizeof(b), "Kennwort über WLAN annehmen: %s", c->cps_password ? "ja" : "nein");
    submenu_add_item(app->menu, b, MCpsPw, menu_cb, app);
    submenu_add_item(app->menu, "Konfiguration neu laden", MReload, menu_cb, app);
    submenu_add_item(app->menu, "FRN beenden", MExit, menu_cb, app);
    submenu_set_selected_item(app->menu, app->menu_sel);
}

static void open_menu(FrnApp* app) {
    app->taps = 0;
    menu_build(app);
    app->current = ViewMenu;
    view_dispatcher_switch_to_view(app->vd, ViewMenu);
}

static void list_cb(void* ctx, uint32_t index);

static const char* field_label(Field f) {
    static const char* l[] = {"Rufzeichen", "Name", "E-Mail", "Kennwort", "Ort (Ort - Ortsteil)", "Land", "Band", "Beschreibung",
                              "Server", "Port", "Backup-Server", "Backup-Port", "Raum", "Server-Name", "Gerätename"};
    return l[f];
}

static char* field_ptr(FrnApp* app, Field f, size_t* len) {
    FrnConfig* c = &app->cfg;
    FrnServer* s = &c->servers[c->server_index < c->server_count ? c->server_index : 0];
#define F(x)              \
    do {                  \
        *len = sizeof(x); \
        return x;         \
    } while(0)
    switch(f) {
    case FieldCallsign:
        F(c->callsign);
    case FieldName:
        F(c->op_name);
    case FieldEmail:
        F(c->email);
    case FieldPassword:
        F(c->password);
    case FieldCity:
        F(c->city);
    case FieldCountry:
        F(c->country);
    case FieldBand:
        F(c->band);
    case FieldDescription:
        F(c->description);
    case FieldHost:
        F(s->host);
    case FieldBackupHost:
        F(s->backup_host);
    case FieldRoom:
        F(s->room);
    case FieldServerName:
        F(s->name);
    case FieldAlias:
        F(c->alias);
    default:
        *len = 0;
        return NULL;
    }
#undef F
}

static void list_build(FrnApp* app) {
    FrnConfig* c = &app->cfg;
    FrnModel* m = frn_client_model(app->client);
    submenu_reset(app->list);
    char b[72];
    uint32_t sel = 0;
    switch(app->list_kind) {
    case ListChannel:
        submenu_set_header(app->list, "Kanal wählen");
        for(int i = 0; i < c->channel_count; i++) {
            const FrnChannel* k = &c->channels[i];
            snprintf(b, sizeof(b), "%d %s%s", i + 1, k->name[0] ? k->name : k->room, i == c->home_channel ? " (Heim)" : "");
            submenu_add_item(app->list, b, (uint32_t)i, list_cb, app);
        }
        snprintf(b, sizeof(b), "Server-Profil: %s", frn_config_server(c)->room[0] ? frn_config_server(c)->room : "(kein Raum)");
        submenu_add_item(app->list, b, 200, list_cb, app);
        sel = c->channel >= 0 ? (uint32_t)c->channel : 200;
        break;
    case ListRoom:
        submenu_set_header(app->list, "Raum wählen");
        frn_client_lock(app->client);
        for(int i = 0; i < m->room_count; i++) submenu_add_item(app->list, m->rooms[i], (uint32_t)i, list_cb, app);
        frn_client_unlock(app->client);
        if(!m->room_count) submenu_add_item(app->list, "(erst verbinden)", 250, list_cb, app);
        break;
    case ListStatus:
        submenu_set_header(app->list, "Betriebsart");
        submenu_add_item(app->list, "QRV - verfügbar", 0, list_cb, app);
        submenu_add_item(app->list, "QRL - nicht verfügbar", 1, list_cb, app);
        submenu_add_item(app->list, "QRT - abwesend", 2, list_cb, app);
        sel = c->status;
        break;
    case ListAccount: {
        submenu_set_header(app->list, "FRN-Konto");
        static const Field fs[] = {FieldCallsign, FieldName, FieldEmail, FieldPassword, FieldCity, FieldCountry, FieldBand, FieldDescription, FieldAlias};
        for(size_t i = 0; i < sizeof(fs) / sizeof(fs[0]); i++) {
            size_t len;
            const char* p = field_ptr(app, fs[i], &len);
            if(fs[i] == FieldPassword)
                snprintf(b, sizeof(b), "%s: %s", field_label(fs[i]), p[0] ? "******" : "-");
            else
                snprintf(b, sizeof(b), "%s: %s", field_label(fs[i]), p[0] ? p : "-");
            submenu_add_item(app->list, b, fs[i], list_cb, app);
        }
        break;
    }
    case ListServer: {
        submenu_set_header(app->list, "FRN-Server");
        FrnServer* s = &c->servers[c->server_index < c->server_count ? c->server_index : 0];
        snprintf(b, sizeof(b), "Server-Name: %s", s->name);
        submenu_add_item(app->list, b, FieldServerName, list_cb, app);
        snprintf(b, sizeof(b), "Server: %s", s->host);
        submenu_add_item(app->list, b, FieldHost, list_cb, app);
        snprintf(b, sizeof(b), "Port: %u", s->port);
        submenu_add_item(app->list, b, FieldPort, list_cb, app);
        snprintf(b, sizeof(b), "Backup-Server: %s", s->backup_host[0] ? s->backup_host : "-");
        submenu_add_item(app->list, b, FieldBackupHost, list_cb, app);
        snprintf(b, sizeof(b), "Backup-Port: %u", s->backup_port);
        submenu_add_item(app->list, b, FieldBackupPort, list_cb, app);
        snprintf(b, sizeof(b), "Raum: %s", s->room[0] ? s->room : "-");
        submenu_add_item(app->list, b, FieldRoom, list_cb, app);
        if(c->server_count > 1) {
            snprintf(b, sizeof(b), "Profil wechseln (%u/%u)", c->server_index + 1, c->server_count);
            submenu_add_item(app->list, b, 300, list_cb, app);
        }
        break;
    }
    default:
        break;
    }
    submenu_set_selected_item(app->list, sel);
}

static void open_list(FrnApp* app, ListKind k) {
    app->list_kind = k;
    list_build(app);
    app->current = ViewList;
    view_dispatcher_switch_to_view(app->vd, ViewList);
}

static void text_done(void* ctx) {
    FrnApp* app = ctx;
    cfg_lock(app);
    if(app->field == FieldPort || app->field == FieldBackupPort) {
        FrnServer* s = &app->cfg.servers[app->cfg.server_index < app->cfg.server_count ? app->cfg.server_index : 0];
        const int p = atoi(app->text_buf);
        if(p > 0 && p < 65536) {
            if(app->field == FieldPort)
                s->port = (uint16_t)p;
            else
                s->backup_port = (uint16_t)p;
        }
    } else {
        size_t len;
        char* p = field_ptr(app, app->field, &len);
        if(p) snprintf(p, len, "%s", app->text_buf);
    }
    cfg_unlock(app);
    memset(app->text_buf, 0, sizeof(app->text_buf));
    save(app);
    list_build(app);
    app->current = ViewList;
    view_dispatcher_switch_to_view(app->vd, ViewList);
    if(frn_client_wants_online(app->client)) toast(app, "Gespeichert - Menü > Trennen/Verbinden übernimmt es");
}

static void edit_field(FrnApp* app, Field f) {
    app->field = f;
    if(f == FieldPort || f == FieldBackupPort) {
        FrnServer* s = &app->cfg.servers[app->cfg.server_index < app->cfg.server_count ? app->cfg.server_index : 0];
        snprintf(app->text_buf, sizeof(app->text_buf), "%u", f == FieldPort ? s->port : s->backup_port);
    } else {
        size_t len;
        const char* p = field_ptr(app, f, &len);
        snprintf(app->text_buf, sizeof(app->text_buf), "%s", f == FieldPassword ? "" : (p ? p : ""));
    }
    text_input_reset(app->text);
    text_input_set_header_text(app->text, field_label(f));
    size_t len = sizeof(app->text_buf);
    if(f != FieldPort && f != FieldBackupPort) {
        size_t fl;
        field_ptr(app, f, &fl);
        if(fl && fl < len) len = fl;
    } else {
        len = 6;
    }
    text_input_set_result_callback(app->text, text_done, app, app->text_buf, len, f != FieldPassword);
    app->current = ViewText;
    view_dispatcher_switch_to_view(app->vd, ViewText);
}

static void list_cb(void* ctx, uint32_t index) {
    FrnApp* app = ctx;
    FrnConfig* c = &app->cfg;
    bool reconnect = false;
    switch(app->list_kind) {
    case ListChannel:
        cfg_lock(app);
        c->channel = index == 200 ? -1 : (int8_t)index;
        cfg_unlock(app);
        reconnect = true;
        break;
    case ListRoom:
        if(index == 250) break;
        frn_client_lock(app->client);
        if(index < frn_client_model(app->client)->room_count) {
            cfg_lock(app);
            FrnServer* s = &c->servers[c->server_index < c->server_count ? c->server_index : 0];
            snprintf(s->room, sizeof(s->room), "%s", frn_client_model(app->client)->rooms[index]);
            c->channel = -1;
            /* a channel with this room selects it instead of the server profile */
            for(int i = 0; i < c->channel_count; i++)
                if(strcmp(c->channels[i].room, s->room) == 0 && c->channels[i].server == c->server_index) c->channel = (int8_t)i;
            cfg_unlock(app);
            reconnect = true;
        }
        frn_client_unlock(app->client);
        break;
    case ListStatus:
        c->status = (uint8_t)index;
        frn_client_set_status(app->client, c->status);
        break;
    case ListAccount:
    case ListServer:
        if(index == 300) {
            cfg_lock(app);
            c->server_index = (uint8_t)((c->server_index + 1) % c->server_count);
            c->channel = -1;
            cfg_unlock(app);
            save(app);
            list_build(app);
            return;
        }
        edit_field(app, (Field)index);
        return;
    default:
        break;
    }
    save(app);
    app->current = ViewMain;
    view_dispatcher_switch_to_view(app->vd, ViewMain);
    if(reconnect && (frn_client_wants_online(app->client) || frn_config_complete(c))) connect(app);
}

static void menu_cb(void* ctx, uint32_t index) {
    FrnApp* app = ctx;
    FrnConfig* c = &app->cfg;
    app->menu_sel = (uint8_t)index;
    switch(index) {
    case MConnect: {
        FrnModel* m = frn_client_model(app->client);
        if(frn_client_wants_online(app->client) || m->state == FrnStateOnline)
            frn_client_disconnect(app->client);
        else
            connect(app);
        app->current = ViewMain;
        view_dispatcher_switch_to_view(app->vd, ViewMain);
        return;
    }
    case MChannel:
        open_list(app, ListChannel);
        return;
    case MRoom:
        open_list(app, ListRoom);
        return;
    case MStatus:
        open_list(app, ListStatus);
        return;
    case MAccount:
        open_list(app, ListAccount);
        return;
    case MServer:
        open_list(app, ListServer);
        return;
    case MVolume: {
        int v = (int)(c->rx_volume * 10 + 0.5f) + 1;
        c->rx_volume = v > 10 ? 0.1f : v / 10.f;
        break;
    }
    case MMic: {
        static const int steps[] = {-6, 0, 6, 12, 18, 24};
        int i = 0;
        while(i < 6 && steps[i] <= (int)c->tx_gain_db) i++;
        c->tx_gain_db = (float)steps[i % 6];
        break;
    }
    case MAgc:
        c->agc = !c->agc;
        break;
    case MGrant:
        c->grant_beep = !c->grant_beep;
        break;
    case MRoger:
        c->roger_beep = !c->roger_beep;
        break;
    case MTxLimit: {
        static const uint16_t lim[] = {60, 120, 180, 300, 600};
        int i = 0;
        while(i < 5 && lim[i] <= c->tx_timeout_sec) i++;
        c->tx_timeout_sec = lim[i % 5];
        break;
    }
    case MAuto:
        c->auto_connect = !c->auto_connect;
        break;
    case MBackup:
        c->use_backup = !c->use_backup;
        break;
    case MCps:
        c->cps_wlan = !c->cps_wlan;
        cps_update(app);
        break;
    case MCpsPw:
        c->cps_password = !c->cps_password;
        break;
    case MReload:
        cfg_lock(app);
        frn_config_load(&app->cfg);
        cfg_unlock(app);
        cps_update(app);
        toast(app, "Konfiguration neu geladen");
        break;
    case MExit:
        view_dispatcher_stop(app->vd);
        return;
    default:
        break;
    }
    apply_audio(app);
    save(app);
    menu_build(app);
}

/* ------------------------------------------------------------------ main view input */

static void page_step(FrnApp* app) {
    app->page = (FrnPage)((app->page + 1) % FrnPageCount);
    if(app->page == FrnPageTexts) {
        frn_client_lock(app->client);
        frn_client_model(app->client)->text_unread = 0;
        frn_client_unlock(app->client);
    }
    redraw(app);
}

static bool main_input(InputEvent* e, void* ctx) {
    FrnApp* app = ctx;
    const uint32_t now = furi_get_tick();
    /* overlays first */
    if(app->confirm) {
        if(e->type == InputTypeShort && (e->key == InputKeyOk || e->key == InputKeyBack)) {
            app->confirm_answer = e->key == InputKeyOk;
            furi_semaphore_release(app->confirm_sem);
        }
        return true;
    }
    if(app->pin[0]) {
        if(e->type == InputTypeShort && e->key == InputKeyBack) {
            app->pin[0] = '\0';
            redraw(app);
        }
        return true;
    }
    if(e->key == InputKeyOk) {
        if(e->type == InputTypeLong) {
            app->long_seen_at = now;
            ptt_on(app);
        } else if(e->type == InputTypeRelease) {
            if(app->ptt && !app->raw_ok) ptt_off(app);
        } else if(e->type == InputTypeShort) {
            if(now - app->ptt_off_at < 400) return true; /* end of a PTT press */
            if(app->taps && now - app->tap_at < TAP_MS) {
                open_menu(app);
            } else {
                app->taps = 1;
                app->tap_at = now;
            }
        }
        return true;
    }
    if(e->type != InputTypeShort && e->type != InputTypeRepeat && e->type != InputTypeLong) return true;
    if(e->key == InputKeyBack) {
        if(e->type == InputTypeLong) {
            view_dispatcher_stop(app->vd);
        } else if(e->type == InputTypeShort) {
            page_step(app);
        }
        return true;
    }
    if(e->key == InputKeyUp || e->key == InputKeyDown) {
        const int d = e->key == InputKeyDown ? 1 : -1;
        if(app->page == FrnPageRadio) {
            /* wheel clockwise (Down) = louder */
            int v = (int)(app->cfg.rx_volume * 100 + 0.5f) + d * 5;
            v = v < 0 ? 0 : (v > 100 ? 100 : v);
            app->cfg.rx_volume = v / 100.f;
            frn_audio_set_volume(app->audio, app->cfg.rx_volume);
            app->volume_at = now ? now : 1;
        } else {
            app->sel[app->page] += d;
            if(app->sel[app->page] < 0) app->sel[app->page] = 0;
        }
        redraw(app);
    }
    return true;
}

/* ------------------------------------------------------------------ events */

static uint32_t prev_main(void* ctx) {
    UNUSED(ctx);
    g_app->current = ViewMain;
    return ViewMain;
}

static uint32_t prev_menu(void* ctx) {
    UNUSED(ctx);
    menu_build(g_app);
    g_app->current = ViewMenu;
    return ViewMenu;
}

static uint32_t prev_list(void* ctx) {
    UNUSED(ctx);
    g_app->current = ViewList;
    return ViewList;
}

static bool custom_event(void* ctx, uint32_t ev) {
    FrnApp* app = ctx;
    switch(ev) {
    case EvRedraw:
        view_commit_model(app->main, true);
        return true;
    case EvConfirm:
        if(app->current != ViewMain) {
            app->current = ViewMain;
            view_dispatcher_switch_to_view(app->vd, ViewMain);
        }
        view_commit_model(app->main, true);
        return true;
    case EvReconnect:
        if(frn_client_wants_online(app->client) || frn_client_model(app->client)->state == FrnStateOnline ||
           app->cfg.auto_connect)
            connect(app);
        cps_update(app);
        view_commit_model(app->main, true);
        return true;
    default:
        return false;
    }
}

static bool nav_event(void* ctx) {
    UNUSED(ctx);
    return true; /* Back on the main view is handled by main_input */
}

static void tick(void* ctx) {
    FrnApp* app = ctx;
    const uint32_t now = furi_get_tick();
    /* PTT straight from the encoder button: faster than waiting for the 500 ms long press */
    if(app->raw_enabled && app->current == ViewMain && !app->confirm && !app->pin[0]) {
        const bool raw = !furi_hal_gpio_read(&ok_pin);
        if(raw && !app->raw_prev) app->raw_press_at = now;
        if(raw && !app->ptt && now - app->raw_press_at >= RAW_PTT_MS && now - app->ptt_off_at > 300) {
            app->raw_ok = true;
            app->taps = 0;
            ptt_on(app);
        }
        /* the input service confirms a real hold with OK Long after 500 ms; without it the pin reads wrong */
        if(app->ptt && app->raw_ok && raw && now - app->raw_press_at > 900 && app->long_seen_at < app->raw_press_at) {
            FURI_LOG_W(TAG, "raw PTT not confirmed, using the long press only");
            app->raw_enabled = false;
            app->raw_ok = false;
            ptt_off(app);
        }
        if(!raw && app->raw_prev && app->ptt) ptt_off(app);
        if(!raw) app->raw_ok = false;
        app->raw_prev = raw;
    }
    if(app->taps && now - app->tap_at >= TAP_MS) {
        app->taps = 0;
        if(app->page == FrnPageRadio) toast(app, "OK halten: Senden · 2× OK: Menü");
    }
    /* TX limit */
    if(app->ptt && now - app->ptt_on_at > (uint32_t)app->cfg.tx_timeout_sec * 1000) {
        ptt_off(app);
        toast(app, "Sendezeit-Limit erreicht");
    }
    /* timers and meters move while something happens */
    FrnModel* m = frn_client_model(app->client);
    const bool busy = m->rx_active || m->tx != FrnTxIdle || m->state == FrnStateConnecting ||
                      (app->toast[0] && now - app->toast_at < TOAST_MS + 200) ||
                      (app->volume_at && now - app->volume_at < VOLUME_SHOW_MS + 200);
    static uint32_t last;
    if(app->current == ViewMain && (busy ? now - last >= 100 : now - last >= 1000)) {
        last = now;
        view_commit_model(app->main, true);
    }
}

/* ------------------------------------------------------------------ entry */

int32_t frn_app(void* p) {
    UNUSED(p);
    FrnApp* app = calloc(1, sizeof(FrnApp));
    g_app = app;
    hdc_app_theme_set_rgb(ACCENT_RGB);
    app->cfg_lock = furi_mutex_alloc(FuriMutexTypeRecursive);
    app->confirm_sem = furi_semaphore_alloc(1, 0);
    frn_dir_make(FRN_DIR);
    const bool had_file = frn_config_load(&app->cfg);
    if(!had_file) app->cfg.auto_connect = true;

    const FrnCallbacks cb = {cb_voice, cb_rx_start, cb_rx_end, cb_tx_state, cb_changed, cb_notice, app};
    app->client = frn_client_alloc(&cb);
    app->audio = frn_audio_alloc(cb_tx_packet, app);
    apply_audio(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, custom_event);
    view_dispatcher_set_navigation_event_callback(app->vd, nav_event);
    view_dispatcher_set_tick_event_callback(app->vd, tick, furi_ms_to_ticks(30));

    app->main = view_alloc();
    view_allocate_model(app->main, ViewModelTypeLockFree, sizeof(uint32_t));
    view_set_context(app->main, app);
    view_set_draw_callback(app->main, main_draw);
    view_set_input_callback(app->main, main_input);
    view_dispatcher_add_view(app->vd, ViewMain, app->main);

    app->menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->menu), prev_main);
    view_dispatcher_add_view(app->vd, ViewMenu, submenu_get_view(app->menu));
    app->list = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->list), prev_menu);
    view_dispatcher_add_view(app->vd, ViewList, submenu_get_view(app->list));
    app->text = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text), prev_list);
    view_dispatcher_add_view(app->vd, ViewText, text_input_get_view(app->text));

    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);
    app->current = ViewMain;
    view_dispatcher_switch_to_view(app->vd, ViewMain);

    /* raw PTT only when the pin reads "released" now */
    app->raw_enabled = furi_hal_gpio_read(&ok_pin);
    cps_update(app);
    if(!had_file)
        toast(app, "Willkommen! 2× OK: Menü > Konto eintragen");
    else if(app->cfg.auto_connect && frn_config_complete(&app->cfg))
        connect(app);
    else if(!frn_config_complete(&app->cfg))
        toast(app, "Konto fehlt: Menü, Embo Zero Studio oder N8-Client");
    if(!frn_audio_mic_ok(app->audio)) toast(app, "Kein Mikrofon - nur Empfang");

    view_dispatcher_run(app->vd);

    /* shutdown */
    ptt_off(app);
    if(app->cps) frn_cps_stop(app->cps);
    frn_client_free(app->client);
    frn_audio_free(app->audio);
    save(app);
    view_dispatcher_remove_view(app->vd, ViewMain);
    view_dispatcher_remove_view(app->vd, ViewMenu);
    view_dispatcher_remove_view(app->vd, ViewList);
    view_dispatcher_remove_view(app->vd, ViewText);
    view_free(app->main);
    submenu_free(app->menu);
    submenu_free(app->list);
    text_input_free(app->text);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);
    frn_config_free();
    furi_semaphore_free(app->confirm_sem);
    furi_mutex_free(app->cfg_lock);
    memset(&app->cfg, 0, sizeof(app->cfg));
    g_app = NULL;
    free(app);
    return 0;
}
