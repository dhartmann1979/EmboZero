/* FRN for Embo Zero: configuration as an N8-Client codeplug (JSON).
 *
 *   {"n8codeplug": 1, "device": {...}, "homeApp": false, "settings": {...}, "password": "..."}
 *
 * The settings use the key names of the N8-Client (AppSettings.toJson). Keys this app does not know stay in the
 * file untouched, so a codeplug can travel N8-Client <-> T-Embed <-> Embo Zero Studio without losing anything.
 * Device-only keys carry an "embo" prefix (emboChannel, emboCpsPassword). */
#include "frn.h"
#include "frn_port.h"

#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static cJSON* loaded; /* last file as read, for unknown keys */

static void cpy(char* dst, size_t len, const char* src) {
    if(!src) src = "";
    size_t n = strlen(src);
    if(n >= len) n = len - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void frn_config_defaults(FrnConfig* c) {
    memset(c, 0, sizeof(*c));
    cpy(c->country, sizeof(c->country), "Germany");
    cpy(c->band, sizeof(c->band), "PC Only");
    cpy(c->description, sizeof(c->description), "Embo Zero FRN");
    FrnServer* s = &c->servers[0];
    cpy(s->name, sizeof(s->name), "Auf der NachtSchicht");
    cpy(s->host, sizeof(s->host), "frn.auf-der-nachtschicht.de");
    s->port = 10024;
    cpy(s->backup_host, sizeof(s->backup_host), "frn-backup.auf-der-nachtschicht.de");
    s->backup_port = 10024;
    c->server_count = 1;
    c->channel = -1;
    c->use_backup = true;
    c->rx_volume = 0.7f;
    c->agc = true;
    c->grant_beep = true;
    c->tx_timeout_sec = 180;
    c->cps_wlan = true;
    cpy(c->gw_freq, sizeof(c->gw_freq), "446.00625");
    cpy(c->gw_tone, sizeof(c->gw_tone), "CTC");
    cpy(c->gw_tone_val, sizeof(c->gw_tone_val), "88.5");
    c->gw_sql_hang_ms = 250;
    c->gw_tail_ms = 400;
    c->gw_lockout_ms = 600;
    c->gw_radio_timeout_sec = 300;
    c->pmr_squelch_dbm = -100;
    c->pmr_tone_squelch = true;
    c->pmr_power = 3;
    c->pmr_monitor = true;
}

/* ------------------------------------------------------------------ JSON helpers */

static const char* jstr(const cJSON* o, const char* k) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static void jcpy(const cJSON* o, const char* k, char* dst, size_t len) {
    const char* s = jstr(o, k);
    if(s) cpy(dst, len, s);
}

static double jnum(const cJSON* o, const char* k, double def) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNumber(v) ? v->valuedouble : def;
}

static bool jbool(const cJSON* o, const char* k, bool def) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
    if(cJSON_IsBool(v)) return cJSON_IsTrue(v);
    return def;
}

static int clampi(double v, int lo, int hi) {
    if(v < lo) return lo;
    if(v > hi) return hi;
    return (int)v;
}

