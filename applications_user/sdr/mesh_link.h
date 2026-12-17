/* Byte link to an external Meshtastic / MeshCore node, see mesh_link.c. */
#pragma once

#include "rf_spectrum.h"

typedef struct MeshLinkConn MeshLinkConn;

/* host: "a.b.c.d" or "a.b.c.d:port" (Wi-Fi). run: aborts a pending connect. */
MeshLinkConn* mesh_link_open(
    MeshLink type,
    const char* host,
    uint16_t default_port,
    uint32_t baud,
    volatile bool* run,
    char* err,
    size_t err_len);
/* >0 bytes, 0 timeout, -1 link lost. */
int mesh_link_read(MeshLinkConn* c, uint8_t* buf, size_t cap, uint32_t timeout_ms);
bool mesh_link_write(MeshLinkConn* c, const uint8_t* data, size_t len);
void mesh_link_close(MeshLinkConn* c);
