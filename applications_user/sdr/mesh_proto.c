/* Meshtastic / MeshCore client protocol decoding, see mesh_proto.h.
 * Field numbers follow meshtastic/protobufs (mesh.proto, portnums.proto,
 * telemetry.proto) and MeshCore examples/companion_radio/MyMesh.cpp. */
#include "mesh_proto.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------ text utils */

void mesh_ascii(char* out, size_t cap, const uint8_t* in, size_t len) {
    size_t n = 0;
    if(!cap) return;
    for(size_t i = 0; i < len && n + 1 < cap;) {
        const uint8_t c = in[i];
        const char* rep = NULL;
        char one[2] = {0};
        size_t step = 1;
        if(c == 0) break;
        if(c < 0x80) {
            one[0] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
            rep = one;
        } else if(c == 0xC3 && i + 1 < len) {
            step = 2;
            switch(in[i + 1]) {
            case 0xA4: rep = "ae"; break;
            case 0xB6: rep = "oe"; break;
            case 0xBC: rep = "ue"; break;
            case 0x84: rep = "Ae"; break;
            case 0x96: rep = "Oe"; break;
            case 0x9C: rep = "Ue"; break;
            case 0x9F: rep = "ss"; break;
            default: rep = "?"; break;
            }
        } else if(c == 0xE2 && i + 2 < len && in[i + 1] == 0x82 && in[i + 2] == 0xAC) {
            step = 3;
            rep = "EUR";
        } else {
            /* other multi-byte sequence (emoji ...): one '?' */
            step = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
            rep = "?";
        }
        while(*rep && n + 1 < cap) out[n++] = *rep++;
        i += step;
    }
    out[n] = '\0';
}

/* value with `dec` decimals, value given scaled by 10^dec */
static void fmt_scaled(char* out, size_t cap, int64_t v, int dec) {
    int64_t div = 1;
    for(int i = 0; i < dec; i++) div *= 10;
    const char* sign = v < 0 ? "-" : "";
    if(v < 0) v = -v;
    if(dec == 0) {
        snprintf(out, cap, "%s%lld", sign, (long long)v);
    } else {
        snprintf(
            out, cap, "%s%lld.%0*lld", sign, (long long)(v / div), dec, (long long)(v % div));
    }
}

