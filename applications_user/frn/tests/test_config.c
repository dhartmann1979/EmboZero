/* Host test: codeplug load/save keeps unknown keys, CPS JSON without password, apply from JSON. */
#include "../frn.h"
#include "../frn_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    int fails = 0;
#define CHECK(x) do { if(!(x)) { printf("FAIL %s\n", #x); fails++; } } while(0)
    if(system("rm -rf /tmp/frn_host && mkdir -p /tmp/frn_host/ext/apps_data/frn")) {}
    const char* n8 = "{\"n8codeplug\":1,\"device\":{\"model\":\"YM258\"},\"homeApp\":false,\"settings\":{"
        "\"account\":{\"callsign\":\"DO1ADN\",\"opName\":\"Daniel\",\"email\":\"d@x.de\",\"city\":\"Minden\",\"country\":\"Germany\",\"band\":\"PC Only\",\"description\":\"N8\"},"
        "\"servers\":[{\"name\":\"N8\",\"host\":\"frn.example\",\"port\":10024,\"backupHost\":\"b.example\",\"backupPort\":10025,\"room\":\"Nachtschicht\"}],"
        "\"serverIndex\":0,\"channels\":[{\"name\":\"CH01\",\"server\":0,\"room\":\"Nachtschicht\",\"skip\":false},{\"name\":\"Plauder\",\"server\":0,\"room\":\"Plauderecke\",\"skip\":false}],"
        "\"homeChannel\":1,\"rxVolume\":0.5,\"txTimeoutSec\":120,\"aprsOn\":true,\"miniLayout\":{\"pages\":[1,2]}},\"password\":\"geheim\"}";
    frn_file_write(FRN_CODEPLUG, n8, strlen(n8));
    FrnConfig c;
    CHECK(frn_config_load(&c));
    CHECK(strcmp(c.callsign, "DO1ADN") == 0 && strcmp(c.password, "geheim") == 0);
    CHECK(c.channel_count == 2 && c.channel == 1 && strcmp(frn_config_room(&c), "Plauderecke") == 0);
    CHECK(c.servers[0].backup_port == 10025 && c.tx_timeout_sec == 120 && c.rx_volume > 0.49f && c.rx_volume < 0.51f);
    c.rx_volume = 0.8f; c.channel = 0;
    CHECK(frn_config_save(&c));
    char* back = frn_file_read(FRN_CODEPLUG, 100000);
    CHECK(back && strstr(back, "\"aprsOn\"") && strstr(back, "\"miniLayout\"") && strstr(back, "\"rxVolume\":\t0.8"));
    CHECK(back && strstr(back, "\"password\":\t\"geheim\""));
    free(back);
    char* wl = frn_config_to_json(&c, false, "{\"app\":\"Embo Zero FRN\"}");
    CHECK(wl && !strstr(wl, "geheim") && strstr(wl, "Embo Zero FRN") && strstr(wl, "\"aprsOn\":true"));
    free(wl);
    char err[80];
    FrnConfig d = c;
    const char* upd = "{\"n8codeplug\":1,\"settings\":{\"account\":{\"callsign\":\"DL1NEW\"},\"rxVolume\":0.3,\"newKey\":5},\"password\":\"neu\"}";
    CHECK(frn_config_from_json(&d, upd, false, err, sizeof(err)));
    CHECK(strcmp(d.callsign, "DL1NEW") == 0 && strcmp(d.password, "geheim") == 0 && d.channel_count == 2);
    CHECK(frn_config_from_json(&d, upd, true, err, sizeof(err)) && strcmp(d.password, "neu") == 0);
    CHECK(!frn_config_from_json(&d, "{\"x\":1}", true, err, sizeof(err)));
    CHECK(!frn_config_from_json(&d, "{\"n8codeplug\":2}", true, err, sizeof(err)));
    frn_config_save(&d);
    back = frn_file_read(FRN_CODEPLUG, 100000);
    CHECK(back && strstr(back, "\"newKey\"") && strstr(back, "\"emboChannel\""));
    free(back);
    /* gateway keys (N8 names) and device keys survive a round trip */
    const char* gwj = "{\"n8codeplug\":1,\"settings\":{\"opMode\":\"gateway\",\"gwFreq\":\"446.08125\",\"gwTone\":\"CTC\","
        "\"gwToneVal\":\"94.8\",\"gwTailMs\":800,\"gwRadioTimeoutSec\":120}}";
    FrnConfig g = d;
    CHECK(frn_config_from_json(&g, gwj, false, err, sizeof(err)));
    CHECK(g.op_mode == 1 && strcmp(g.gw_freq, "446.08125") == 0 && strcmp(g.gw_tone_val, "94.8") == 0);
    CHECK(g.gw_tail_ms == 800 && g.gw_radio_timeout_sec == 120 && !g.pmr_tx && g.pmr_squelch_dbm == -100);
    g.pmr_tx = true; g.pmr_afc_hz = -1200;
    frn_config_save(&g);
    FrnConfig h;
    CHECK(frn_config_load(&h) && h.op_mode == 1 && h.pmr_tx && h.pmr_afc_hz == -1200 && strcmp(h.gw_tone, "CTC") == 0);
    /* garbage file -> defaults */
    frn_file_write(FRN_CODEPLUG, "nonsense", 8);
    CHECK(!frn_config_load(&c) && c.server_count == 1 && strcmp(c.servers[0].host, "frn.auf-der-nachtschicht.de") == 0);
    frn_config_free();
    printf(fails ? "config: %d FAILED\n" : "config: ok\n", fails);
    return fails != 0;
}