static void read_settings(FrnConfig* c, const cJSON* st) {
    const cJSON* a = cJSON_GetObjectItemCaseSensitive(st, "account");
    if(cJSON_IsObject(a)) {
        jcpy(a, "callsign", c->callsign, sizeof(c->callsign));
        jcpy(a, "opName", c->op_name, sizeof(c->op_name));
        jcpy(a, "email", c->email, sizeof(c->email));
        jcpy(a, "city", c->city, sizeof(c->city));
        jcpy(a, "country", c->country, sizeof(c->country));
        jcpy(a, "band", c->band, sizeof(c->band));
        jcpy(a, "description", c->description, sizeof(c->description));
    }
    const cJSON* sv = cJSON_GetObjectItemCaseSensitive(st, "servers");
    if(cJSON_IsArray(sv) && cJSON_GetArraySize(sv) > 0) {
        c->server_count = 0;
        const cJSON* e;
        cJSON_ArrayForEach(e, sv) {
            if(c->server_count >= FRN_MAX_SERVERS || !cJSON_IsObject(e)) break;
            FrnServer* s = &c->servers[c->server_count++];
            memset(s, 0, sizeof(*s));
            jcpy(e, "name", s->name, sizeof(s->name));
            jcpy(e, "host", s->host, sizeof(s->host));
            s->port = (uint16_t)clampi(jnum(e, "port", 10024), 1, 65535);
            jcpy(e, "backupHost", s->backup_host, sizeof(s->backup_host));
            s->backup_port = (uint16_t)clampi(jnum(e, "backupPort", 10024), 1, 65535);
            jcpy(e, "room", s->room, sizeof(s->room));
        }
    }
    c->server_index = (uint8_t)clampi(jnum(st, "serverIndex", c->server_index), 0, c->server_count - 1);
    const cJSON* ch = cJSON_GetObjectItemCaseSensitive(st, "channels");
    if(cJSON_IsArray(ch)) {
        c->channel_count = 0;
        const cJSON* e;
        cJSON_ArrayForEach(e, ch) {
            if(c->channel_count >= FRN_MAX_CHANNELS || !cJSON_IsObject(e)) break;
            FrnChannel* k = &c->channels[c->channel_count++];
            memset(k, 0, sizeof(*k));
            jcpy(e, "name", k->name, sizeof(k->name));
            k->server = (uint8_t)clampi(jnum(e, "server", 0), 0, c->server_count - 1);
            jcpy(e, "room", k->room, sizeof(k->room));
            k->skip = jbool(e, "skip", false);
        }
    }
    c->home_channel = (uint8_t)clampi(jnum(st, "homeChannel", c->home_channel), 0, 255);
    if(c->channel_count && c->home_channel >= c->channel_count) c->home_channel = 0;
    c->channel = (int8_t)clampi(jnum(st, "emboChannel", c->channel_count ? c->home_channel : -1), -1, 127);
    if(c->channel >= c->channel_count) c->channel = c->channel_count ? 0 : -1;
    c->auto_connect = jbool(st, "autoConnect", c->auto_connect);
    c->use_backup = jbool(st, "useBackup", c->use_backup);
    c->status = (uint8_t)clampi(jnum(st, "status", c->status), 0, 2);
    double v = jnum(st, "rxVolume", c->rx_volume);
    c->rx_volume = v < 0 ? 0 : (v > 1 ? 1 : (float)v);
    v = jnum(st, "txGainDb", c->tx_gain_db);
    c->tx_gain_db = v < -12 ? -12 : (v > 24 ? 24 : (float)v);
    c->agc = jbool(st, "agc", c->agc);
    c->grant_beep = jbool(st, "grantBeep", c->grant_beep);
    c->roger_beep = jbool(st, "rogerBeep", c->roger_beep);
    c->tx_timeout_sec = (uint16_t)clampi(jnum(st, "txTimeoutSec", c->tx_timeout_sec), 10, 900);
    jcpy(st, "deviceAlias", c->alias, sizeof(c->alias));
    c->cps_wlan = jbool(st, "cpsWlan", c->cps_wlan);
    c->cps_password = jbool(st, "emboCpsPassword", c->cps_password);
    char mode[16] = "";
    jcpy(st, "opMode", mode, sizeof(mode));
    if(mode[0]) c->op_mode = strcmp(mode, "gateway") == 0 ? 1 : 0;
    jcpy(st, "gwFreq", c->gw_freq, sizeof(c->gw_freq));
    jcpy(st, "gwTone", c->gw_tone, sizeof(c->gw_tone));
    jcpy(st, "gwToneVal", c->gw_tone_val, sizeof(c->gw_tone_val));
    c->gw_sql_hang_ms = (uint16_t)clampi(jnum(st, "gwSqlHangMs", c->gw_sql_hang_ms), 0, 5000);
    c->gw_tail_ms = (uint16_t)clampi(jnum(st, "gwTailMs", c->gw_tail_ms), 0, 3000);
    c->gw_lockout_ms = (uint16_t)clampi(jnum(st, "gwLockoutMs", c->gw_lockout_ms), 0, 5000);
    c->gw_radio_timeout_sec = (uint16_t)clampi(jnum(st, "gwRadioTimeoutSec", c->gw_radio_timeout_sec), 10, 3600);
    c->pmr_tx = jbool(st, "emboPmrTx", c->pmr_tx);
    c->pmr_squelch_dbm = (int16_t)clampi(jnum(st, "emboPmrSquelch", c->pmr_squelch_dbm), -125, -40);
    c->pmr_tone_squelch = jbool(st, "emboPmrToneSquelch", c->pmr_tone_squelch);
    c->pmr_power = (uint8_t)clampi(jnum(st, "emboPmrPower", c->pmr_power), 0, 3);
    v = jnum(st, "emboPmrTxGainDb", c->pmr_tx_gain_db);
    c->pmr_tx_gain_db = v < -12 ? -12 : (v > 12 ? 12 : (float)v);
    c->pmr_afc_hz = clampi(jnum(st, "emboPmrAfcHz", c->pmr_afc_hz), -15000, 15000);
    c->pmr_monitor = jbool(st, "emboPmrMonitor", c->pmr_monitor);
}