static int64_t float_scaled(float f, int dec) {
    float m = 1.0f;
    for(int i = 0; i < dec; i++) m *= 10.0f;
    const float v = f * m;
    return (int32_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

static void append(char* out, size_t cap, const char* fmt_text) {
    const size_t n = strlen(out);
    if(n + 1 < cap) snprintf(out + n, cap - n, "%s", fmt_text);
}

/* ---------------------------------------------------------- protobuf read */

typedef struct {
    const uint8_t* p;
    const uint8_t* end;
} Pb;

typedef struct {
    uint32_t field;
    uint8_t wire;
    uint64_t v; /* varint / fixed */
    const uint8_t* data; /* length-delimited */
    size_t len;
} PbField;

static bool pb_varint(Pb* r, uint64_t* v) {
    uint64_t x = 0;
    for(int shift = 0; shift < 64 && r->p < r->end; shift += 7) {
        const uint8_t b = *r->p++;
        x |= (uint64_t)(b & 0x7F) << shift;
        if(!(b & 0x80)) {
            *v = x;
            return true;
        }
    }
    return false;
}

static bool pb_next(Pb* r, PbField* f) {
    if(r->p >= r->end) return false;
    uint64_t key;
    if(!pb_varint(r, &key)) return false;
    f->field = (uint32_t)(key >> 3);
    f->wire = key & 7;
    f->data = NULL;
    f->len = 0;
    f->v = 0;
    switch(f->wire) {
    case 0:
        return pb_varint(r, &f->v);
    case 1:
        if(r->end - r->p < 8) return false;
        for(int i = 7; i >= 0; i--) f->v = (f->v << 8) | r->p[i];
        r->p += 8;
        return true;
    case 2: {
        uint64_t len;
        if(!pb_varint(r, &len) || len > (uint64_t)(r->end - r->p)) return false;
        f->data = r->p;
        f->len = (size_t)len;
        r->p += len;
        return true;
    }
    case 5:
        if(r->end - r->p < 4) return false;
        f->v = (uint32_t)r->p[0] | ((uint32_t)r->p[1] << 8) | ((uint32_t)r->p[2] << 16) |
               ((uint32_t)r->p[3] << 24);
        r->p += 4;
        return true;
    default:
        return false;
    }
}

static Pb pb_sub(const PbField* f) {
    Pb r = {f->data, f->data + f->len};
    return r;
}

static float pb_float(const PbField* f) {
    const uint32_t u = (uint32_t)f->v;
    float x;
    memcpy(&x, &u, sizeof(x));
    return x;
}

/* ============================================================ Meshtastic */

#define MT_START1 0x94
#define MT_START2 0xC3
#define MT_BROADCAST 0xFFFFFFFFu

enum {
    PortText = 1,
    PortPosition = 3,
    PortNodeinfo = 4,
    PortRouting = 5,
    PortAdmin = 6,
    PortWaypoint = 8,
    PortDetection = 10,
    PortAlert = 11,
    PortRangeTest = 66,
    PortTelemetry = 67,
    PortTraceroute = 70,
    PortNeighborinfo = 71,
    PortMapReport = 73,
};

void mt_init(MtState* s, MeshEmit emit, MeshInfo info, void* ctx) {
    memset(s, 0, sizeof(*s));
    s->emit = emit;
    s->info = info;
    s->ctx = ctx;
    snprintf(s->clock, sizeof(s->clock), "--:--");
}

static MtNode* mt_node(MtState* s, uint32_t num, bool create) {
    for(uint8_t i = 0; i < s->node_count; i++) {
        if(s->nodes[i].num == num) return &s->nodes[i];
    }
    if(!create) return NULL;
    MtNode* n;
    if(s->node_count < MESH_NODES) {
        n = &s->nodes[s->node_count++];
    } else {
        /* table full: drop the oldest entry */
        memmove(&s->nodes[0], &s->nodes[1], sizeof(MtNode) * (MESH_NODES - 1));
        n = &s->nodes[MESH_NODES - 1];
    }
    memset(n, 0, sizeof(*n));
    n->num = num;
    return n;
}

static void mt_name(MtState* s, uint32_t num, char* out, size_t cap) {
    if(num == MT_BROADCAST) {
        snprintf(out, cap, "Alle");
        return;
    }
    const MtNode* n = mt_node(s, num, false);
    if(n && n->short_name[0]) {
        snprintf(out, cap, "%s", n->short_name);
    } else {
        snprintf(out, cap, "!%04lx", (unsigned long)(num & 0xFFFF));
    }
}

/* User (NODEINFO payload, NodeInfo.user): fills the node table. */
static MtNode* mt_user(MtState* s, uint32_t num, Pb r) {
    MtNode* n = mt_node(s, num, true);
    PbField f;
    while(pb_next(&r, &f)) {
        if(f.wire != 2) continue;
        if(f.field == 2) mesh_ascii(n->long_name, sizeof(n->long_name), f.data, f.len);
        if(f.field == 3) mesh_ascii(n->short_name, sizeof(n->short_name), f.data, f.len);
    }
    return n;
}

static void mt_position(Pb r, char* out, size_t cap) {
    int32_t lat = 0, lon = 0, alt = 0;
    bool has_lat = false, has_alt = false;
    uint32_t sats = 0;
    PbField f;
    while(pb_next(&r, &f)) {
        if(f.field == 1 && f.wire == 5) {
            lat = (int32_t)(uint32_t)f.v;
            has_lat = true;
        } else if(f.field == 2 && f.wire == 5) {
            lon = (int32_t)(uint32_t)f.v;
        } else if(f.field == 3 && f.wire == 0) {
            alt = (int32_t)f.v;
            has_alt = true;
        } else if(f.field == 19 && f.wire == 0) {
            sats = (uint32_t)f.v;
        }
    }
    if(!has_lat) {
        snprintf(out, cap, "Position (ohne Koordinaten)");
        return;
    }
    char la[16], lo[16];
    fmt_scaled(la, sizeof(la), (int64_t)lat / 100, 5);
    fmt_scaled(lo, sizeof(lo), (int64_t)lon / 100, 5);
    snprintf(out, cap, "Position %s, %s", la, lo);
    char extra[24];
    if(has_alt) {
        snprintf(extra, sizeof(extra), " %ldm", (long)alt);
        append(out, cap, extra);
    }
    if(sats) {
        snprintf(extra, sizeof(extra), " %lu Sat", (unsigned long)sats);
        append(out, cap, extra);
    }
}

static void mt_telemetry(Pb r, char* out, size_t cap) {
    PbField f;
    out[0] = '\0';
    while(pb_next(&r, &f)) {
        if(f.wire != 2) continue;
        Pb m = pb_sub(&f);
        PbField g;
        char part[24];
        if(f.field == 2) { /* DeviceMetrics */
            append(out, cap, "Geraet:");
            while(pb_next(&m, &g)) {
                part[0] = '\0';
                char num[16];
                if(g.field == 1 && g.wire == 0) {
                    if(g.v > 100) {
                        snprintf(part, sizeof(part), " Netzteil");
                    } else {
                        snprintf(part, sizeof(part), " Akku %lu%%", (unsigned long)g.v);
                    }
                } else if(g.field == 2 && g.wire == 5) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 2), 2);
                    snprintf(part, sizeof(part), " %sV", num);
                } else if(g.field == 3 && g.wire == 5) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 1), 1);
                    snprintf(part, sizeof(part), " Kanal %s%%", num);
                } else if(g.field == 4 && g.wire == 5) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 1), 1);
                    snprintf(part, sizeof(part), " TX %s%%", num);
                } else if(g.field == 5 && g.wire == 0) {
                    snprintf(part, sizeof(part), " Up %luh", (unsigned long)(g.v / 3600));
                }
                append(out, cap, part);
            }
        } else if(f.field == 3) { /* EnvironmentMetrics */
            append(out, cap, "Umwelt:");
            while(pb_next(&m, &g)) {
                part[0] = '\0';
                char num[16];
                if(g.wire != 5) continue;
                if(g.field == 1) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 1), 1);
                    snprintf(part, sizeof(part), " %sC", num);
                } else if(g.field == 2) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 0), 0);
                    snprintf(part, sizeof(part), " %s%%rF", num);
                } else if(g.field == 3) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 0), 0);
                    snprintf(part, sizeof(part), " %shPa", num);
                } else if(g.field == 9) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 0), 0);
                    snprintf(part, sizeof(part), " %slx", num);
                } else if(g.field == 14) {
                    fmt_scaled(num, sizeof(num), float_scaled(pb_float(&g), 1), 1);
                    snprintf(part, sizeof(part), " Wind %sm/s", num);
                }
                append(out, cap, part);
            }
        } else if(f.field == 5) {
            append(out, cap, "Strommessung");
        } else if(f.field == 6) {
            append(out, cap, "Netzstatistik");
        } else if(f.field == 4) {
            append(out, cap, "Luftqualitaet");
        }
    }
    if(!out[0]) snprintf(out, cap, "Telemetrie");
}

