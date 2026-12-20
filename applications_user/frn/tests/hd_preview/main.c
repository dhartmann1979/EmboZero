/* PC preview of the FRN screens with the real drawing code (frn_view.c): ./run.sh [outdir] */
#include "../../frn_view.h"
#include <stdio.h>
#include <string.h>
#include <nui.h>
extern uint16_t g_accent;
void dump(const char* fn);
static FrnModel m;
static void station(int i, const char* call, const char* name, const char* city, int st, bool muted, const char* type) {
    FrnStation* s = &m.stations[i];
    snprintf(s->callsign, sizeof(s->callsign), "%s", call); snprintf(s->name, sizeof(s->name), "%s", name);
    snprintf(s->city, sizeof(s->city), "%s", city); s->status = st; s->muted = muted; snprintf(s->type, sizeof(s->type), "%s", type);
    snprintf(s->country, sizeof(s->country), "Germany");
}
static void heard(int i, const char* call, const char* name, uint32_t start, uint32_t dur, bool own) {
    FrnHeard* h = &m.heard[i]; snprintf(h->callsign, sizeof(h->callsign), "%s", call); snprintf(h->name, sizeof(h->name), "%s", name);
    h->start = start; h->dur_ms = dur; h->own = own;
}
static void base(FrnView* v) {
    memset(v, 0, sizeof(*v)); v->m = &m; v->now = 4000000; v->volume = 0.7f;
    snprintf(v->channel, sizeof(v->channel), "1 Nachtschicht");
    snprintf(v->hint_left, sizeof(v->hint_left), "OK halten: Senden · 2× OK: Menü");
    snprintf(v->hint_right, sizeof(v->hint_right), "Vol 70 %%");
    snprintf(v->chips[0], 20, "FRN"); snprintf(v->chips[1], 20, "QRV"); v->chip_n = 2;
}
int main(void) {
    g_accent = nui_rgb(0x5A, 0xB4, 0xF0);
    station(0, "DO1ADN", "Daniel", "Minden - Dankersen", 0, false, "PC Only");
    station(1, "DB0NS", "Relais", "Porta Westfalica", 0, false, "Gateway");
    station(2, "DL2XYZ", "Anke", "Bielefeld - Mitte", 0, false, "PC Only");
    station(3, "DG9ABC", "Jens", "Herford - Elverdissen", 2, false, "PC Only");
    station(4, "13DE123", "Tom", "Hannover", 1, true, "PC Only");
    station(5, "DM5QRP", "Sabine", "Lübbecke", 0, false, "Crosslink");
    m.station_count = 6; m.rx_active = true; m.rx_index = 3; m.rx_start = 4000000 - 20000;
    heard(0, "DL2XYZ", "Anke", 4000000 - 20000, 0, false);
    heard(1, "DM5QRP", "Sabine", 4000000 - 120000, 29000, false);
    heard(2, "DO1ADN", "Daniel", 4000000 - 480000, 12000, true);
    heard(3, "DG9ABC", "Jens", 4000000 - 840000, 28000, false);
    heard(4, "13DE123", "Tom", 4000000 - 1200000, 34000, false);
    heard(5, "DB0NS", "Relais", 4000000 - 1500000, 14000, false);
    heard(6, "DL2XYZ", "Anke", 4000000 - 1900000, 15000, false);
    m.heard_count = 7;
    snprintf(m.texts[0].from, 24, "DL2XYZ"); snprintf(m.texts[0].text, 120, "Gute Nacht zusammen, bis morgen!");
    snprintf(m.texts[1].from, 24, "DM5QRP"); snprintf(m.texts[1].text, 120, "Hört mich jemand über Embo?"); m.texts[1].priv = true;
    snprintf(m.texts[2].from, 24, "DG9ABC"); snprintf(m.texts[2].text, 120, "Runde heute um 21 Uhr im Raum Plauderecke");
    m.text_count = 3;
    FrnView v;
    /* 01 receive */
    base(&v); snprintf(v.badge, 4, "RX"); v.state_kind = 1; snprintf(v.big, 40, "DL2XYZ"); snprintf(v.sub, 64, "Anke · Bielefeld - Mitte");
    snprintf(v.chips[2], 20, "PC Only"); snprintf(v.chips[3], 20, "Germany"); v.chip_n = 4; snprintf(v.state, 40, "Empfang"); snprintf(v.timer, 12, "0:20");
    snprintf(v.line2, 64, "heute 34 Durchgänge · Nachtschicht"); snprintf(v.last, 64, "Zuletzt DM5QRP Sabine"); snprintf(v.last_ago, 16, "vor 2 min"); v.level_db = -9;
    frn_view_draw_hd(&v); dump("01_empfang.ppm");
    /* 02 transmit */
    base(&v); snprintf(v.badge, 4, "TX"); v.state_kind = 2; snprintf(v.big, 40, "DO1ADN"); snprintf(v.sub, 64, "an Nachtschicht"); snprintf(v.chips[2], 20, "7 St."); v.chip_n = 3;
    snprintf(v.state, 40, "SPRICHT"); snprintf(v.timer, 12, "0:13"); snprintf(v.line2, 64, "2:47 übrig von 3:00"); snprintf(v.last, 64, "Zuletzt DM5QRP Sabine"); snprintf(v.last_ago, 16, "vor 2 min");
    v.level_db = -12; v.level_tx = true; frn_view_draw_hd(&v); dump("02_senden.ppm");
    /* 03 ready + volume */
    base(&v); snprintf(v.badge, 4, "RX"); v.state_kind = 0; snprintf(v.big, 40, "Nachtschicht"); snprintf(v.sub, 64, "Auf der NachtSchicht"); snprintf(v.chips[2], 20, "7 St."); v.chip_n = 3;
    snprintf(v.state, 40, "BEREIT"); snprintf(v.line2, 64, "OK · 7 Stationen · 38 ms"); snprintf(v.last, 64, "Zuletzt DL2XYZ Anke"); snprintf(v.last_ago, 16, "vor 12 s"); v.level_db = -90;
    v.show_volume = true; v.volume = 0.75f; snprintf(v.hint_right, 24, "Vol 75 %%"); frn_view_draw_hd(&v); dump("03_bereit_lautstaerke.ppm");
    /* 04 offline */
    base(&v); snprintf(v.badge, 4, "OFF"); v.state_kind = 4; snprintf(v.big, 40, "Embo Zero FRN"); snprintf(v.sub, 64, "Auf der NachtSchicht");
    snprintf(v.state, 40, "Nicht verbunden"); snprintf(v.line2, 64, "Konto fehlt: Menü, Embo Zero Studio oder N8-Client (CPS)"); v.level_db = -90;
    snprintf(v.toast, 96, "Willkommen! 2× OK: Menü > Konto eintragen"); frn_view_draw_hd(&v); dump("04_erster_start.ppm");
    /* 05..07 lists */
    base(&v); v.page = FrnPageHeard; v.sel = 0; snprintf(v.hint_left, 48, "2× OK: Menü · Zurück: Seite"); frn_view_draw_hd(&v); dump("05_gehoert.ppm");
    base(&v); v.page = FrnPageStations; v.sel = 2; snprintf(v.hint_left, 48, "2× OK: Menü · Zurück: Seite"); frn_view_draw_hd(&v); dump("06_im_raum.ppm");
    base(&v); v.page = FrnPageTexts; v.sel = 0; frn_view_draw_hd(&v); dump("07_nachrichten.ppm");
    base(&v); v.page = FrnPageInfo;
    const char* rows[][2] = {{"Station", "DO1ADN"}, {"Server", "frn.auf-der-nachtschicht.de:10024"}, {"Raum", "Nachtschicht"}, {"Zugang", "OK"}, {"Antwortzeit", "38 ms"},
                             {"Verbindungen", "1"}, {"Daten", "412 / 96 KB"}, {"IP-Adresse", "192.168.178.57"}};
    for(int i = 0; i < 8; i++) { snprintf(v.info[i][0], 40, "%s", rows[i][0]); snprintf(v.info[i][1], 40, "%s", rows[i][1]); }
    v.info_n = 8; frn_view_draw_hd(&v); dump("08_info.ppm");
    /* 09 confirm, 10 pin */
    base(&v); snprintf(v.badge, 4, "RX"); snprintf(v.big, 40, "Nachtschicht"); snprintf(v.state, 40, "BEREIT"); v.level_db = -90; v.confirm = true;
    snprintf(v.confirm_who, 40, "N8 Client (daniel-pc)"); frn_view_draw_hd(&v); dump("09_cps_erlauben.ppm");
    base(&v); snprintf(v.pin, 8, "482915"); frn_view_draw_hd(&v); dump("10_cps_pin.ppm");
    /* 11..13 gateway FRN <-> PMR446 */
    base(&v); snprintf(v.chips[0], 20, "Gateway"); snprintf(v.chips[1], 20, "PMR 7"); snprintf(v.chips[2], 20, "7 St."); v.chip_n = 3;
    snprintf(v.badge, 4, "RX"); v.state_kind = 0; snprintf(v.big, 40, "Nachtschicht"); snprintf(v.sub, 64, "Auf der NachtSchicht");
    snprintf(v.state, 40, "BEREIT"); snprintf(v.line2, 64, "PMR 7 · -118 dBm (Squelch -100)"); snprintf(v.last, 64, "Zuletzt DL2XYZ Anke"); snprintf(v.last_ago, 16, "vor 40 s");
    v.level_db = -90; frn_view_draw_hd(&v); dump("11_gateway_bereit.ppm");
    base(&v); snprintf(v.chips[0], 20, "Gateway"); snprintf(v.chips[1], 20, "PMR 7"); v.chip_n = 2;
    snprintf(v.badge, 4, "TX"); v.state_kind = 2; snprintf(v.big, 40, "PMR 7"); snprintf(v.sub, 64, "PMR nach FRN · Nachtschicht");
    snprintf(v.state, 40, "SPRICHT"); snprintf(v.timer, 12, "0:08"); snprintf(v.line2, 64, "2:52 übrig von 3:00"); snprintf(v.last, 64, "Zuletzt DL2XYZ Anke"); snprintf(v.last_ago, 16, "vor 1 min");
    v.level_db = -14; v.level_tx = true; frn_view_draw_hd(&v); dump("12_gateway_pmr_nach_frn.ppm");
    base(&v); snprintf(v.chips[0], 20, "Gateway"); snprintf(v.chips[1], 20, "PMR 7"); snprintf(v.chips[2], 20, "PC Only"); v.chip_n = 3;
    snprintf(v.badge, 4, "RX"); v.state_kind = 1; snprintf(v.big, 40, "DL2XYZ"); snprintf(v.sub, 64, "Anke · Bielefeld - Mitte");
    snprintf(v.state, 40, "Empfang"); snprintf(v.timer, 12, "0:11"); snprintf(v.line2, 64, "FRN nach PMR 7 · gesendet"); snprintf(v.last, 64, "Zuletzt DM5QRP Sabine"); snprintf(v.last_ago, 16, "vor 3 min");
    v.level_db = -10; frn_view_draw_hd(&v); dump("13_gateway_frn_nach_pmr.ppm");
    base(&v); v.page = FrnPageInfo; snprintf(v.chips[0], 20, "Gateway");
    const char* gr[][2] = {{"Station", "DB0EMB"}, {"Raum", "Nachtschicht"}, {"Gateway", "PMR 7, 446.08125 MHz"}, {"CTCSS", "88.5 Hz (erkannt)"},
                           {"PMR-Pegel", "-74 dBm, Squelch -100"}, {"Senden auf PMR", "an"}, {"Korrektur", "-800 Hz"}, {"IP-Adresse", "192.168.178.57"}};
    for(int i = 0; i < 8; i++) { snprintf(v.info[i][0], 40, "%s", gr[i][0]); snprintf(v.info[i][1], 40, "%s", gr[i][1]); }
    v.info_n = 8; frn_view_draw_hd(&v); dump("14_gateway_info.ppm");
    return 0;
}