static void put(cJSON* o, const char* k, cJSON* v) {
    if(cJSON_GetObjectItemCaseSensitive(o, k))
        cJSON_ReplaceItemInObjectCaseSensitive(o, k, v);
    else
        cJSON_AddItemToObject(o, k, v);
}

static cJSON* obj(cJSON* parent, const char* k) {
    cJSON* o = cJSON_GetObjectItemCaseSensitive(parent, k);
    if(cJSON_IsObject(o)) return o;
    o = cJSON_CreateObject();
    put(parent, k, o);
    return o;
}

static void write_settings(const FrnConfig* c, cJSON* st) {
    cJSON* a = obj(st, "account");
    put(a, "callsign", cJSON_CreateString(c->callsign));
    put(a, "opName", cJSON_CreateString(c->op_name));
    put(a, "email", cJSON_CreateString(c->email));
    put(a, "city", cJSON_CreateString(c->city));
    put(a, "country", cJSON_CreateString(c->country));
    put(a, "band", cJSON_CreateString(c->band));
    put(a, "description", cJSON_CreateString(c->description));
    cJSON* sv = cJSON_CreateArray();
    for(int i = 0; i < c->server_count; i++) {
        const FrnServer* s = &c->servers[i];
        cJSON* e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "name", s->name);
        cJSON_AddStringToObject(e, "host", s->host);
        cJSON_AddNumberToObject(e, "port", s->port);
        cJSON_AddStringToObject(e, "backupHost", s->backup_host);
        cJSON_AddNumberToObject(e, "backupPort", s->backup_port);
        cJSON_AddStringToObject(e, "room", s->room);
        cJSON_AddItemToArray(sv, e);
    }
    put(st, "servers", sv);
    put(st, "serverIndex", cJSON_CreateNumber(c->server_index));
    cJSON* ch = cJSON_CreateArray();
    for(int i = 0; i < c->channel_count; i++) {
        const FrnChannel* k = &c->channels[i];
        cJSON* e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "name", k->name);
        cJSON_AddNumberToObject(e, "server", k->server);
        cJSON_AddStringToObject(e, "room", k->room);
        cJSON_AddBoolToObject(e, "skip", k->skip);
        cJSON_AddItemToArray(ch, e);
    }
    put(st, "channels", ch);
    put(st, "homeChannel", cJSON_CreateNumber(c->home_channel));
    put(st, "emboChannel", cJSON_CreateNumber(c->channel));
    put(st, "autoConnect", cJSON_CreateBool(c->auto_connect));
    put(st, "useBackup", cJSON_CreateBool(c->use_backup));
    put(st, "status", cJSON_CreateNumber(c->status));
    put(st, "rxVolume", cJSON_CreateNumber((int)(c->rx_volume * 100 + 0.5f) / 100.0));
    put(st, "txGainDb", cJSON_CreateNumber((int)c->tx_gain_db));
    put(st, "agc", cJSON_CreateBool(c->agc));
    put(st, "grantBeep", cJSON_CreateBool(c->grant_beep));
    put(st, "rogerBeep", cJSON_CreateBool(c->roger_beep));
    put(st, "txTimeoutSec", cJSON_CreateNumber(c->tx_timeout_sec));
    put(st, "deviceAlias", cJSON_CreateString(c->alias));
    put(st, "cpsWlan", cJSON_CreateBool(c->cps_wlan));
    put(st, "emboCpsPassword", cJSON_CreateBool(c->cps_password));
    put(st, "opMode", cJSON_CreateString(c->op_mode == 1 ? "gateway" : "client"));
    put(st, "gwFreq", cJSON_CreateString(c->gw_freq));
    put(st, "gwMod", cJSON_CreateString("FM"));
    put(st, "gwTone", cJSON_CreateString(c->gw_tone));
    put(st, "gwToneVal", cJSON_CreateString(c->gw_tone_val));
    put(st, "gwSqlHangMs", cJSON_CreateNumber(c->gw_sql_hang_ms));
    put(st, "gwTailMs", cJSON_CreateNumber(c->gw_tail_ms));
    put(st, "gwLockoutMs", cJSON_CreateNumber(c->gw_lockout_ms));
    put(st, "gwRadioTimeoutSec", cJSON_CreateNumber(c->gw_radio_timeout_sec));
    put(st, "emboPmrTx", cJSON_CreateBool(c->pmr_tx));
    put(st, "emboPmrSquelch", cJSON_CreateNumber(c->pmr_squelch_dbm));
    put(st, "emboPmrToneSquelch", cJSON_CreateBool(c->pmr_tone_squelch));
    put(st, "emboPmrPower", cJSON_CreateNumber(c->pmr_power));
    put(st, "emboPmrTxGainDb", cJSON_CreateNumber((int)c->pmr_tx_gain_db));
    put(st, "emboPmrAfcHz", cJSON_CreateNumber(c->pmr_afc_hz));
    put(st, "emboPmrMonitor", cJSON_CreateBool(c->pmr_monitor));
}

