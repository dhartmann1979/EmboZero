/* Client protocols of Meshtastic and MeshCore nodes, decoded into readable
 * lines for the SDR app. Pure C (host tests in tests/test_mesh.c).
 *
 * Meshtastic: stream API (serial / TCP 4403). Frames 0x94 0xC3 len_hi len_lo
 *             + protobuf FromRadio / ToRadio (meshtastic/protobufs).
 * MeshCore:   companion protocol (serial / TCP 5000). Frames '>' len_lo
 *             len_hi + payload from the node, '<' ... to the node
 *             (meshcore-dev/MeshCore, examples/companion_radio). */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MESH_META_LEN 32
#define MESH_TEXT_LEN 168
#define MESH_NODES    64
#define MESH_FRAME    600
#define MESH_NO_RSSI  (-1000)

/* One decoded event: meta line, text, RSSI in dBm or MESH_NO_RSSI. */
typedef void (*MeshEmit)(void* ctx, const char* meta, const char* text, int rssi);
/* Short status for the header (e.g. "869.525 SF11", "12 Knoten"). */
typedef void (*MeshInfo)(void* ctx, const char* info);

typedef struct {
    uint32_t num;
    char short_name[8];
    char long_name[32];
} MtNode;

typedef struct {
    MeshEmit emit;
    MeshInfo info;
    void* ctx;
    /* framing */
    uint8_t frame[MESH_FRAME];
    uint16_t frame_len, frame_pos;
    uint8_t frame_state;
    /* state */
    uint32_t my_node;
    bool config_done;
    uint32_t packets, texts;
    MtNode nodes[MESH_NODES];
    uint8_t node_count;
    char clock[8]; /* set by the caller before feeding, "HH:MM" */
} MtState;

void mt_init(MtState* s, MeshEmit emit, MeshInfo info, void* ctx);
void mt_feed(MtState* s, const uint8_t* data, size_t len);
/* Frames to send. Return the frame length written to out (>= 40 bytes). */
size_t mt_build_want_config(uint8_t* out, uint32_t config_id);
size_t mt_build_heartbeat(uint8_t* out);
/* Exposed for the tests: one unframed FromRadio message. */
void mt_handle_from_radio(MtState* s, const uint8_t* data, size_t len);

typedef struct {
    uint8_t prefix[6];
    char name[32];
} McContact;

typedef struct {
    MeshEmit emit;
    MeshInfo info;
    void* ctx;
    uint8_t frame[MESH_FRAME];
    uint16_t frame_len, frame_pos;
    uint8_t frame_state;
    bool want_sync; /* the node has messages waiting */
    bool connected;
    uint32_t packets;
    McContact contacts[MESH_NODES];
    uint8_t contact_count;
    char clock[8];
} McState;

void mc_init(McState* s, MeshEmit emit, MeshInfo info, void* ctx);
void mc_feed(McState* s, const uint8_t* data, size_t len);
size_t mc_build_device_query(uint8_t* out);
size_t mc_build_app_start(uint8_t* out, const char* app_name);
size_t mc_build_get_contacts(uint8_t* out);
size_t mc_build_sync_next(uint8_t* out);
void mc_handle_frame(McState* s, const uint8_t* data, size_t len);

/* UTF-8 to the 7-bit font of the screen (umlauts as ae, oe, ...). */
void mesh_ascii(char* out, size_t cap, const uint8_t* in, size_t len);