static void mt_packet(MtState* s, Pb r) {
    uint32_t from = 0, to = 0, channel = 0, hop_limit = 0, hop_start = 0;
    int rssi = MESH_NO_RSSI;
    int64_t snr = 0;
    bool has_snr = false, encrypted = false, via_mqtt = false;
    PbField f, decoded = {0};
    size_t enc_len = 0;
    while(pb_next(&r, &f)) {
        switch(f.field) {
        case 1: from = (uint32_t)f.v; break;
        case 2: to = (uint32_t)f.v; break;
        case 3: channel = (uint32_t)f.v; break;
        case 4: decoded = f; break;
        case 5:
            encrypted = true;
            enc_len = f.len;
            break;
        case 8:
            snr = float_scaled(pb_float(&f), 1);
            has_snr = f.v != 0;
            break;
        case 9: hop_limit = (uint32_t)f.v; break;
        case 12: rssi = (int32_t)(uint32_t)f.v; break;
        case 14: via_mqtt = f.v != 0; break;
        case 15: hop_start = (uint32_t)f.v; break;
        default: break;
        }
    }
    s->packets++;
    if(rssi == 0) rssi = MESH_NO_RSSI; /* own packets carry no RSSI */

    char text[MESH_TEXT_LEN] = {0};
    char kind[12] = "";
    if(decoded.data) {
        uint32_t port = 0;
        PbField payload = {0};
        Pb d = pb_sub(&decoded);
        while(pb_next(&d, &f)) {
            if(f.field == 1 && f.wire == 0) port = (uint32_t)f.v;
            if(f.field == 2 && f.wire == 2) payload = f;
        }
        Pb p = pb_sub(&payload);
        switch(port) {
        case PortText:
        case PortAlert:
            mesh_ascii(text, sizeof(text), payload.data, payload.len);
            snprintf(kind, sizeof(kind), port == PortAlert ? "Alarm" : "Text");
            s->texts++;
            break;
        case PortPosition:
            mt_position(p, text, sizeof(text));
            snprintf(kind, sizeof(kind), "Pos");
            break;
        case PortNodeinfo: {
            const MtNode* n = mt_user(s, from, p);
            snprintf(text, sizeof(text), "Knoten: %s (%s)", n->long_name, n->short_name);
            snprintf(kind, sizeof(kind), "Info");
            break;
        }
        case PortTelemetry:
            mt_telemetry(p, text, sizeof(text));
            snprintf(kind, sizeof(kind), "Telem");
            break;
        case PortRouting:
            return; /* acknowledgements: counted only */
        case PortWaypoint: {
            PbField g;
            snprintf(text, sizeof(text), "Wegpunkt");
            while(pb_next(&p, &g)) {
                if(g.field == 6 && g.wire == 2) {
                    char name[40];
                    mesh_ascii(name, sizeof(name), g.data, g.len);
                    snprintf(text, sizeof(text), "Wegpunkt: %s", name);
                }
            }
            snprintf(kind, sizeof(kind), "Wegp");
            break;
        }
        case PortDetection:
            snprintf(text, sizeof(text), "Sensor: ");
            mesh_ascii(
                text + strlen(text), sizeof(text) - strlen(text), payload.data, payload.len);
            snprintf(kind, sizeof(kind), "Sensor");
            break;
        case PortRangeTest:
            snprintf(text, sizeof(text), "Reichweitentest: ");
            mesh_ascii(
                text + strlen(text), sizeof(text) - strlen(text), payload.data, payload.len);
            snprintf(kind, sizeof(kind), "Test");
            break;
        case PortTraceroute:
            snprintf(text, sizeof(text), "Traceroute");
            snprintf(kind, sizeof(kind), "Trace");
            break;
        case PortNeighborinfo:
            snprintf(text, sizeof(text), "Nachbar-Info");
            snprintf(kind, sizeof(kind), "Nachb");
            break;
        case PortMapReport:
            snprintf(text, sizeof(text), "Kartenbericht");
            snprintf(kind, sizeof(kind), "Karte");
            break;
        case PortAdmin:
            snprintf(text, sizeof(text), "Verwaltung");
            snprintf(kind, sizeof(kind), "Admin");
            break;
        default:
            snprintf(text, sizeof(text), "Port %lu, %u Bytes", (unsigned long)port, (unsigned)payload.len);
            snprintf(kind, sizeof(kind), "Daten");
            break;
        }
    } else if(encrypted) {
        snprintf(
            text,
            sizeof(text),
            "Verschluesselt (Kanal-Hash %02lX), %u Bytes",
            (unsigned long)(channel & 0xFF),
            (unsigned)enc_len);
        snprintf(kind, sizeof(kind), "Krypt");
    } else {
        return;
    }

    char a[12], b[12], meta[MESH_META_LEN];
    mt_name(s, from, a, sizeof(a));
    mt_name(s, to, b, sizeof(b));
    snprintf(meta, sizeof(meta), "%s %s>%s %s", s->clock, a, b, kind);

    /* reception details at the end of the text */
    char tail[40] = "";
    if(hop_start >= hop_limit && hop_start > 0) {
        snprintf(tail, sizeof(tail), " [%lu Hop]", (unsigned long)(hop_start - hop_limit));
    }
    if(has_snr) {
        char num[12], part[20];
        fmt_scaled(num, sizeof(num), snr, 1);
        snprintf(part, sizeof(part), " SNR %s", num);
        append(tail, sizeof(tail), part);
    }
    if(via_mqtt) append(tail, sizeof(tail), " MQTT");
    append(text, sizeof(text), tail);
    if(s->emit) s->emit(s->ctx, meta, text, rssi);
}

