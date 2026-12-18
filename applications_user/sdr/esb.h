/* Enhanced ShockBurst (nRF24) packet finder for the promiscuous nRF24 receiver.
 *
 * The nRF24 listens with a 2-byte address that matches the preamble (0x00AA / 0x0055) and no CRC; every 32-byte
 * capture may then hold an ESB packet: address (5 bytes), packet control field (9 bits: length 6, PID 2, no-ack 1),
 * payload, CRC-16-CCITT over address + PCF + payload. esb_find tries all bit offsets and returns the packet whose
 * CRC fits. esb_classify names typical devices (Logitech Unifying, Microsoft keyboards/mice).
 *
 * Pure C, no Furi dependencies: also built by the host tests. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ESB_ADDR_LEN 5
#define ESB_MAX_PAYLOAD 32

typedef struct {
    uint8_t addr[ESB_ADDR_LEN];
    uint8_t len;
    uint8_t pid;
    bool no_ack;
    uint8_t payload[ESB_MAX_PAYLOAD];
} EsbPacket;

/* capture: raw bytes after the preamble match (32 from the nRF24). Returns true when a CRC-valid packet was found. */
bool esb_find(const uint8_t* capture, size_t len, EsbPacket* out);
/* Builds the on-air bits of a packet (for the tests). Returns bytes written. */
size_t esb_build(const EsbPacket* p, uint8_t* out, size_t cap);
/* "Logitech Unifying", "Microsoft" ...; detail: what the payload is (mouse move, keystroke ...). */
const char* esb_classify(const EsbPacket* p, char* detail, size_t detail_len);