/* Build the document: the loaded file (unknown keys) with our values on top. */
static cJSON* build(const FrnConfig* c, bool with_password, const char* device_json) {
    cJSON* root = loaded ? cJSON_Duplicate(loaded, true) : cJSON_CreateObject();
    if(!root) return NULL;
    put(root, "n8codeplug", cJSON_CreateNumber(1));
    if(device_json) {
        cJSON* d = cJSON_Parse(device_json);
        if(d) put(root, "device", d);
    } else if(!cJSON_GetObjectItemCaseSensitive(root, "device")) {
        put(root, "device", cJSON_CreateObject());
    }
    if(!cJSON_GetObjectItemCaseSensitive(root, "homeApp")) put(root, "homeApp", cJSON_CreateFalse());
    write_settings(c, obj(root, "settings"));
    if(with_password && c->password[0])
        put(root, "password", cJSON_CreateString(c->password));
    else
        cJSON_DeleteItemFromObjectCaseSensitive(root, "password");
    return root;
}

/* ------------------------------------------------------------------ public */

bool frn_config_load(FrnConfig* c) {
    frn_config_defaults(c);
    char* txt = frn_file_read(FRN_CODEPLUG, 256 * 1024);
    if(!txt) return false;
    cJSON* root = cJSON_Parse(txt);
    free(txt);
    if(!cJSON_IsObject(root) || !cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "n8codeplug"))) {
        cJSON_Delete(root);
        frn_log("codeplug unreadable, using defaults");
        return false;
    }
    const cJSON* st = cJSON_GetObjectItemCaseSensitive(root, "settings");
    if(cJSON_IsObject(st)) read_settings(c, st);
    jcpy(root, "password", c->password, sizeof(c->password));
    cJSON_Delete(loaded);
    loaded = root;
    return true;
}