void mt_handle_from_radio(MtState* s, const uint8_t* data, size_t len) {
    Pb r = {data, data + len};
    PbField f;
    char text[MESH_TEXT_LEN], info[24];
    while(pb_next(&r, &f)) {
        switch(f.field) {
        case 2:
            if(f.wire == 2) mt_packet(s, pb_sub(&f));
            break;
        case 3: { /* MyNodeInfo */
            Pb m = pb_sub(&f);
            PbField g;
            while(pb_next(&m, &g)) {
                if(g.field == 1 && g.wire == 0) s->my_node = (uint32_t)g.v;
            }
            break;
        }
        case 4: { /* NodeInfo */
            Pb m = pb_sub(&f);
            PbField g;
            uint32_t num = 0;
            PbField user = {0};
            while(pb_next(&m, &g)) {
                if(g.field == 1 && g.wire == 0) num = (uint32_t)g.v;
                if(g.field == 2 && g.wire == 2) user = g;
            }
            if(num && user.data) mt_user(s, num, pb_sub(&user));
            break;
        }
        case 7: /* config_complete_id */
            s->config_done = true;
            if(s->emit) {
                const MtNode* me = mt_node(s, s->my_node, false);
                snprintf(
                    text,
                    sizeof(text),
                    "Verbunden mit %s, %u Knoten bekannt",
                    me && me->long_name[0] ? me->long_name : "Meshtastic-Knoten",
                    s->node_count);
                char meta[MESH_META_LEN];
                snprintf(meta, sizeof(meta), "%s Meshtastic", s->clock);
                s->emit(s->ctx, meta, text, MESH_NO_RSSI);
            }
            snprintf(info, sizeof(info), "%u Knoten", s->node_count);
            if(s->info) s->info(s->ctx, info);
            break;
        case 8: /* rebooted */
            if(s->emit) {
                char meta[MESH_META_LEN];
                snprintf(meta, sizeof(meta), "%s Meshtastic", s->clock);
                s->emit(s->ctx, meta, "Knoten neu gestartet", MESH_NO_RSSI);
            }
            break;
        case 13: { /* DeviceMetadata */
            Pb m = pb_sub(&f);
            PbField g;
            while(pb_next(&m, &g)) {
                if(g.field == 1 && g.wire == 2 && s->emit) {
                    char ver[24], meta[MESH_META_LEN];
                    mesh_ascii(ver, sizeof(ver), g.data, g.len);
                    snprintf(text, sizeof(text), "Firmware %s", ver);
                    snprintf(meta, sizeof(meta), "%s Meshtastic", s->clock);
                    s->emit(s->ctx, meta, text, MESH_NO_RSSI);
                }
            }
            break;
        }
        default:
            break;
        }
    }
}

