/* Renders the HD decoder screens (DMR cards, POCSAG list, detail, empty) with the real drawing code. */
#include "decoder_view.h"
#include <stdio.h>
#include <string.h>
void dump(const char*);
extern uint16_t g_accent;
uint16_t hdc_app_rgb(uint32_t);
static void add(DecModel* m, const char* meta, const char* text) {
    m->msg_head = (m->msg_head + 1) % DEC_MSGS;
    snprintf(m->msg[m->msg_head].meta, DEC_META_LEN, "%s", meta);
    snprintf(m->msg[m->msg_head].text, DEC_TEXT_LEN, "%s", text);
    if(m->msg_count < DEC_MSGS) m->msg_count++;
    m->msg_total++;
}
static void hist(DecModel* m, int busy) {
    for(int i = 0; i < DEC_HIST; i++) {
        int v = 8 + (i * 37 % 11);
        if(busy && i > 70 && i < 120) v = 70 + (i * 13 % 20);
        if(busy && i > 20 && i < 40) v = 55 + (i % 7) * 3;
        m->hist[i] = (uint8_t)v;
    }
    m->hist_head = DEC_HIST - 1;
    m->hist_valid = 1;
}
int main(void) {
    g_accent = hdc_app_rgb(0xF28C28);
    static DecModel m;
    /* DMR with two slots */
    memset(&m, 0, sizeof m);
    strcpy(m.title, "DMR 439.9500");
    strcpy(m.info, "Ruf TS2");
    hist(&m, 1);
    m.card[0] = (DecCard){1, 0, "TS1", "TG 262", "ID 2621234", "CC1  vor 0:42  BER 0.8 %", ""};
    m.card[1] = (DecCard){1, 1, "TS2", "TG 26232", "ID 2629876", "CC1  14 s  BER 0.3 %", ""};
    add(&m, "21:05 TS1 CC1 TG 262", "ID 2621234, 9s, BER 0.8%");
    add(&m, "21:06 TS2 CC1 TG 9", "ID 2625511, 4s, BER 1.2%");
    add(&m, "21:07 TS2 CC1 TG 26232", "ID 2629876 spricht ... 14s");
    strcpy(m.stats, "Sync 1824  EMB 98%  AFC +0.4 kHz");
    
    decoder_draw_hd(&m);
    dump("dec_dmr.ppm");
    /* dPMR one card */
    memset(&m, 0, sizeof m);
    strcpy(m.title, "dPMR 446.103125");
    strcpy(m.info, "dPMR446 K17");
    hist(&m, 1);
    m.card[0] = (DecCard){1, 1, "dPMR", "an 0000001", "ID 0004711", "CC17  6 s  BER 1.1 %", "NOTRUF"};
    add(&m, "21:07 dPMR CC17 an 0000001", "ID 0004711 spricht ... 6s NOTRUF");
    strcpy(m.stats, "Sync 41  CCH 95%");
    decoder_draw_hd(&m);
    dump("dec_dpmr.ppm");
    /* POCSAG list */
    memset(&m, 0, sizeof m);
    strcpy(m.title, "POCSAG 439.9875");
    strcpy(m.info, "1200 Bd");
    hist(&m, 1);
    add(&m, "20:58 RIC 1234567 A", "Nur Ton");
    add(&m, "21:01 RIC 208 D", "DAPNET: Wetter Berlin heute 4 Grad, morgen Regen, Wind aus West 20 km/h. Naechste Meldung 22 Uhr.");
    add(&m, "21:04 RIC 2504 D", "Einsatz: Brand Kueche, Hauptstrasse 12, zweiter Stock, Person vermisst");
    strcpy(m.stats, "3 Rufe  Polaritaet normal");
    decoder_draw_hd(&m);
    dump("dec_pocsag.ppm");
    m.detail = 1;
    decoder_draw_hd(&m);
    dump("dec_detail.ppm");
    /* BLE */
    memset(&m, 0, sizeof m);
    strcpy(m.title, "BLE-Geraete");
    strcpy(m.info, "12 Geraete");
    hist(&m, 0);
    add(&m, "C4:7A:..:91  -71 dBm", "Govee H5075: 21.4 C, 48 %");
    add(&m, "F2:11:..:0B  -58 dBm", "Apple FindMy (AirTag), getrennt vom Besitzer");
    add(&m, "D8:3A:..:12  -64 dBm", "BTHome v2: 19.8 C, 55 %, Akku 87 %");
    strcpy(m.stats, "Passiver Scan  40 Pakete/s");
    decoder_draw_hd(&m);
    dump("dec_ble.ppm");
    /* empty */
    memset(&m, 0, sizeof m);
    strcpy(m.title, "DMR 433.4500");
    strcpy(m.info, "DMR S0 Simplex");
    hist(&m, 0);
    strcpy(m.hint, "Warte auf DMR ...\nOK: Menue (Kanalliste), Links/Rechts: Kanal");
    decoder_draw_hd(&m);
    dump("dec_empty.ppm");
    return 0;
}
