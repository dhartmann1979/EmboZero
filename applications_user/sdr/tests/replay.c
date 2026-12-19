/* Feeds a raw capture of the SDR app (OK menu > Rohdaten 30 s, apps_data/sdr/raw_<dmr|dpmr>_<hz>.bin: the CC1101
 * RX FIFO bytes as read) into the DMR or dPMR core and prints what it finds.
 *   cc -I.. -o replay replay.c ../dmr.c ../dpmr.c && ./replay raw_dmr_439950000.bin */
#include "../dmr.h"
#include "../dpmr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void dmr_ev(const DmrEvent* e, void* ctx) {
    (void)ctx;
    static const char* const n[] = {"start", "info", "end", "csbk", "data"};
    printf("%-5s TS%u CC%u %s %lu <- %lu frames %lu ber %u.%u%%\n", n[e->type], e->ts, e->cc, e->group ? "TG" : "PC",
           (unsigned long)e->dst, (unsigned long)e->src, (unsigned long)e->voice_frames, e->ber_permille / 10,
           e->ber_permille % 10);
}
static void dmr_voice(uint8_t ts, const uint8_t f[9], void* ctx) {
    (void)ts, (void)f, (void)ctx;
}
static void dpmr_ev(const DpmrEvent* e, void* ctx) {
    (void)ctx;
    static const char* const n[] = {"start", "info", "end"};
    char d[8] = "?", s[8] = "?";
    if(e->dst_valid) dpmr_id_string(e->dst, d);
    if(e->src_valid) dpmr_id_string(e->src, s);
    printf("%-5s CC%d an %s von %s frames %lu\n", n[e->type], e->cc, d, s, (unsigned long)e->voice_frames);
}
static void dpmr_voice(const uint8_t f[9], void* ctx) {
    (void)f, (void)ctx;
}

int main(int argc, char** argv) {
    if(argc < 2) {
        fprintf(stderr, "usage: %s raw_<dmr|dpmr>_<hz>.bin\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if(!f) return 1;
    static uint8_t buf[1 << 20];
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if(strstr(argv[1], "dpmr")) {
        static DpmrDecoder d;
        dpmr_init(&d, dpmr_ev, dpmr_voice, NULL);
        dpmr_feed_bytes(&d, buf, n);
        dpmr_signal_lost(&d);
        printf("%zu bytes: syncs %lu, CCH ok %lu bad %lu, mapping %d\n", n, (unsigned long)d.syncs,
               (unsigned long)d.cch_ok, (unsigned long)d.cch_bad, d.perm);
    } else {
        static DmrDecoder d;
        dmr_init(&d, dmr_ev, dmr_voice, NULL);
        dmr_feed_bytes(&d, buf, n);
        dmr_signal_lost(&d);
        printf("%zu bytes: syncs %lu, mapping %d (%s), LC ok %lu bad %lu, EMB ok %lu bad %lu, slips %lu\n", n,
               (unsigned long)d.syncs, d.perm, d.perm_confirmed ? "sicher" : "geraten", (unsigned long)d.lc_ok,
               (unsigned long)d.lc_bad, (unsigned long)d.emb_ok, (unsigned long)d.emb_bad, (unsigned long)d.slips);
    }
    return 0;
}