void mt_feed(MtState* s, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        const uint8_t b = data[i];
        switch(s->frame_state) {
        case 0:
            if(b == MT_START1) s->frame_state = 1;
            break; /* everything else is the node's debug log */
        case 1:
            s->frame_state = b == MT_START2 ? 2 : (b == MT_START1 ? 1 : 0);
            break;
        case 2:
            s->frame_len = (uint16_t)b << 8;
            s->frame_state = 3;
            break;
        case 3:
            s->frame_len |= b;
            s->frame_pos = 0;
            /* 512 is the protocol maximum: a larger value means lost sync */
            s->frame_state = (s->frame_len > 0 && s->frame_len <= 512) ? 4 : 0;
            break;
        default:
            s->frame[s->frame_pos++] = b;
            if(s->frame_pos >= s->frame_len) {
                mt_handle_from_radio(s, s->frame, s->frame_len);
                s->frame_state = 0;
            }
            break;
        }
    }
}

static size_t pb_put_varint(uint8_t* out, uint64_t v) {
    size_t n = 0;
    do {
        uint8_t b = v & 0x7F;
        v >>= 7;
        if(v) b |= 0x80;
        out[n++] = b;
    } while(v);
    return n;
}

static size_t mt_frame(uint8_t* out, const uint8_t* body, size_t len) {
    out[0] = MT_START1;
    out[1] = MT_START2;
    out[2] = (uint8_t)(len >> 8);
    out[3] = (uint8_t)len;
    memcpy(out + 4, body, len);
    return len + 4;
}

size_t mt_build_want_config(uint8_t* out, uint32_t config_id) {
    /* The node may sleep on serial: wake it with START2 bytes first. */
    memset(out, MT_START2, 32);
    uint8_t body[8];
    size_t n = 0;
    body[n++] = (3 << 3) | 0; /* ToRadio.want_config_id */
    n += pb_put_varint(body + n, config_id);
    return 32 + mt_frame(out + 32, body, n);
}

size_t mt_build_heartbeat(uint8_t* out) {
    const uint8_t body[] = {(7 << 3) | 2, 0}; /* ToRadio.heartbeat = {} */
    return mt_frame(out, body, sizeof(body));
}

/* ============================================================== MeshCore */

#define MC_CMD_APP_START     1
#define MC_CMD_GET_CONTACTS  4
#define MC_CMD_SYNC_NEXT     10
#define MC_CMD_DEVICE_QUERY  22

#define MC_RESP_OK             0
#define MC_RESP_ERR            1
#define MC_RESP_CONTACTS_START 2
#define MC_RESP_CONTACT        3
#define MC_RESP_END_CONTACTS   4
#define MC_RESP_SELF_INFO      5
#define MC_RESP_CONTACT_MSG    7
#define MC_RESP_CHANNEL_MSG    8
#define MC_RESP_NO_MORE        10
#define MC_RESP_DEVICE_INFO    13
#define MC_RESP_CONTACT_MSG_V3 16
#define MC_RESP_CHANNEL_MSG_V3 17

#define MC_PUSH_ADVERT       0x80
#define MC_PUSH_PATH_UPDATED 0x81
#define MC_PUSH_SEND_CONF    0x82
#define MC_PUSH_MSG_WAITING  0x83
#define MC_PUSH_LOG_RX       0x88
#define MC_PUSH_NEW_ADVERT   0x8A

#define MC_PUB_KEY 32
#define MC_MAX_PATH 64
/* contact frame: code, pubkey, type, flags, out_path_len, out_path, name,
 * last_advert, lat, lon, lastmod */
#define MC_CONTACT_NAME (1 + MC_PUB_KEY + 3 + MC_MAX_PATH)
#define MC_CONTACT_LEN  (MC_CONTACT_NAME + 32 + 16)

