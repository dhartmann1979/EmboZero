/* Host test: Meshtastic FromRadio / MeshCore companion frames -> lines. */
#include "../mesh_proto.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char last_meta[64], last_text[256];
static int last_rssi, emits;
static char last_info[32];
static void emit(void* c, const char* m, const char* t, int r) {
    (void)c;
    snprintf(last_meta, sizeof last_meta, "%s", m);
    snprintf(last_text, sizeof last_text, "%s", t);
    last_rssi = r;
    emits++;
    printf("  [%s] %s (%d)\n", m, t, r);
}
static void info(void* c, const char* i) {
    (void)c;
    snprintf(last_info, sizeof last_info, "%s", i);
}

/* tiny protobuf writer */
typedef struct { uint8_t b[600]; size_t n; } Buf;
static void varint(Buf* o, uint64_t v) { do { uint8_t x = v & 0x7f; v >>= 7; if(v) x |= 0x80; o->b[o->n++] = x; } while(v); }
static void key(Buf* o, int f, int w) { varint(o, (uint64_t)(f << 3 | w)); }
static void f_varint(Buf* o, int f, uint64_t v) { key(o, f, 0); varint(o, v); }
static void f_fixed32(Buf* o, int f, uint32_t v) { key(o, f, 5); for(int i = 0; i < 4; i++) o->b[o->n++] = (v >> (8 * i)) & 0xff; }
static void f_float(Buf* o, int f, float x) { uint32_t u; memcpy(&u, &x, 4); f_fixed32(o, f, u); }
static void f_bytes(Buf* o, int f, const void* d, size_t l) { key(o, f, 2); varint(o, l); memcpy(o->b + o->n, d, l); o->n += l; }
static void f_sub(Buf* o, int f, const Buf* s) { f_bytes(o, f, s->b, s->n); }

static void frame_and_feed(MtState* s, const Buf* fr) {
    uint8_t out[700] = {0x94, 0xC3, (uint8_t)(fr->n >> 8), (uint8_t)fr->n};
    memcpy(out + 4, fr->b, fr->n);
    /* debug log text around the frame, fed in odd chunks */
    const char* noise = "INFO | ??:??:?? 5 [Router] Received\r\n";
    mt_feed(s, (const uint8_t*)noise, strlen(noise));
    for(size_t i = 0; i < fr->n + 4; i += 7) mt_feed(s, out + i, (fr->n + 4 - i) < 7 ? fr->n + 4 - i : 7);
}

