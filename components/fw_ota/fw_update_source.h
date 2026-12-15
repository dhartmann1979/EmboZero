#pragma once

/*
 * Bezugsquelle fuer das WLAN-Update (Firmware + SD-Karte).
 *
 * Der Release-Workflow des Forks (.github/workflows/release.yml) spiegelt jedes
 * GitHub-Release in den Branch "update" (ein einziger Commit, bei jedem Release
 * ersetzt). GitHub liefert ihn per HTTPS ueber raw.githubusercontent.com aus –
 * ohne Weiterleitung und ohne dass GitHub Pages eingeschaltet sein muss:
 *
 *   <BOARD_FW_OTA_URL>/latest/version.txt            Release-Version
 *   <BOARD_FW_OTA_URL>/latest/furi_esp32.bin         Firmware-Image (OTA)
 *   <BOARD_FW_OTA_URL>/latest/furi_esp32.bin.sha256  SHA-256 des Images
 *   <BOARD_FW_OTA_URL>/latest/files.txt              SD-Manifest (sha256 size pfad)
 *   <BOARD_FW_OTA_URL>/latest/<pfad>                 SD-Dateien inkl. Apps
 *
 * Das Board legt die Quelle mit BOARD_FW_OTA_URL in board_*.h fest. Der
 * T-Embed CC1101 zeigt auf den Fork dhartmann1979/FlipperZeroESP32Port – sonst
 * wuerde das WLAN-Update die Fork-Firmware durch die Upstream-Firmware ersetzen.
 * Boards, fuer die der Fork nichts veroeffentlicht, bleiben beim Upstream-Server.
 *
 * Alle Downloads laufen ueber HTTPS mit Zertifikatspruefung (ESP-IDF
 * Zertifikats-Bundle), das Firmware-Image wird zusaetzlich per SHA-256 geprueft.
 */

#include <board.h>

#ifndef BOARD_FW_OTA_URL
#define BOARD_FW_OTA_URL "https://sor3nt.github.io/release/" BOARD_ID
#endif

#define FW_UPDATE_BASE_URL BOARD_FW_OTA_URL "/latest"
