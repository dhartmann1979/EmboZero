/* FRN for Embo Zero: protocol client (one network thread, see frn_client.c). */
#pragma once
#include "frn.h"
#include "frn_port.h"

typedef struct {
    char host[64];
    uint16_t port;
    char backup_host[64];
    uint16_t backup_port;
    bool use_backup;
    char email[64];
    char password[64];
    char on[52]; /* "Callsign, Name" */
    char band[32];
    char description[48];
    char country[32];
    char city[48];
    char room[48];
    uint8_t status;
    bool gateway; /* log in as gateway (CL 1) instead of PC client (CL 2) */
} FrnLogin;

typedef struct {
    /* all called on the network thread */
    void (*voice)(void* ctx, const int16_t* pcm, size_t n); /* 1600 samples, 8 kHz */
    void (*rx_start)(void* ctx);
    void (*rx_end)(void* ctx);
    void (*tx_state)(void* ctx, FrnTx tx, const char* reason);
    void (*changed)(void* ctx);
    void (*notice)(void* ctx, const char* text);
    void* ctx;
} FrnCallbacks;

/** Everything the screen shows; read it between frn_client_lock()/unlock(). */
typedef struct {
    FrnState state;
    char detail[64];
    char access[12];
    char server_version[24];
    char own_id[24];
    char net_info[96];
    char host[64];
    uint16_t port;
    char room[48];

    FrnStation stations[FRN_MAX_STATIONS];
    uint8_t station_count;
    char rooms[FRN_MAX_ROOMS][40];
    uint8_t room_count;

    bool rx_active;
    int rx_index; /* 1-based talker index */
    uint32_t rx_start;
    int talker_from_list;
    FrnHeard heard[FRN_MAX_HEARD]; /* newest first */
    uint8_t heard_count;
    uint16_t rx_today;

    FrnTx tx;
    uint32_t tx_start;
    uint32_t tx_packets;
    uint32_t tx_total_ms;

    FrnText texts[FRN_MAX_TEXTS]; /* newest first */
    uint8_t text_count;
    uint8_t text_unread;

    uint32_t connected_at;
    uint32_t connects;
    float rtt_ms;
    uint32_t bytes_in;
    uint32_t bytes_out;
    uint32_t voice_packets;
    uint32_t resyncs;
} FrnModel;

typedef struct FrnClient FrnClient;

FrnClient* frn_client_alloc(const FrnCallbacks* cb);
void frn_client_free(FrnClient* c);

/** Connect and keep the connection (reconnects, alternates main/backup server). */
void frn_client_connect(FrnClient* c, const FrnLogin* login);
void frn_client_disconnect(FrnClient* c);
bool frn_client_wants_online(FrnClient* c);

void frn_client_lock(FrnClient* c);
void frn_client_unlock(FrnClient* c);
FrnModel* frn_client_model(FrnClient* c);

/** Ask for the floor (TX0). The server grants with packet type 1. */
void frn_client_tx_begin(FrnClient* c);
/** One encoded packet (325 bytes). Queued until the grant arrives. */
void frn_client_tx_packet(FrnClient* c, const uint8_t* pkt);
void frn_client_tx_end(FrnClient* c);

void frn_client_set_status(FrnClient* c, uint8_t status);
void frn_client_send_text(FrnClient* c, const char* text, const char* to_id);

/** Line for the station with 1-based index (NULL = unknown). Lock held by caller. */
const FrnStation* frn_client_station(FrnClient* c, int index);
