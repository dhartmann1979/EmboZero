#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Automatische Update-Pruefung der Firmware.
 *
 *  Sobald das WLAN (STA) zum ersten Mal nach dem Start verbunden ist, laedt der
 *  WiFi-Service einmal <FW_UPDATE_BASE_URL>/version.txt (HTTPS mit
 *  Zertifikatspruefung) und vergleicht mit der laufenden Firmware. Ist eine
 *  andere Version veroeffentlicht, blinkt die LED kurz und
 *  Einstellungen → „Update Firmware“ zeigt die neue Version; das eigentliche
 *  Update (Download, SHA-256-Pruefung, OTA in die zweite App-Partition) startet
 *  der Nutzer dort mit einem Klick.
 *
 *  Abschalten: Datei /ext/.no_update_check anlegen. */

/** Aus dem Service-Timer aufrufen (nicht blockierend). */
void wifi_update_check_poll(bool connected);

/** true, wenn eine andere Firmware-Version veroeffentlicht ist; kopiert sie nach out. */
bool wifi_update_check_available(char* out, size_t out_size);

/** True while the check task runs (other TLS jobs wait, internal RAM is scarce). */
bool wifi_update_check_busy(void);

#ifdef __cplusplus
}
#endif
