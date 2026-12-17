#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** RPC über WLAN fuer T-Embed Flipper Zero Studio.
 *
 *  Sobald das Geraet im WLAN ist, lauscht es auf TCP-Port WIFI_RPC_PORT und meldet
 *  sich per mDNS als Dienst "_tembed-rpc._tcp" (die App findet es so automatisch).
 *
 *  Kopplung: Eine App muss beim ersten Mal am Geraet bestaetigt werden (Dialog mit
 *  6-stelligem Code, den auch die App anzeigt). Danach meldet sie sich mit einem
 *  geheimen Schluessel an (bis zu 8 gekoppelte Apps, im NVS gespeichert).
 *
 *  Protokoll (Zeilen mit \n, danach rohe RPC-Frames wie ueber USB):
 *    App:    "TEMBED1 <schluessel|PAIR> <app-name>"
 *    Geraet: "OK"                 → RPC-Sitzung laeuft
 *            "WAIT <code>"        → Kopplung, Nutzer bestaetigt am Geraet, dann
 *            "OK <schluessel>"    → Schluessel merken, RPC-Sitzung laeuft
 *            "DENIED" / "BUSY"    → Verbindung wird geschlossen
 *
 *  Abschalten: Datei /ext/.no_wifi_rpc anlegen. */

#define WIFI_RPC_PORT 6574

/** Startet den Hintergrund-Thread (einmal beim Booten, wartet selbst aufs WLAN). */
void wifi_rpc_server_start(void);

/** Alle gekoppelten Apps vergessen. */
void wifi_rpc_server_forget_all(void);

#ifdef __cplusplus
}
#endif