static const char* const mc_adv_types[] = {"?", "Chat", "Repeater", "Raum", "Sensor"};
static const char* const mc_payload_types[16] = {
    "REQ", "RESP", "TXT", "ACK", "ADVERT", "GRP_TXT", "GRP_DATA", "ANON_REQ",
    "PATH", "TRACE", "MULTI", "CTRL", "T12", "T13", "T14", "RAW"};
static const char* const mc_route_types[4] = {"TFlood", "Flood", "Direkt", "TDirekt"};

void mc_init(McState* s, MeshEmit emit, MeshInfo info, void* ctx) {
    memset(s, 0, sizeof(*s));
    s->emit = emit;
    s->info = info;
    s->ctx = ctx;
    snprintf(s->clock, sizeof(s->clock), "--:--");
}

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void mc_contact_name(const McState* s, const uint8_t* prefix, char* out, size_t cap) {
    for(uint8_t i = 0; i < s->contact_count; i++) {
        if(memcmp(s->contacts[i].prefix, prefix, 6) == 0) {
            snprintf(out, cap, "%s", s->contacts[i].name);
            return;
        }
    }
    snprintf(out, cap, "%02X%02X%02X", prefix[0], prefix[1], prefix[2]);
}

static void mc_store_contact(McState* s, const uint8_t* pubkey, const char* name) {
    McContact* c = NULL;
    for(uint8_t i = 0; i < s->contact_count; i++) {
        if(memcmp(s->contacts[i].prefix, pubkey, 6) == 0) c = &s->contacts[i];
    }
    if(!c) {
        if(s->contact_count < MESH_NODES) {
            c = &s->contacts[s->contact_count++];
        } else {
            memmove(&s->contacts[0], &s->contacts[1], sizeof(McContact) * (MESH_NODES - 1));
            c = &s->contacts[MESH_NODES - 1];
        }
        memcpy(c->prefix, pubkey, 6);
    }
    snprintf(c->name, sizeof(c->name), "%s", name);
}

static void mc_latlon(int32_t lat, int32_t lon, char* out, size_t cap) {
    char la[16], lo[16];
    fmt_scaled(la, sizeof(la), lat, 6);
    fmt_scaled(lo, sizeof(lo), lon, 6);
    snprintf(out, cap, " %s, %s", la, lo);
}

/* Contact frame (RESP_CODE_CONTACT, PUSH_CODE_NEW_ADVERT). */
static void mc_contact(McState* s, const uint8_t* d, size_t len, bool announce) {
    if(len < MC_CONTACT_NAME + 1) return;
    char name[33];
    mesh_ascii(name, sizeof(name), d + MC_CONTACT_NAME, len - MC_CONTACT_NAME < 32 ? len - MC_CONTACT_NAME : 32);
    mc_store_contact(s, d + 1, name);
    if(!announce || !s->emit) return;
    const uint8_t type = d[1 + MC_PUB_KEY];
    char text[MESH_TEXT_LEN], meta[MESH_META_LEN];
    snprintf(
        text, sizeof(text), "Neuer Knoten: %s (%s)", name, type < 5 ? mc_adv_types[type] : "?");
    if(len >= MC_CONTACT_NAME + 32 + 12) {
        const int32_t lat = (int32_t)rd32(d + MC_CONTACT_NAME + 36);
        const int32_t lon = (int32_t)rd32(d + MC_CONTACT_NAME + 40);
        if(lat || lon) {
            char pos[40];
            mc_latlon(lat, lon, pos, sizeof(pos));
            append(text, sizeof(text), pos);
        }
    }
    snprintf(meta, sizeof(meta), "%s Advert", s->clock);
    s->emit(s->ctx, meta, text, MESH_NO_RSSI);
}

