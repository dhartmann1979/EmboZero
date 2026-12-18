/* Host test of the ESB packet finder (nRF24 sniffer). */
#include "../esb.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    EsbPacket p = {.addr = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5}, .len = 10, .pid = 2, .no_ack = false};
    /* Logitech mouse move: checksum makes the byte sum zero */
    const uint8_t mouse[9] = {0x00, 0xC2, 0x00, 0x00, 0x01, 0x20, 0x00, 0x00, 0x00};
    memcpy(p.payload, mouse, 9);
    uint8_t sum = 0;
    for(int i = 0; i < 9; i++) sum = (uint8_t)(sum + mouse[i]);
    p.payload[9] = (uint8_t)(0x100 - sum);

    uint8_t air[48];
    const size_t n = esb_build(&p, air, sizeof(air));
    for(int shift = 0; shift < 16; shift++) {
        /* capture = noise bits, then the packet */
        uint8_t cap[40];
        memset(cap, 0, sizeof(cap));
        for(int i = 0; i < shift; i++)
            if(rand() & 1) cap[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
        for(size_t i = 0; i < n * 8; i++)
            if((air[i >> 3] >> (7 - (i & 7))) & 1) cap[(shift + i) >> 3] |= (uint8_t)(0x80 >> ((shift + i) & 7));
        EsbPacket got;
        assert(esb_find(cap, 32, &got));
        assert(!memcmp(got.addr, p.addr, 5) && got.len == 10 && got.pid == 2);
        assert(!memcmp(got.payload, p.payload, 10));
        char detail[48];
        const char* kind = esb_classify(&got, detail, sizeof(detail));
        assert(!strcmp(kind, "Logitech Unifying"));
        assert(strstr(detail, "Maus-Bewegung"));
        cap[12] ^= 0x10; /* one bit error: CRC must reject */
        assert(!esb_find(cap, 32, &got) || memcmp(got.payload, p.payload, 10));
    }
    /* noise only */
    int false_hits = 0;
    for(int k = 0; k < 2000; k++) {
        uint8_t cap[32];
        for(int i = 0; i < 32; i++) cap[i] = (uint8_t)rand();
        EsbPacket got;
        if(esb_find(cap, 32, &got)) false_hits++;
    }
    printf("esb: ok (%d false hits in 2000 noise captures)\n", false_hits);
    assert(false_hits < 5);
    return 0;
}
