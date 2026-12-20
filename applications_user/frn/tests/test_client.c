/* Host test: FRN protocol client against tests/fake_server.py. */
#include "../frn_client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int voices, rx_starts, rx_ends, txon;
static void v(void* c, const int16_t* p, size_t n) { (void)c; (void)p; if(n == 1600) voices++; }
static void rs(void* c) { (void)c; rx_starts++; }
static void re(void* c) { (void)c; rx_ends++; }
static void tx(void* c, FrnTx t, const char* r) { (void)c; (void)r; if(t == FrnTxOn) txon++; }
static void no(void* c, const char* t) { (void)c; printf("  notice: %s\n", t); }
int main(int argc, char** argv) {
    FrnCallbacks cb = {.voice = v, .rx_start = rs, .rx_end = re, .tx_state = tx, .notice = no};
    FrnClient* c = frn_client_alloc(&cb);
    FrnLogin l = {0};
    snprintf(l.host, sizeof(l.host), "127.0.0.1"); l.port = (uint16_t)atoi(argv[1]);
    snprintf(l.email, sizeof(l.email), "a@b.c"); snprintf(l.password, sizeof(l.password), "pw<x>");
    snprintf(l.on, sizeof(l.on), "DO1ADN, Daniel"); snprintf(l.band, sizeof(l.band), "PC Only");
    snprintf(l.room, sizeof(l.room), "Nachtschicht"); snprintf(l.country, sizeof(l.country), "Germany");
    frn_client_connect(c, &l);
    int fails = 0;
    for(int i = 0; i < 40; i++) { usleep(100000); if(frn_client_model(c)->state == FrnStateOnline && voices >= 3) break; }
    usleep(1500000); /* rx watchdog ends the burst */
    FrnModel* m = frn_client_model(c);
    frn_client_lock(c);
    printf("state %d access %s id %s info '%s' stations %d rooms %d texts %d voices %d rx %d/%d heard %d\n", m->state, m->access, m->own_id, m->net_info,
           m->station_count, m->room_count, m->text_count, voices, rx_starts, rx_ends, m->heard_count);
#define CHECK(x) do { if(!(x)) { printf("FAIL %s\n", #x); fails++; } } while(0)
    CHECK(m->state == FrnStateOnline);
    CHECK(strcmp(m->access, "OK") == 0);
    CHECK(strcmp(m->net_info, "Willkommen im Test") == 0);
    CHECK(m->station_count == 2 && strcmp(m->stations[0].callsign, "DL2XYZ") == 0 && strcmp(m->stations[0].name, "Anke") == 0);
    CHECK(m->stations[1].muted && m->stations[1].status == 2 && strcmp(m->stations[1].type, "Crosslink") == 0);
    CHECK(m->room_count == 2 && strcmp(m->rooms[1], "Plauderecke") == 0);
    CHECK(m->text_count == 1 && strcmp(m->texts[0].from, "DL2XYZ") == 0 && strcmp(m->texts[0].text, "Hallo Embo") == 0);
    CHECK(voices == 3 && rx_starts == 1 && rx_ends == 1);
    CHECK(m->heard_count == 1 && strcmp(m->heard[0].callsign, "DL2XYZ") == 0);
    frn_client_unlock(c);
    frn_client_tx_begin(c);
    uint8_t pkt[325] = {0};
    for(int i = 0; i < 4; i++) { frn_client_tx_packet(c, pkt); usleep(200000); }
    frn_client_tx_end(c);
    usleep(500000);
    CHECK(txon == 1);
    CHECK(frn_client_model(c)->tx_packets == 4);
    frn_client_free(c);
    printf(fails ? "client: %d FAILED\n" : "client: ok\n", fails);
    return fails != 0;
}
