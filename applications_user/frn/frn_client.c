/* FRN for Embo Zero: Free Radio Network protocol client.
 *
 * Port of the N8-Client (lib/frn/frn_client.dart), same behaviour:
 *   login   CT:<VX>2014003</VX><EA>…</EA><PW>…</PW><ON>Call, Name</ON><CL>2</CL><BC>…</BC><DS>…</DS><NN>…</NN><CT>…</CT><NT>Room</NT>
 *   server  protocol version line, then <MT>…</MT><SV>…</SV><AL>OK|ADMIN|OWNER|NETOWNER|WRONG|BLOCK</AL><BN>…</BN><BP>…</BP><ID>…</ID>
 *   poll    "P"; the server answers with one type byte:
 *           0 nothing · 1 TX grant (+2) · 2 voice (+2 talker +325 GSM) · 3 client list (+2, count, lines)
 *           4 text (3 lines) · 5 rooms · 6..11 admin lists (only ADMIN/OWNER)
 *   send    TX0 -> grant (type 1) -> every 200 ms "TX1\r\n" + 325 bytes GSM -> RX0
 * One network thread owns the socket for reading; TX packets come from the audio thread (send lock). */
#include "frn_client.h"
#include "frn_net.h"

#include <gsm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CON_TIMEOUT_MS   30000
#define GRANT_TIMEOUT_MS 3000
#define RX_TIMEOUT_MS    900
#define POLL_MS          1000
#define TX_PENDING_MAX   25

struct FrnClient {
    FrnCallbacks cb;
    FrnLock* lock; /* model */
    FrnLock* slock; /* socket writes */
    FrnModel m;
    FrnLogin login;
    FrnThread* thread;
    volatile bool run;
    volatile bool want;
    int fd;

    /* reader */
    uint8_t buf[2048];
    size_t pos, len;

    /* timing */
    uint32_t last_p, p_due, p_sent, last_in, last_tx_out, rx_last, tx_asked;
    uint32_t resync_t[8];
    uint8_t resync_n;
    bool reached_online;

    /* receive */
    gsm dec;
    int16_t pcm[FRN_PACKET_SAMPLES];

    /* send */
    uint8_t* pending; /* TX_PENDING_MAX * 325 */
    uint8_t pending_n;
    bool late_end;
};

typedef enum {
    RdOk = 1,
    RdTimeout = 0,
    RdClosed = -1,
} RdResult;

/* ------------------------------------------------------------------ helpers (also used by the tests) */

bool frn_tag(const char* line, const char* tag, char* out, size_t len) {
    char open[24], close[24];
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    const char* a = strstr(line, open);
    if(!a) {
        if(len) out[0] = '\0';
        return false;
    }
    a += strlen(open);
    const char* b = strstr(a, close);
    size_t n = b ? (size_t)(b - a) : strlen(a);
    if(n >= len) n = len - 1;
    memcpy(out, a, n);
    out[n] = '\0';
    return true;
}

void frn_strip_html(char* s) {
    char* w = s;
    for(const char* r = s; *r;) {
        if(*r == '<') {
            const bool br = (r[1] == 'b' || r[1] == 'B') && (r[2] == 'r' || r[2] == 'R');
            const char* e = strchr(r, '>');
            if(!e) break;
            if(br && w > s && w[-1] != ' ') *w++ = ' ';
            r = e + 1;
            continue;
        }
        *w++ = *r++;
    }
    *w = '\0';
    /* trim */
    while(w > s && (w[-1] == ' ' || w[-1] == '\r' || w[-1] == '\n')) *--w = '\0';
    char* p = s;
    while(*p == ' ') p++;
    if(p != s) memmove(s, p, strlen(p) + 1);
}