bool frn_config_save(const FrnConfig* c) {
    cJSON* root = build(c, true, NULL);
    if(!root) return false;
    char* txt = cJSON_Print(root);
    cJSON_Delete(root);
    if(!txt) return false;
    frn_dir_make(FRN_DIR);
    const bool ok = frn_file_write(FRN_CODEPLUG, txt, strlen(txt));
    if(ok) {
        /* the file as written is the new base for unknown keys */
        cJSON_Delete(loaded);
        loaded = cJSON_Parse(txt);
    }
    cJSON_free(txt);
    return ok;
}

char* frn_config_to_json(const FrnConfig* c, bool with_password, const char* device_json) {
    cJSON* root = build(c, with_password, device_json);
    if(!root) return NULL;
    char* txt = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return txt;
}

bool frn_config_from_json(FrnConfig* c, const char* json, bool take_password, char* err, size_t err_len) {
    cJSON* root = cJSON_Parse(json);
    if(!cJSON_IsObject(root) || !cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "n8codeplug"))) {
        snprintf(err, err_len, "Keine N8-Codeplug-Datei");
        cJSON_Delete(root);
        return false;
    }
    if(cJSON_GetObjectItemCaseSensitive(root, "n8codeplug")->valuedouble > 1) {
        snprintf(err, err_len, "Codeplug ist neuer als diese App - bitte Embo Zero aktualisieren");
        cJSON_Delete(root);
        return false;
    }
    const cJSON* st = cJSON_GetObjectItemCaseSensitive(root, "settings");
    if(cJSON_IsObject(st)) read_settings(c, st);
    if(take_password) jcpy(root, "password", c->password, sizeof(c->password));
    /* unknown keys of the new codeplug win over the old file */
    cJSON_DeleteItemFromObjectCaseSensitive(root, "password");
    if(loaded) {
        cJSON* st_old = cJSON_GetObjectItemCaseSensitive(loaded, "settings");
        cJSON* st_new = cJSON_GetObjectItemCaseSensitive(root, "settings");
        if(cJSON_IsObject(st_old) && cJSON_IsObject(st_new)) {
            /* keep device-only keys the computer does not know */
            const cJSON* e;
            cJSON_ArrayForEach(e, st_old) {
                if(strncmp(e->string, "embo", 4) == 0 && !cJSON_GetObjectItemCaseSensitive(st_new, e->string))
                    cJSON_AddItemToObject(st_new, e->string, cJSON_Duplicate(e, true));
            }
        }
    }
    cJSON_Delete(loaded);
    loaded = root;
    return true;
}

void frn_config_free(void) {
    cJSON_Delete(loaded);
    loaded = NULL;
}

const FrnServer* frn_config_server(const FrnConfig* c) {
    if(c->channel >= 0 && c->channel < c->channel_count) {
        const uint8_t i = c->channels[c->channel].server;
        if(i < c->server_count) return &c->servers[i];
    }
    return &c->servers[c->server_index < c->server_count ? c->server_index : 0];
}

const char* frn_config_room(const FrnConfig* c) {
    if(c->channel >= 0 && c->channel < c->channel_count) return c->channels[c->channel].room;
    return frn_config_server(c)->room;
}

const char* frn_config_channel_label(const FrnConfig* c, char* buf, size_t len) {
    if(c->channel >= 0 && c->channel < c->channel_count) {
        const FrnChannel* k = &c->channels[c->channel];
        snprintf(buf, len, "%s", k->name[0] ? k->name : k->room);
    } else {
        const char* r = frn_config_room(c);
        snprintf(buf, len, "%s", r[0] ? r : "(kein Raum)");
    }
    return buf;
}

bool frn_config_complete(const FrnConfig* c) {
    return c->callsign[0] && c->op_name[0] && c->email[0] && c->password[0] && frn_config_server(c)->host[0];
}
