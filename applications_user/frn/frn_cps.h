/* FRN for Embo Zero: N8 CPS programming service (same protocol as the N8-Client, lib/core/cps_service.dart). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRN_CPS_PORT 47800

typedef struct {
    /** Ask on the device; blocks until answered (false after about a minute). */
    bool (*confirm)(void* ctx, const char* who, bool remote);
    /** Show the PIN big on the display ("" hides it). */
    void (*show_pin)(void* ctx, const char* pin);
    /** Codeplug JSON (malloc'd). */
    char* (*read_codeplug)(void* ctx, bool with_password);
    /** Apply a codeplug; remote = over WLAN. *password_taken tells the caller's answer. */
    bool (*write_codeplug)(void* ctx, const char* json, bool remote, bool* password_taken, char* err, size_t err_len);
    bool (*undo)(void* ctx);
    /** Device description for /cps/info and the UDP answer (malloc'd JSON object). */
    char* (*info)(void* ctx);
    /** WLAN state (malloc'd JSON object, {"state":{...}} plus "nets" when scan). */
    char* (*wifi)(void* ctx, bool scan);
    void (*notice)(void* ctx, const char* text);
    void* ctx;
} FrnCpsCallbacks;

typedef struct FrnCps FrnCps;

/** Start listening on all interfaces (TCP 47800 + UDP search). NULL when the port is taken. */
FrnCps* frn_cps_start(const FrnCpsCallbacks* cb);
void frn_cps_stop(FrnCps* s);
bool frn_cps_session_open(FrnCps* s);

/** Random 32 bits (device: hardware RNG). */
uint32_t frn_random(void);
