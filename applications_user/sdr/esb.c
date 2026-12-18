/* ESB packet finder, see esb.h. */
#include "esb.h"

#include <stdio.h>
#include <string.h>

static uint16_t crc_bits(uint16_t crc, const uint8_t* data, size_t bits) {
    for(size_t i = 0; i < bits; i++) {
        const uint8_t bit = (data[i >> 3] >> (7 - (i & 7))) & 1;
        const uint8_t top = (uint8_t)((crc >> 15) & 1);
        crc = (uint16_t)(crc << 1);
        if(top ^ bit) crc ^= 0x1021;
    }
    return crc;
}

static uint8_t get_bit(const uint8_t* d, size_t i) {
    return (d[i >> 3] >> (7 - (i & 7))) & 1;
}

static uint32_t get_bits(const uint8_t* d, size_t pos, size_t n) {
    uint32_t v = 0;
    for(size_t i = 0; i < n; i++)
        v = (v << 1) | get_bit(d, pos + i);
    return v;
}

bool esb_find(const uint8_t* capture, size_t len, EsbPacket* out) {
    const size_t total = len * 8;
    uint8_t buf[48];
    /* the preamble match may leave 0..15 extra bits in front of the address */
    for(size_t off = 0; off < 16; off++) {
        if(off + (ESB_ADDR_LEN * 8 + 9 + 16) > total) break;
        const uint8_t plen = (uint8_t)get_bits(capture, off + ESB_ADDR_LEN * 8, 6);
        if(plen > ESB_MAX_PAYLOAD) continue;
        const size_t body = ESB_ADDR_LEN * 8 + 9 + (size_t)plen * 8;
        if(off + body + 16 > total) continue;
        /* copy the bits of address + PCF + payload, left aligned */
        memset(buf, 0, sizeof(buf));
        for(size_t i = 0; i < body; i++)
            if(get_bit(capture, off + i)) buf[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
        const uint16_t crc = crc_bits(0xFFFF, buf, body);
        const uint16_t given = (uint16_t)get_bits(capture, off + body, 16);
        if(crc != given) continue;
        /* all-zero / all-one captures pass trivially often: reject constant addresses */
        bool flat = true;
        for(int i = 1; i < ESB_ADDR_LEN; i++)
            if(buf[i] != buf[0]) flat = false;
        if(flat && (buf[0] == 0x00 || buf[0] == 0xFF || buf[0] == 0xAA || buf[0] == 0x55)) continue;
        memcpy(out->addr, buf, ESB_ADDR_LEN);
        out->len = plen;
        out->pid = (uint8_t)get_bits(buf, ESB_ADDR_LEN * 8 + 6, 2);
        out->no_ack = get_bit(buf, ESB_ADDR_LEN * 8 + 8) != 0;
        for(uint8_t i = 0; i < plen; i++)
            out->payload[i] = (uint8_t)get_bits(buf, ESB_ADDR_LEN * 8 + 9 + (size_t)i * 8, 8);
        return true;
    }
    return false;
}

static void put_bits(uint8_t* d, size_t* pos, uint32_t v, size_t n) {
    for(size_t i = 0; i < n; i++) {
        if((v >> (n - 1 - i)) & 1) d[*pos >> 3] |= (uint8_t)(0x80 >> (*pos & 7));
        (*pos)++;
    }
}

size_t esb_build(const EsbPacket* p, uint8_t* out, size_t cap) {
    memset(out, 0, cap);
    size_t pos = 0;
    for(int i = 0; i < ESB_ADDR_LEN; i++)
        put_bits(out, &pos, p->addr[i], 8);
    put_bits(out, &pos, p->len, 6);
    put_bits(out, &pos, p->pid, 2);
    put_bits(out, &pos, p->no_ack ? 1 : 0, 1);
    for(uint8_t i = 0; i < p->len; i++)
        put_bits(out, &pos, p->payload[i], 8);
    const uint16_t crc = crc_bits(0xFFFF, out, pos);
    put_bits(out, &pos, crc, 16);
    return (pos + 7) / 8;
}

const char* esb_classify(const EsbPacket* p, char* detail, size_t detail_len) {
    detail[0] = '\0';
    if(p->len == 0) {
        snprintf(detail, detail_len, "ACK");
        return "ESB";
    }
    /* Logitech Unifying: payload checksum (sum of all bytes == 0), frame type in byte 1 */
    uint8_t sum = 0;
    for(uint8_t i = 0; i < p->len; i++)
        sum = (uint8_t)(sum + p->payload[i]);
    if(p->len >= 5 && sum == 0) {
        const uint8_t t = p->payload[1];
        const char* what = "Paket";
        if(t == 0xC2) what = "Maus-Bewegung";
        if(t == 0xC1 || t == 0xD3) what = "Tastendruck (verschl.)";
        if(t == 0xC3) what = "Tastendruck (verschl.)";
        if(t == 0x40 || t == 0x4F) what = "Keep-Alive";
        if(t == 0x51 || t == 0x10 || t == 0x11) what = "HID++";
        if(t == 0x5F) what = "Pairing";
        snprintf(detail, detail_len, "%s, %u Bytes", what, p->len);
        return "Logitech Unifying";
    }
    /* Microsoft keyboards / mice: 0x08 (plain) or 0x0A (XOR with the address), device type 0x38/0x78 */
    if(p->len >= 16 && (p->payload[0] == 0x08 || p->payload[0] == 0x0A)) {
        uint8_t type = p->payload[1];
        if(p->payload[0] == 0x0A) type ^= p->addr[4];
        if(type == 0x38 || type == 0x78) {
            snprintf(
                detail,
                detail_len,
                "%s, %s",
                type == 0x78 ? "Tastatur" : "Maus",
                p->payload[0] == 0x0A ? "XOR-verschl." : "unverschl.");
            return "Microsoft";
        }
    }
    snprintf(detail, detail_len, "%u Bytes", p->len);
    return "ESB-Geraet";
}