int main(void) {
    MtState mt;
    mt_init(&mt, emit, info, NULL);
    strcpy(mt.clock, "23:41");

    /* NodeInfo for 0x1234abcd: "Daniel T-Embed" / "DANI" */
    Buf user = {0}, ni = {0}, fr = {0};
    f_bytes(&user, 1, "!1234abcd", 9);
    f_bytes(&user, 2, "Daniel T-Embed", 14);
    f_bytes(&user, 3, "DANI", 4);
    f_varint(&ni, 1, 0x1234abcd);
    f_sub(&ni, 2, &user);
    f_sub(&fr, 4, &ni);
    frame_and_feed(&mt, &fr);
    assert(mt.node_count == 1);

    /* my_info + config complete */
    Buf my = {0};
    f_varint(&my, 1, 0x1234abcd);
    memset(&fr, 0, sizeof fr);
    f_sub(&fr, 3, &my);
    f_varint(&fr, 7, 42);
    frame_and_feed(&mt, &fr);
    assert(strstr(last_text, "Daniel T-Embed") && strcmp(last_info, "1 Knoten") == 0);

    /* text packet from DANI to broadcast, umlauts, rssi -97, snr 6.25, 2 hops */
    Buf data = {0}, pkt = {0};
    f_varint(&data, 1, 1);
    f_bytes(&data, 2, "Gr\xC3\xBC\xC3\x9F" "e aus K\xC3\xB6ln \xF0\x9F\x91\x8B", 22);
    f_fixed32(&pkt, 1, 0x1234abcd);
    f_fixed32(&pkt, 2, 0xffffffff);
    f_sub(&pkt, 4, &data);
    f_float(&pkt, 8, 6.25f);
    f_varint(&pkt, 9, 1);
    f_varint(&pkt, 12, (uint64_t)(int64_t)-97);
    f_varint(&pkt, 15, 3);
    memset(&fr, 0, sizeof fr);
    f_varint(&fr, 1, 7);
    f_sub(&fr, 2, &pkt);
    frame_and_feed(&mt, &fr);
    assert(strcmp(last_meta, "23:41 DANI>Alle Text") == 0);
    assert(strncmp(last_text, "Gruesse aus Koeln ?", 19) == 0);
    assert(strstr(last_text, "[2 Hop]") && strstr(last_text, "SNR 6.3"));
    assert(last_rssi == -97);

    /* position from unknown node */
    Buf pos = {0};
    f_fixed32(&pos, 1, (uint32_t)(int32_t)525200000);
    f_fixed32(&pos, 2, (uint32_t)(int32_t)134049500);
    f_varint(&pos, 3, 34);
    memset(&data, 0, sizeof data); memset(&pkt, 0, sizeof pkt); memset(&fr, 0, sizeof fr);
    f_varint(&data, 1, 3);
    f_sub(&data, 2, &pos);
    f_fixed32(&pkt, 1, 0xdeadbeef);
    f_fixed32(&pkt, 2, 0xffffffff);
    f_sub(&pkt, 4, &data);
    f_sub(&fr, 2, &pkt);
    frame_and_feed(&mt, &fr);
    assert(strcmp(last_meta, "23:41 !beef>Alle Pos") == 0);
    assert(strcmp(last_text, "Position 52.52000, 13.40495 34m") == 0);

    /* telemetry device metrics */
    Buf tel = {0}, dm = {0};
    f_varint(&dm, 1, 87);
    f_float(&dm, 2, 4.05f);
    f_float(&dm, 3, 12.34f);
    f_sub(&tel, 2, &dm);
    memset(&data, 0, sizeof data); memset(&pkt, 0, sizeof pkt); memset(&fr, 0, sizeof fr);
    f_varint(&data, 1, 67);
    f_sub(&data, 2, &tel);
    f_fixed32(&pkt, 1, 0x1234abcd);
    f_fixed32(&pkt, 2, 0xffffffff);
    f_sub(&pkt, 4, &data);
    f_sub(&fr, 2, &pkt);
    frame_and_feed(&mt, &fr);
    assert(strcmp(last_text, "Geraet: Akku 87% 4.05V Kanal 12.3%") == 0);

    /* encrypted */
    memset(&pkt, 0, sizeof pkt); memset(&fr, 0, sizeof fr);
    f_fixed32(&pkt, 1, 0x1234abcd);
    f_fixed32(&pkt, 2, 0xffffffff);
    f_varint(&pkt, 3, 0x08);
    f_bytes(&pkt, 5, "0123456789", 10);
    f_sub(&fr, 2, &pkt);
    frame_and_feed(&mt, &fr);
    assert(strstr(last_text, "Verschluesselt (Kanal-Hash 08), 10 Bytes"));

    uint8_t out[64];
    size_t n = mt_build_want_config(out, 0x1234);
    assert(n == 32 + 4 + 3 && out[32] == 0x94 && out[33] == 0xC3 && out[35] == 3 && out[36] == 0x18);
    n = mt_build_heartbeat(out);
    assert(n == 6 && out[4] == 0x3A && out[5] == 0);

    /* ---------------- MeshCore */
    McState mc;
    mc_init(&mc, emit, info, NULL);
    strcpy(mc.clock, "23:42");
    uint8_t f[300];
    /* SELF_INFO */
    memset(f, 0, sizeof f);
    f[0] = 5; f[1] = 1; f[2] = 22; f[3] = 22;
    uint32_t khz = 869618, bw = 62500;
    memcpy(f + 48, &khz, 4); memcpy(f + 52, &bw, 4); f[56] = 8; f[57] = 8;
    memcpy(f + 58, "T-Embed Node", 12);
    uint8_t fr2[400];
    size_t len = 58 + 12;
    fr2[0] = '>'; fr2[1] = len & 0xff; fr2[2] = len >> 8; memcpy(fr2 + 3, f, len);
    mc_feed(&mc, (const uint8_t*)"garbage", 7);
    mc_feed(&mc, fr2, len + 3);
    assert(strstr(last_text, "869.618 MHz, BW 62.5 kHz, SF8, CR4/8"));
    assert(strcmp(last_info, "869.618 SF8") == 0);

    /* contact list entry */
    memset(f, 0, sizeof f);
    f[0] = 3;
    for(int i = 0; i < 32; i++) f[1 + i] = 0xA0 + i;
    f[33] = 2;
    memcpy(f + 36 + 64, "Repeater Dom", 12);
    mc_handle_frame(&mc, f, 36 + 64 + 32 + 16);
    assert(mc.contact_count == 1);

    /* contact message v3 from that contact */
    memset(f, 0, sizeof f);
    f[0] = 16; f[1] = (uint8_t)(int8_t)25; /* snr 6.25 */
    for(int i = 0; i < 6; i++) f[4 + i] = 0xA0 + i;
    f[10] = 2; f[11] = 0;
    memcpy(f + 16, "Hallo", 5);
    emits = 0;
    mc_handle_frame(&mc, f, 21);
    assert(emits == 1 && strcmp(last_meta, "23:42 Repeater Dom>Ich") == 0);
    assert(strncmp(last_text, "Hallo [SNR 6.2", 14) == 0 && mc.want_sync);

    /* channel message v3 */
    memset(f, 0, sizeof f);
    f[0] = 17; f[1] = 8; f[4] = 0; f[5] = 3; f[6] = 0;
    memcpy(f + 11, "Bob: Test 123", 13);
    mc_handle_frame(&mc, f, 24);
    assert(strcmp(last_meta, "23:42 Kanal 0 3H") == 0 && strncmp(last_text, "Bob: Test 123", 13) == 0);
    uint8_t nm = 10;
    mc_handle_frame(&mc, &nm, 1);
    assert(!mc.want_sync);

    /* raw advert packet: flood, 2 hops, name + position */
    uint8_t raw[200]; size_t r = 0;
    raw[r++] = (4 << 2) | 1;
    raw[r++] = 2; raw[r++] = 0x11; raw[r++] = 0x22;
    for(int i = 0; i < 32; i++) raw[r++] = 0x50 + i;
    for(int i = 0; i < 4 + 64; i++) raw[r++] = 0;
    raw[r++] = 0x80 | 0x10 | 2;
    int32_t lat = 52520000, lon = 13404950;
    memcpy(raw + r, &lat, 4); r += 4; memcpy(raw + r, &lon, 4); r += 4;
    memcpy(raw + r, "Berlin-Rpt", 10); r += 10;
    f[0] = 0x88; f[1] = (uint8_t)(int8_t)-10; f[2] = (uint8_t)(int8_t)-101;
    memcpy(f + 3, raw, r);
    mc_handle_frame(&mc, f, r + 3);
    assert(strcmp(last_meta, "23:42 RX -101dBm") == 0 && last_rssi == -101);
    assert(strstr(last_text, "ADVERT Flood 2 Hop: Berlin-Rpt (Repeater) 52.520000, 13.404950 SNR -2.5"));

    n = mc_build_app_start(out, "T-Embed SDR");
    assert(out[0] == '<' && out[1] == 19 && out[3] == 1 && memcmp(out + 11, "T-Embed SDR", 11) == 0);
    n = mc_build_device_query(out);
    assert(n == 5 && out[3] == 22 && out[4] == 3);
    printf("mesh: OK\n");
    return 0;
}