static void trim(char* s) {
    char* p = s;
    while(*p == ' ') p++;
    if(p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while(n && s[n - 1] == ' ') s[--n] = '\0';
}

void frn_station_parse(const char* line, FrnStation* st) {
    memset(st, 0, sizeof(*st));
    char on[64];
    frn_tag(line, "ON", on, sizeof(on));
    char* comma = strchr(on, ',');
    if(comma) {
        *comma = '\0';
        snprintf(st->name, sizeof(st->name), "%s", comma + 1);
        trim(st->name);
    }
    snprintf(st->callsign, sizeof(st->callsign), "%s", on);
    trim(st->callsign);
    frn_tag(line, "CT", st->city, sizeof(st->city));
    frn_tag(line, "NN", st->country, sizeof(st->country));
    frn_tag(line, "BC", st->band, sizeof(st->band));
    frn_tag(line, "ID", st->id, sizeof(st->id));
    char v[8];
    frn_tag(line, "CL", v, sizeof(v));
    snprintf(st->type, sizeof(st->type), "%s", v[0] == '0' ? "Crosslink" : v[0] == '1' ? "Gateway" : "PC Only");
    frn_tag(line, "S", v, sizeof(v));
    st->status = (uint8_t)(v[0] >= '0' && v[0] <= '2' ? v[0] - '0' : 0);
    frn_tag(line, "M", v, sizeof(v));
    st->muted = v[0] == '1';
}

/* ------------------------------------------------------------------ socket */

static void sendraw(FrnClient* c, const void* d, size_t n) {
    frn_lock(c->slock);
    const int fd = c->fd;
    if(fd >= 0 && frn_net_send(fd, d, n)) c->m.bytes_out += n;
    frn_unlock(c->slock);
}

/* One command line: control characters from fields can never start a second command. */
static void cmd(FrnClient* c, const char* text) {
    char line[512];
    size_t n = 0;
    for(const char* p = text; *p && n < sizeof(line) - 3; p++) {
        const unsigned char ch = (unsigned char)*p;
        line[n++] = (ch < 0x20 || ch == 0x7f) ? ' ' : (char)ch;
    }
    line[n++] = '\r';
    line[n++] = '\n';
    if(strcmp(text, "P") == 0) {
        c->last_p = frn_ms();
        if(!c->p_sent) c->p_sent = c->last_p ? c->last_p : 1;
    }
    sendraw(c, line, n);
}

static void clean(char* dst, size_t len, const char* src) {
    size_t n = 0;
    for(; *src && n < len - 1; src++)
        if(*src != '<' && *src != '>' && *src != '\r' && *src != '\n') dst[n++] = *src;
    dst[n] = '\0';
}

/* ------------------------------------------------------------------ events */

static void changed(FrnClient* c) {
    if(c->cb.changed) c->cb.changed(c->cb.ctx);
}

static void notice(FrnClient* c, const char* t) {
    frn_log("%s", t);
    if(c->cb.notice) c->cb.notice(c->cb.ctx, t);
}

static void set_state(FrnClient* c, FrnState s, const char* detail) {
    frn_lock(c->lock);
    c->m.state = s;
    snprintf(c->m.detail, sizeof(c->m.detail), "%s", detail ? detail : "");
    frn_unlock(c->lock);
    changed(c);
}

const FrnStation* frn_client_station(FrnClient* c, int index) {
    if(index < 1 || index > c->m.station_count) return NULL;
    return &c->m.stations[index - 1];
}

static void heard_push(FrnClient* c, const char* call, const char* name, const char* city, bool own) {
    FrnModel* m = &c->m;
    if(m->heard_count < FRN_MAX_HEARD) m->heard_count++;
    memmove(&m->heard[1], &m->heard[0], sizeof(FrnHeard) * (m->heard_count - 1));
    FrnHeard* h = &m->heard[0];
    memset(h, 0, sizeof(*h));
    snprintf(h->callsign, sizeof(h->callsign), "%s", call);
    snprintf(h->name, sizeof(h->name), "%s", name);
    snprintf(h->city, sizeof(h->city), "%s", city);
    h->start = frn_ms();
    h->own = own;
}

static void rx_stop(FrnClient* c) {
    frn_lock(c->lock);
    const bool was = c->m.rx_active;
    c->m.rx_active = false;
    if(was && c->m.heard_count && !c->m.heard[0].own) c->m.heard[0].dur_ms = frn_ms() - c->m.heard[0].start;
    frn_unlock(c->lock);
    if(c->dec) {
        gsm_destroy(c->dec);
        c->dec = NULL;
    }
    if(was) {
        if(c->cb.rx_end) c->cb.rx_end(c->cb.ctx);
        changed(c);
    }
}

static void on_voice(FrnClient* c, int index, const uint8_t* data) {
    frn_lock(c->lock);
    bool start = false;
    if(c->m.rx_active && index != c->m.rx_index) {
        frn_unlock(c->lock);
        rx_stop(c);
        frn_lock(c->lock);
    }
    if(!c->m.rx_active) {
        start = true;
        c->m.rx_active = true;
        c->m.rx_index = index;
        c->m.rx_start = frn_ms();
        c->m.rx_today++;
        const FrnStation* st = frn_client_station(c, index);
        char fallback[16];
        snprintf(fallback, sizeof(fallback), "#%d", index);
        heard_push(c, st ? st->callsign : fallback, st ? st->name : "", st ? st->city : "", false);
    }
    c->m.voice_packets++;
    frn_unlock(c->lock);
    if(start) {
        c->dec = gsm_create();
        int one = 1;
        if(c->dec) gsm_option(c->dec, GSM_OPT_WAV49, &one);
        if(c->cb.rx_start) c->cb.rx_start(c->cb.ctx);
        changed(c);
    }
    c->rx_last = frn_ms();
    if(!c->dec) return;
    for(int k = 0; k < 5; k++) {
        gsm_byte* p = (gsm_byte*)data + k * 65;
        gsm_signal* o = c->pcm + k * 320;
        if(gsm_decode(c->dec, p, o) < 0 || gsm_decode(c->dec, p + 33, o + 160) < 0)
            memset(o, 0, 320 * sizeof(int16_t));
    }
    if(c->cb.voice) c->cb.voice(c->cb.ctx, c->pcm, FRN_PACKET_SAMPLES);
}

/* ------------------------------------------------------------------ sending */

static void send_voice(FrnClient* c, const uint8_t* pkt) {
    uint8_t b[5 + FRN_PACKET_BYTES] = {'T', 'X', '1', '\r', '\n'};
    memcpy(b + 5, pkt, FRN_PACKET_BYTES);
    sendraw(c, b, sizeof(b));
    c->last_tx_out = frn_ms();
    frn_lock(c->lock);
    c->m.tx_packets++;
    frn_unlock(c->lock);
}

static void tx_close(FrnClient* c, const char* reason) {
    cmd(c, "RX0");
    frn_lock(c->lock);
    const bool was_on = c->m.tx == FrnTxOn;
    const bool was = c->m.tx != FrnTxIdle;
    if(was_on) c->m.tx_total_ms += frn_ms() - c->m.tx_start;
    if(was_on && c->m.heard_count && c->m.heard[0].own) c->m.heard[0].dur_ms = frn_ms() - c->m.heard[0].start;
    c->m.tx = FrnTxIdle;
    c->pending_n = 0;
    c->late_end = false;
    frn_unlock(c->lock);
    if(was_on) {
        c->p_sent = 0;
        cmd(c, "P");
    }
    if(was && c->cb.tx_state) c->cb.tx_state(c->cb.ctx, FrnTxIdle, reason ? reason : "");
    changed(c);
}

void frn_client_tx_begin(FrnClient* c) {
    frn_lock(c->lock);
    if(c->m.state != FrnStateOnline || c->m.tx != FrnTxIdle) {
        frn_unlock(c->lock);
        return;
    }
    c->m.tx = FrnTxWaiting;
    c->m.tx_packets = 0;
    c->pending_n = 0;
    c->late_end = false;
    c->tx_asked = frn_ms();
    frn_unlock(c->lock);
    if(c->cb.tx_state) c->cb.tx_state(c->cb.ctx, FrnTxWaiting, "");
    cmd(c, "TX0");
    changed(c);
}

void frn_client_tx_packet(FrnClient* c, const uint8_t* pkt) {
    frn_lock(c->lock);
    const FrnTx tx = c->m.tx;
    if(tx == FrnTxWaiting && c->pending && c->pending_n < TX_PENDING_MAX) {
        memcpy(c->pending + c->pending_n * FRN_PACKET_BYTES, pkt, FRN_PACKET_BYTES);
        c->pending_n++;
    }
    frn_unlock(c->lock);
    if(tx == FrnTxOn) send_voice(c, pkt);
}

void frn_client_tx_end(FrnClient* c) {
    frn_lock(c->lock);
    const FrnTx tx = c->m.tx;
    if(tx == FrnTxWaiting) c->late_end = true; /* the grant may still come: send what we have, then end */
    frn_unlock(c->lock);
    if(tx == FrnTxOn) tx_close(c, "");
}

static void on_grant(FrnClient* c) {
    frn_lock(c->lock);
    const FrnTx tx = c->m.tx;
    if(tx == FrnTxWaiting) {
        c->m.tx = FrnTxOn;
        c->m.tx_start = frn_ms();
        char on[52];
        snprintf(on, sizeof(on), "%s", c->login.on);
        char* comma = strchr(on, ',');
        if(comma) *comma = '\0';
        heard_push(c, on, "", "", true);
    }
    frn_unlock(c->lock);
    if(tx == FrnTxIdle) {
        cmd(c, "RX0"); /* late grant: give it back */
        return;
    }
    if(tx != FrnTxWaiting) return;
    if(c->cb.tx_state) c->cb.tx_state(c->cb.ctx, FrnTxOn, "");
    frn_lock(c->lock);
    const uint8_t n = c->pending_n;
    c->pending_n = 0;
    const bool late = c->late_end;
    frn_unlock(c->lock);
    for(uint8_t i = 0; i < n; i++) send_voice(c, c->pending + i * FRN_PACKET_BYTES);
    if(late) tx_close(c, "");
    changed(c);
}

void frn_client_set_status(FrnClient* c, uint8_t status) {
    char b[12];
    snprintf(b, sizeof(b), "ST:%u", status);
    c->login.status = status;
    if(c->m.state == FrnStateOnline) cmd(c, b);
}

void frn_client_send_text(FrnClient* c, const char* text, const char* to_id) {
    char m[402], id[32], b[480];
    clean(m, sizeof(m), text);
    clean(id, sizeof(id), to_id ? to_id : "");
    if(!m[0] || c->m.state != FrnStateOnline) return;
    snprintf(b, sizeof(b), "TM:<ID>%s</ID><MS>%s</MS>", id, m);
    cmd(c, b);
}

/* ------------------------------------------------------------------ reading */

/* Housekeeping while waiting for data. Returns false when the connection is dead. */
static bool tick(FrnClient* c, bool online) {
    const uint32_t now = frn_ms();
    if(!online) return true;
    frn_lock(c->lock);
    const FrnTx tx = c->m.tx;
    const bool rx = c->m.rx_active;
    frn_unlock(c->lock);
    if(c->p_due && (int32_t)(now - c->p_due) >= 0) {
        c->p_due = 0;
        if(tx != FrnTxOn) cmd(c, "P");
    }
    /* no polling during our own transmission (the server does not answer then) */
    if(tx != FrnTxOn && now - c->last_p > POLL_MS) cmd(c, "P");
    if(rx && now - c->rx_last > RX_TIMEOUT_MS) rx_stop(c);
    if(tx == FrnTxWaiting && now - c->tx_asked > GRANT_TIMEOUT_MS) {
        frn_lock(c->lock);
        const bool busy = c->m.rx_active || c->m.talker_from_list != 0;
        frn_unlock(c->lock);
        notice(c, busy ? "Keine Sendefreigabe: Raum belegt" : "Keine Sendefreigabe vom Server (stumm, gesperrt oder Freigabe nötig)");
        tx_close(c, "keine Freigabe");
    }
    if(now - c->last_in > CON_TIMEOUT_MS && now - c->last_tx_out > CON_TIMEOUT_MS) {
        notice(c, "Server antwortet nicht mehr - neu verbinden");
        return false;
    }
    return true;
}

static RdResult fill(FrnClient* c, uint32_t timeout_ms, bool online) {
    if(c->pos > 0 && c->pos == c->len) c->pos = c->len = 0;
    if(c->pos > sizeof(c->buf) / 2) {
        memmove(c->buf, c->buf + c->pos, c->len - c->pos);
        c->len -= c->pos;
        c->pos = 0;
    }
    if(c->len >= sizeof(c->buf)) return RdOk; /* full: caller consumes */
    const uint32_t t0 = frn_ms();
    while(c->run) {
        const int n = frn_net_recv(c->fd, c->buf + c->len, sizeof(c->buf) - c->len);
        if(n < 0) return RdClosed;
        if(n > 0) {
            c->len += (size_t)n;
            c->last_in = frn_ms();
            frn_lock(c->lock);
            c->m.bytes_in += (uint32_t)n;
            frn_unlock(c->lock);
            return RdOk;
        }
        if(!tick(c, online)) return RdClosed;
        if(frn_ms() - t0 >= timeout_ms) return RdTimeout;
        frn_sleep(10);
    }
    return RdClosed;
}

static RdResult rd_byte(FrnClient* c, uint8_t* out, uint32_t timeout_ms, bool online) {
    while(c->len - c->pos < 1) {
        const RdResult r = fill(c, timeout_ms, online);
        if(r != RdOk) return r;
    }
    *out = c->buf[c->pos++];
    return RdOk;
}

static RdResult rd_exact(FrnClient* c, uint8_t* out, size_t n, uint32_t timeout_ms) {
    size_t got = 0;
    while(got < n) {
        if(c->len == c->pos) {
            const RdResult r = fill(c, timeout_ms, true);
            if(r != RdOk) return r == RdTimeout ? RdClosed : r;
        }
        size_t k = c->len - c->pos;
        if(k > n - got) k = n - got;
        memcpy(out + got, c->buf + c->pos, k);
        c->pos += k;
        got += k;
    }
    return RdOk;
}

/* Line without \r\n (servers sometimes end lines with "\n\r": a leading \r belongs to the previous line).
 * Longer lines are cut to cap. */
static RdResult rd_line(FrnClient* c, char* out, size_t cap, uint32_t timeout_ms, bool online) {
    size_t n = 0;
    bool first = true;
    const uint32_t t0 = frn_ms();
    while(true) {
        while(c->pos < c->len) {
            const uint8_t b = c->buf[c->pos++];
            if(first && b == '\r') {
                first = false;
                continue;
            }
            first = false;
            if(b == '\n') {
                if(n && out[n - 1] == '\r') n--;
                out[n] = '\0';
                return RdOk;
            }
            if(n < cap - 1) out[n++] = (char)b;
        }
        const uint32_t used = frn_ms() - t0;
        if(used >= timeout_ms) return RdTimeout;
        const RdResult r = fill(c, timeout_ms - used, online);
        if(r == RdClosed) return r;
    }
}

/* List: first line = count, then that many lines. lenient: an empty first line was only a stray line end (-> -2),
 * a non-number is itself the value (-> 1 line in first). Returns the count or -1 on failure. */
static int rd_list_count(FrnClient* c, char* first, size_t cap, bool lenient) {
    if(rd_line(c, first, cap, 10000, true) != RdOk) return -1;
    trim(first);
    if(lenient && !first[0]) return -2;
    char* end = NULL;
    const long n = strtol(first, &end, 10);
    if(end == first || *end) return lenient ? -3 : 0;
    if(n < 0 || n > 5000) return -1;
    return (int)n;
}

static bool skip_lines(FrnClient* c, int n) {
    char line[64];
    for(int i = 0; i < n; i++)
        if(rd_line(c, line, sizeof(line), 10000, true) != RdOk) return false;
    return true;
}

/* Unknown packet: drop what is buffered (and arrives within 300 ms) and poll again. Too many -> reconnect. */
static bool resync(FrnClient* c, const char* why) {
    const uint32_t now = frn_ms();
    uint8_t k = 0;
    for(uint8_t i = 0; i < c->resync_n; i++)
        if(now - c->resync_t[i] < 60000) c->resync_t[k++] = c->resync_t[i];
    c->resync_n = k;
    if(c->resync_n < 8) c->resync_t[c->resync_n++] = now;
    frn_lock(c->lock);
    c->m.resyncs++;
    frn_unlock(c->lock);
    size_t dropped = c->len - c->pos;
    c->pos = c->len = 0;
    const uint32_t t0 = frn_ms();
    while(c->run && frn_ms() - t0 < 300) {
        const RdResult r = fill(c, 50, true);
        if(r == RdClosed) return false;
        dropped += c->len;
        c->pos = c->len = 0;
    }
    frn_log("resync (%s), %u bytes dropped", why, (unsigned)dropped);
    if(c->resync_n > 6) {
        notice(c, "FRN: zu viele Protokollfehler - neu verbinden");
        return false;
    }
    cmd(c, "P");
    return true;
}

static bool read_rooms(FrnClient* c) {
    char line[96];
    const int n = rd_list_count(c, line, sizeof(line), false);
    if(n < 0) return false;
    uint8_t k = 0;
    char rooms[FRN_MAX_ROOMS][40];
    for(int i = 0; i < n; i++) {
        if(rd_line(c, line, sizeof(line), 10000, true) != RdOk) return false;
        frn_strip_html(line);
        if(line[0] && k < FRN_MAX_ROOMS) snprintf(rooms[k++], sizeof(rooms[0]), "%s", line);
    }
    frn_lock(c->lock);
    memcpy(c->m.rooms, rooms, sizeof(rooms[0]) * k);
    c->m.room_count = k;
    frn_unlock(c->lock);
    changed(c);
    return true;
}

static bool read_clients(FrnClient* c) {
    uint8_t head[2];
    if(rd_exact(c, head, 2, 10000) != RdOk) return false;
    const int talker = (head[0] << 8) | head[1];
    char line[320];
    const int n = rd_list_count(c, line, sizeof(line), false);
    if(n < 0) return false;
    FrnStation* tmp = malloc(sizeof(FrnStation) * FRN_MAX_STATIONS);
    if(!tmp) return skip_lines(c, n);
    int k = 0;
    for(int i = 0; i < n; i++) {
        if(rd_line(c, line, sizeof(line), 10000, true) != RdOk) {
            free(tmp);
            return false;
        }
        if(k < FRN_MAX_STATIONS) frn_station_parse(line, &tmp[k++]);
    }
    frn_lock(c->lock);
    memcpy(c->m.stations, tmp, sizeof(FrnStation) * k);
    c->m.station_count = (uint8_t)k;
    c->m.talker_from_list = talker;
    const bool stop = talker == 0 && c->m.rx_active && frn_ms() - c->rx_last > 400;
    /* fill in names of the running talker once the list knows them */
    if(c->m.rx_active && c->m.heard_count && !c->m.heard[0].own && c->m.heard[0].callsign[0] == '#') {
        const FrnStation* st = frn_client_station(c, c->m.rx_index);
        if(st) {
            snprintf(c->m.heard[0].callsign, sizeof(c->m.heard[0].callsign), "%s", st->callsign);
            snprintf(c->m.heard[0].name, sizeof(c->m.heard[0].name), "%s", st->name);
            snprintf(c->m.heard[0].city, sizeof(c->m.heard[0].city), "%s", st->city);
        }
    }
    frn_unlock(c->lock);
    free(tmp);
    if(stop) rx_stop(c);
    changed(c);
    return true;
}

static bool read_text(FrnClient* c) {
    char first[40];
    const int n = rd_list_count(c, first, sizeof(first), false);
    if(n < 0) return false;
    char from[40] = "", text[160] = "", kind[8] = "";
    for(int i = 0; i < n; i++) {
        char* dst = i == 0 ? from : i == 1 ? text : kind;
        const size_t cap = i == 0 ? sizeof(from) : i == 1 ? sizeof(text) : sizeof(kind);
        char junk[64];
        if(rd_line(c, i < 3 ? dst : junk, i < 3 ? cap : sizeof(junk), 10000, true) != RdOk) return false;
    }
    if(n < 2) return true;
    frn_lock(c->lock);
    FrnModel* m = &c->m;
    if(m->text_count < FRN_MAX_TEXTS) m->text_count++;
    memmove(&m->texts[1], &m->texts[0], sizeof(FrnText) * (m->text_count - 1));
    FrnText* t = &m->texts[0];
    memset(t, 0, sizeof(*t));
    const char* who = from;
    for(int i = 0; i < m->station_count; i++)
        if(strcmp(m->stations[i].id, from) == 0) who = m->stations[i].callsign;
    snprintf(t->from, sizeof(t->from), "%s", who);
    snprintf(t->text, sizeof(t->text), "%s", text);
    frn_strip_html(t->text);
    t->priv = kind[0] == 'P' || kind[0] == 'p';
    t->at = frn_ms();
    if(m->text_unread < 99) m->text_unread++;
    frn_unlock(c->lock);
    changed(c);
    return true;
}

typedef enum {
    LoginOk,
    LoginRetry,
    LoginFatal,
} LoginResult;

static LoginResult do_login(FrnClient* c) {
    FrnLogin* l = &c->login;
    char em[64], pw[64], on[52], bc[32], ds[48], nn[32], ct[48], nt[48];
    clean(em, sizeof(em), l->email);
    clean(pw, sizeof(pw), l->password);
    clean(on, sizeof(on), l->on);
    clean(bc, sizeof(bc), l->band);
    clean(ds, sizeof(ds), l->description);
    clean(nn, sizeof(nn), l->country);
    clean(ct, sizeof(ct), l->city);
    clean(nt, sizeof(nt), l->room);
    char* b = malloc(600);
    if(!b) return LoginRetry;
    snprintf(
        b, 600,
        "CT:<VX>2014003</VX><EA>%s</EA><PW>%s</PW><ON>%s</ON><CL>%d</CL><BC>%s</BC><DS>%s</DS><NN>%s</NN><CT>%s</CT><NT>%s</NT>",
        em, pw, on, l->gateway ? 1 : 2, bc, ds, nn, ct, nt);
    cmd(c, b);
    memset(b, 0, 600);
    char ver[48];
    if(rd_line(c, ver, sizeof(ver), 20000, false) != RdOk || rd_line(c, b, 600, 20000, false) != RdOk) {
        free(b);
        notice(c, "Keine Antwort auf die Anmeldung");
        return LoginRetry;
    }
    FrnModel* m = &c->m;
    char al[12], sv[24], id[24], bn[64], bp[8], mt[200];
    frn_tag(b, "AL", al, sizeof(al));
    if(!frn_tag(b, "SV", sv, sizeof(sv))) snprintf(sv, sizeof(sv), "%s", ver);
    frn_tag(b, "ID", id, sizeof(id));
    frn_tag(b, "BN", bn, sizeof(bn));
    frn_tag(b, "BP", bp, sizeof(bp));
    frn_tag(b, "MT", mt, sizeof(mt));
    frn_strip_html(mt);
    free(b);
    frn_lock(c->lock);
    snprintf(m->access, sizeof(m->access), "%s", al);
    snprintf(m->server_version, sizeof(m->server_version), "%s", sv);
    snprintf(m->own_id, sizeof(m->own_id), "%s", id);
    snprintf(m->net_info, sizeof(m->net_info), "%s", mt);
    if(bn[0]) {
        snprintf(l->backup_host, sizeof(l->backup_host), "%s", bn);
        const int p = atoi(bp);
        if(p > 0 && p < 65536) l->backup_port = (uint16_t)p;
    }
    frn_unlock(c->lock);
    if(strcmp(al, "WRONG") == 0) {
        notice(c, "FRN-Anmeldung abgelehnt: E-Mail oder Kennwort falsch (oder Konto noch nicht freigeschaltet)");
        set_state(c, FrnStateError, "Kennwort falsch");
        return LoginFatal;
    }
    if(strcmp(al, "BLOCK") == 0) {
        notice(c, "FRN-Anmeldung abgelehnt: Konto auf dem Server gesperrt");
        set_state(c, FrnStateError, "gesperrt");
        return LoginFatal;
    }
    if(!al[0]) {
        notice(c, "Unerwartete Antwort des Servers");
        return LoginRetry;
    }
    return LoginOk;
}

/* One session on an open socket. Returns false when the client should stop for good. */
static bool session(FrnClient* c) {
    set_state(c, FrnStateLogin, c->login.room);
    c->last_in = frn_ms();
    const LoginResult lr = do_login(c);
    if(lr == LoginFatal) return false;
    if(lr == LoginRetry) return true;
    c->reached_online = true;
    frn_lock(c->lock);
    c->m.connected_at = frn_ms();
    c->m.connects++;
    c->m.station_count = 0;
    c->m.talker_from_list = 0;
    char detail[64];
    snprintf(detail, sizeof(detail), "%s · %s", c->login.room, c->m.access);
    frn_unlock(c->lock);
    set_state(c, FrnStateOnline, detail);
    frn_log("online %s:%u room %s (%s)", c->m.host, c->m.port, c->login.room, c->m.access);
    cmd(c, "RX0");
    if(c->login.status) frn_client_set_status(c, c->login.status);
    c->p_sent = 0;
    cmd(c, "P");
    c->last_in = frn_ms();
    c->resync_n = 0;
    uint8_t* voice = malloc(FRN_PACKET_BYTES);
    if(!voice) return true;
    while(c->run) {
        uint8_t dt;
        const RdResult r = rd_byte(c, &dt, 1000, true);
        if(r == RdTimeout) continue;
        if(r == RdClosed) break;
        if(c->p_sent) {
            const float ms = (float)(frn_ms() - c->p_sent);
            c->p_sent = 0;
            frn_lock(c->lock);
            c->m.rtt_ms = c->m.rtt_ms == 0 ? ms : c->m.rtt_ms * 0.9f + ms * 0.1f;
            frn_unlock(c->lock);
        }
        bool ok = true;
        switch(dt) {
        case 0:
            c->p_due = frn_ms() + 20;
            break;
        case 1: {
            uint8_t h[2];
            ok = rd_exact(c, h, 2, 10000) == RdOk;
            if(ok) on_grant(c);
            break;
        }
        case 2: {
            uint8_t h[2];
            ok = rd_exact(c, h, 2, 10000) == RdOk && rd_exact(c, voice, FRN_PACKET_BYTES, 10000) == RdOk;
            if(ok) {
                on_voice(c, (h[0] << 8) | h[1], voice);
                cmd(c, "P");
            }
            break;
        }
        case 3:
            ok = read_clients(c);
            if(ok) cmd(c, "P");
            break;
        case 4:
            ok = read_text(c);
            if(ok) cmd(c, "P");
            break;
        case 5:
            ok = read_rooms(c);
            if(ok) cmd(c, "P");
            break;
        case 13:
            break; /* stray line end of a list */
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11: {
            /* admin lists: only shown to ADMIN/OWNER; this app does not moderate, so just skip them */
            char first[64];
            const int n = rd_list_count(c, first, sizeof(first), dt >= 10);
            if(n == -2) break; /* only a stray \n */
            if(n == -1) {
                ok = resync(c, "Liste nicht lesbar");
                break;
            }
            if(n > 0) ok = skip_lines(c, n);
            if(ok) cmd(c, "P");
            break;
        }
        default:
            ok = resync(c, "unbekannter Pakettyp");
            break;
        }
        if(!ok) break;
    }
    free(voice);
    return true;
}

static void close_socket(FrnClient* c) {
    rx_stop(c);
    frn_lock(c->lock);
    const bool was_tx = c->m.tx != FrnTxIdle;
    c->m.tx = FrnTxIdle;
    c->pending_n = 0;
    c->m.station_count = 0;
    c->m.connected_at = 0;
    frn_unlock(c->lock);
    if(was_tx && c->cb.tx_state) c->cb.tx_state(c->cb.ctx, FrnTxIdle, "Verbindung getrennt");
    frn_lock(c->slock);
    frn_net_close(c->fd);
    c->fd = -1;
    frn_unlock(c->slock);
    c->pos = c->len = 0;
    c->p_sent = 0;
    c->p_due = 0;
}

static int32_t net_thread(void* ctx) {
    FrnClient* c = ctx;
    uint32_t delay = 3;
    bool use_backup = false;
    while(c->run && c->want) {
        const bool bk = use_backup && c->login.use_backup && c->login.backup_host[0];
        const char* host = bk ? c->login.backup_host : c->login.host;
        const uint16_t port = bk ? (c->login.backup_port ? c->login.backup_port : c->login.port) : c->login.port;
        char where[80];
        snprintf(where, sizeof(where), "%s:%u", host, port);
        set_state(c, FrnStateConnecting, where);
        c->reached_online = false;
        bool keep = true;
        uint32_t started = frn_ms();
        if(!frn_net_wifi_up()) {
            set_state(c, FrnStateConnecting, "warte auf WLAN");
        } else {
            char err[64];
            const int fd = frn_net_connect(host, port, 15000, &c->run, err, sizeof(err));
            if(fd >= 0) {
                frn_lock(c->slock);
                c->fd = fd;
                frn_unlock(c->slock);
                frn_lock(c->lock);
                snprintf(c->m.host, sizeof(c->m.host), "%s", host);
                c->m.port = port;
                snprintf(c->m.room, sizeof(c->m.room), "%s", c->login.room);
                frn_unlock(c->lock);
                started = frn_ms();
                keep = session(c);
                close_socket(c);
            } else if(c->run) {
                char t[120];
                snprintf(t, sizeof(t), "Verbindung zu %s: %s", where, err);
                notice(c, t);
            }
        }
        if(!keep) {
            c->want = false;
            break;
        }
        if(!c->run || !c->want) break;
        if(c->reached_online && frn_ms() - started > 30000) delay = 3;
        if(!c->reached_online) use_backup = !use_backup;
        char t[40];
        snprintf(t, sizeof(t), "neuer Versuch in %lu s", (unsigned long)delay);
        set_state(c, FrnStateConnecting, t);
        for(uint32_t i = 0; i < delay * 10 && c->run && c->want; i++) frn_sleep(100);
        delay = delay * 2 > 60 ? 60 : delay * 2;
    }
    if(c->m.state != FrnStateError) set_state(c, FrnStateOffline, "");
    return 0;
}

/* ------------------------------------------------------------------ public */

FrnClient* frn_client_alloc(const FrnCallbacks* cb) {
    FrnClient* c = calloc(1, sizeof(FrnClient));
    if(!c) return NULL;
    c->cb = *cb;
    c->lock = frn_lock_new();
    c->slock = frn_lock_new();
    c->fd = -1;
    c->pending = malloc(TX_PENDING_MAX * FRN_PACKET_BYTES);
    return c;
}

void frn_client_disconnect(FrnClient* c) {
    c->want = false;
    c->run = false;
    if(c->thread) {
        frn_thread_join(c->thread);
        c->thread = NULL;
    }
    if(c->m.state != FrnStateError) set_state(c, FrnStateOffline, "getrennt");
}

void frn_client_connect(FrnClient* c, const FrnLogin* login) {
    frn_client_disconnect(c);
    c->login = *login;
    frn_lock(c->lock);
    c->m.room_count = 0;
    c->m.text_unread = 0;
    frn_unlock(c->lock);
    c->want = true;
    c->run = true;
    c->thread = frn_thread_start("FrnNet", 8 * 1024, net_thread, c);
}

bool frn_client_wants_online(FrnClient* c) {
    return c->want;
}

void frn_client_free(FrnClient* c) {
    if(!c) return;
    frn_client_disconnect(c);
    if(c->dec) gsm_destroy(c->dec);
    free(c->pending);
    frn_lock_free(c->lock);
    frn_lock_free(c->slock);
    free(c);
}

void frn_client_lock(FrnClient* c) {
    frn_lock(c->lock);
}

void frn_client_unlock(FrnClient* c) {
    frn_unlock(c->lock);
}

FrnModel* frn_client_model(FrnClient* c) {
    return &c->m;
}