/* Raw over-the-air packet (PUSH_CODE_LOG_RX_DATA): header, path, payload. */
static void mc_raw_packet(McState* s, int8_t snr4, int8_t rssi, const uint8_t* raw, size_t len) {
    if(len < 2) return;
    size_t i = 0;
    const uint8_t header = raw[i++];
    const uint8_t route = header & 3;
    const uint8_t type = (header >> 2) & 0x0F;
    if(route == 0 || route == 3) i += 4; /* transport codes */
    if(i >= len) return;
    const uint8_t path_len = raw[i++];
    const uint8_t hops = path_len & 63;
    const uint8_t hash_size = (path_len >> 6) + 1;
    i += (size_t)hops * hash_size;
    if(i > len) return;
    const uint8_t* pl = raw + i;
    const size_t pl_len = len - i;

    char text[MESH_TEXT_LEN];
    snprintf(
        text,
        sizeof(text),
        "%s %s %u Hop",
        mc_payload_types[type],
        mc_route_types[route],
        hops);
    if(type == 4 && pl_len > MC_PUB_KEY + 4 + 64) { /* ADVERT */
        const uint8_t* app = pl + MC_PUB_KEY + 4 + 64;
        const size_t app_len = pl_len - (MC_PUB_KEY + 4 + 64);
        const uint8_t flags = app[0];
        size_t k = 1;
        int32_t lat = 0, lon = 0;
        if((flags & 0x10) && k + 8 <= app_len) {
            lat = (int32_t)rd32(app + k);
            lon = (int32_t)rd32(app + k + 4);
            k += 8;
        }
        if(flags & 0x20) k += 2;
        if(flags & 0x40) k += 2;
        char name[33] = "";
        if((flags & 0x80) && k < app_len) {
            mesh_ascii(name, sizeof(name), app + k, app_len - k < 32 ? app_len - k : 32);
            mc_store_contact(s, pl, name);
        }
        char part[80];
        snprintf(
            part,
            sizeof(part),
            ": %s (%s)",
            name[0] ? name : "?",
            (flags & 0x0F) < 5 ? mc_adv_types[flags & 0x0F] : "?");
        append(text, sizeof(text), part);
        if(lat || lon) {
            mc_latlon(lat, lon, part, sizeof(part));
            append(text, sizeof(text), part);
        }
    } else if((type == 5 || type == 6) && pl_len >= 1) {
        char part[24];
        snprintf(part, sizeof(part), ", Kanal-Hash %02X", pl[0]);
        append(text, sizeof(text), part);
    } else if((type <= 2 || type == 8) && pl_len >= 2) {
        char part[24];
        snprintf(part, sizeof(part), ", %02X>%02X", pl[1], pl[0]);
        append(text, sizeof(text), part);
    }
    char num[12], part[24];
    fmt_scaled(num, sizeof(num), (int64_t)snr4 * 10 / 4, 1);
    snprintf(part, sizeof(part), " SNR %s", num);
    append(text, sizeof(text), part);

    char meta[MESH_META_LEN];
    snprintf(meta, sizeof(meta), "%s RX %ddBm", s->clock, rssi);
    s->packets++;
    if(s->emit) s->emit(s->ctx, meta, text, rssi);
}

static void mc_message(McState* s, const uint8_t* d, size_t len, bool channel, bool v3) {
    size_t i = 1;
    int64_t snr = 0;
    bool has_snr = false;
    if(v3) {
        if(len < 4) return;
        snr = (int64_t)(int8_t)d[1] * 10 / 4;
        has_snr = true;
        i = 4;
    }
    char from[24], meta[MESH_META_LEN], text[MESH_TEXT_LEN];
    if(channel) {
        if(len < i + 7) return;
        const uint8_t idx = d[i];
        const uint8_t path_len = d[i + 1];
        i += 3 + 4; /* channel, path_len, txt_type, timestamp */
        snprintf(from, sizeof(from), "Kanal %u", idx);
        mesh_ascii(text, sizeof(text), d + i, len - i);
        snprintf(meta, sizeof(meta), "%s %s", s->clock, from);
        if(path_len != 0xFF) {
            char part[16];
            snprintf(part, sizeof(part), " %uH", path_len & 63);
            append(meta, sizeof(meta), part);
        }
    } else {
        if(len < i + 12) return;
        mc_contact_name(s, d + i, from, sizeof(from));
        const uint8_t txt_type = d[i + 7];
        i += 6 + 1 + 1 + 4; /* prefix, path_len, txt_type, timestamp */
        if(txt_type == 2) i += 4; /* signed: sender prefix */
        if(i > len) return;
        mesh_ascii(text, sizeof(text), d + i, len - i);
        snprintf(meta, sizeof(meta), "%s %s>Ich", s->clock, from);
    }
    if(has_snr) {
        char num[12], part[20];
        fmt_scaled(num, sizeof(num), snr, 1);
        snprintf(part, sizeof(part), " [SNR %s]", num);
        append(text, sizeof(text), part);
    }
    if(s->emit) s->emit(s->ctx, meta, text, MESH_NO_RSSI);
}

void mc_handle_frame(McState* s, const uint8_t* d, size_t len) {
    if(len < 1) return;
    char text[MESH_TEXT_LEN], meta[MESH_META_LEN], info[24];
    switch(d[0]) {
    case MC_RESP_DEVICE_INFO:
        if(len >= 80 && s->emit) {
            char manu[41], ver[21];
            mesh_ascii(manu, sizeof(manu), d + 20, 40);
            mesh_ascii(ver, sizeof(ver), d + 60, 20);
            snprintf(text, sizeof(text), "Firmware %s, %s", ver, manu);
            snprintf(meta, sizeof(meta), "%s MeshCore", s->clock);
            s->emit(s->ctx, meta, text, MESH_NO_RSSI);
        }
        break;
    case MC_RESP_SELF_INFO:
        s->connected = true;
        if(len >= 58) {
            const uint32_t khz = rd32(d + 48);
            const uint32_t bw_hz = rd32(d + 52);
            const uint8_t sf = d[56], cr = d[57];
            char name[33], f[16], bw[16];
            mesh_ascii(name, sizeof(name), d + 58, len - 58);
            fmt_scaled(f, sizeof(f), khz, 3);
            fmt_scaled(bw, sizeof(bw), bw_hz / 100, 1);
            snprintf(
                text,
                sizeof(text),
                "Verbunden mit %s: %s MHz, BW %s kHz, SF%u, CR4/%u",
                name,
                f,
                bw,
                sf,
                cr);
            snprintf(meta, sizeof(meta), "%s MeshCore", s->clock);
            if(s->emit) s->emit(s->ctx, meta, text, MESH_NO_RSSI);
            snprintf(info, sizeof(info), "%s SF%u", f, sf);
            if(s->info) s->info(s->ctx, info);
        }
        break;
    case MC_RESP_CONTACT:
        mc_contact(s, d, len, false);
        break;
    case MC_RESP_END_CONTACTS:
        snprintf(info, sizeof(info), "%u Kontakte", s->contact_count);
        if(s->info) s->info(s->ctx, info);
        break;
    case MC_RESP_CONTACT_MSG:
    case MC_RESP_CONTACT_MSG_V3:
        mc_message(s, d, len, false, d[0] == MC_RESP_CONTACT_MSG_V3);
        s->want_sync = true; /* fetch the next one */
        break;
    case MC_RESP_CHANNEL_MSG:
    case MC_RESP_CHANNEL_MSG_V3:
        mc_message(s, d, len, true, d[0] == MC_RESP_CHANNEL_MSG_V3);
        s->want_sync = true;
        break;
    case MC_RESP_NO_MORE:
        s->want_sync = false;
        break;
    case MC_PUSH_MSG_WAITING:
        s->want_sync = true;
        break;
    case MC_PUSH_NEW_ADVERT:
        mc_contact(s, d, len, true);
        break;
    case MC_PUSH_ADVERT:
        if(len >= 1 + 6 && s->emit) {
            char name[24];
            mc_contact_name(s, d + 1, name, sizeof(name));
            snprintf(text, sizeof(text), "Advert von %s", name);
            snprintf(meta, sizeof(meta), "%s Advert", s->clock);
            s->emit(s->ctx, meta, text, MESH_NO_RSSI);
        }
        break;
    case MC_PUSH_LOG_RX:
        if(len >= 4) mc_raw_packet(s, (int8_t)d[1], (int8_t)d[2], d + 3, len - 3);
        break;
    default:
        break;
    }
}

void mc_feed(McState* s, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        const uint8_t b = data[i];
        switch(s->frame_state) {
        case 0:
            if(b == '>') s->frame_state = 1;
            break;
        case 1:
            s->frame_len = b;
            s->frame_state = 2;
            break;
        case 2:
            s->frame_len |= (uint16_t)b << 8;
            s->frame_pos = 0;
            s->frame_state = (s->frame_len > 0 && s->frame_len <= MESH_FRAME) ? 3 : 0;
            break;
        default:
            s->frame[s->frame_pos++] = b;
            if(s->frame_pos >= s->frame_len) {
                mc_handle_frame(s, s->frame, s->frame_len);
                s->frame_state = 0;
            }
            break;
        }
    }
}

static size_t mc_frame(uint8_t* out, const uint8_t* body, size_t len) {
    out[0] = '<';
    out[1] = (uint8_t)len;
    out[2] = (uint8_t)(len >> 8);
    memcpy(out + 3, body, len);
    return len + 3;
}

size_t mc_build_device_query(uint8_t* out) {
    const uint8_t body[] = {MC_CMD_DEVICE_QUERY, 3}; /* protocol version 3 */
    return mc_frame(out, body, sizeof(body));
}

size_t mc_build_app_start(uint8_t* out, const char* app_name) {
    uint8_t body[40] = {MC_CMD_APP_START}; /* + 7 reserved bytes */
    const size_t n = strlen(app_name) < 31 ? strlen(app_name) : 31;
    memcpy(body + 8, app_name, n);
    return mc_frame(out, body, 8 + n);
}

size_t mc_build_get_contacts(uint8_t* out) {
    const uint8_t body[] = {MC_CMD_GET_CONTACTS};
    return mc_frame(out, body, sizeof(body));
}

size_t mc_build_sync_next(uint8_t* out) {
    const uint8_t body[] = {MC_CMD_SYNC_NEXT};
    return mc_frame(out, body, sizeof(body));
}
