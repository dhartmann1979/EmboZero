# T-Embed Flipper Zero Studio

![T-Embed Flipper Zero Studio](../docs/brand/studio/banner-1280.png)

**[Schnellstart](docs/ANLEITUNG.md) · [Handbuch](docs/HANDBUCH.md)**

Desktop-App für den Flipper-Zero-ESP32-Port auf dem **LilyGo T-Embed CC1101** – für Windows, macOS und Linux,
gebaut mit Flutter im Die-N8schicht-Design (Farbprofil „T-Embed“ in Bernstein, weitere Profile wählbar).

![Gerät](docs/screenshots/geraet.png)

## Was sie kann

| Seite | Funktion |
|---|---|
| **Gerät** | Live-Bild des Displays, Steuerkreuz (auch per Tastatur, Umschalt = langer Druck), Bildschirmfoto, Geräte- und Akkuwerte, Uhrzeit setzen, Neustart |
| **Dateien** | Explorer für SD-Karte (`/ext`) und internen Speicher (`/int`): hoch-/herunterladen (auch ganze Ordner), umbenennen, löschen, neuer Ordner, `.fap` direkt starten |
| **Apps** | Katalog aus der `sdcard.zip` des Releases gegen die installierten Apps: *nicht installiert / installiert / Update verfügbar / nur auf dem Gerät*, mit Symbol, Kategorie und API-Version. Installieren, alle aktualisieren, entfernen, starten, eigene `.fap` mit Kategorie installieren |
| **SD-Karte** | SD-Inhalt aus Release, ZIP oder Ordner mit der Karte abgleichen – wie das WLAN-Update des Geräts über `files.txt` (eigene Änderungen bleiben) oder per MD5, nur Fehlendes/Geändertes übertragen, beim Verbinden auch automatisch; ganze Karte sichern |
| **Firmware** | Installierte Version gegen die Releases, Release-Notizen, **OTA-Update** über die SD-Karte, **Komplett flashen** (Bootloader + Partitionen + Firmware) über den ROM-Download-Modus – ohne esptool oder Python |
| **Flasher** | Ein-Klick-Umstieg auf die neueste Fork-Firmware per USB (Bootloader + Partitionen + Firmware), erkennt den Download-Modus selbst, zeigt ob das WLAN-Update schon aus dem Fork kommt |
| **Einstellungen** | Firmware-Quelle (eigener Fork, Upstream auf GitHub, Upstream-Server, eigene URL oder lokaler Build-Ordner), Vorabversionen, **automatische Updates** (App-Selbstupdate, Firmware-Hinweis, SD/Apps aktuell halten), automatisch verbinden, Aussehen, Protokoll |

**Selbstupdate:** Ist in den Releases eine neuere App (`T-Embed-Flipper-Zero-Studio-version.txt`), zeigt die App oben *Jetzt
aktualisieren*: Paket laden, SHA-256 prüfen, Programmdateien ersetzen, neu starten (`lib/core/self_update.dart`).

Die App verbindet sich selbst: Sie weckt über die USB-Konsole die Flipper-Schnittstelle des Ports auf
(`qflipper`) und spricht dann das Flipper-Protobuf-RPC. Für das Komplett-Flashen schickt sie das Gerät in den
Download-Modus; klappt das nicht, BOOT-Taste halten und einstecken.

## Firmware-Releases

Der Workflow `.github/workflows/release.yml` baut bei jedem Tag `v*` (oder manuell) Firmware, `sdcard.zip` und die
App für alle drei Systeme und legt alles in ein GitHub-Release. Die App lädt von dort (Prüfsummen werden geprüft,
Downloads zwischengespeichert).

```bash
git tag v2.0.0-dh1 && git push origin v2.0.0-dh1
```

## Installation

- **Windows:** `T-Embed-Flipper-Zero-Studio-windows-x86_64.zip` entpacken, `port_studio.exe` starten.
- **macOS:** `T-Embed-Flipper-Zero-Studio-macos.zip` entpacken, „T-Embed Flipper Zero Studio“ in *Programme* ziehen. Beim ersten Start
  Rechtsklick → *Öffnen* (nicht signiert).
- **Linux:** `T-Embed-Flipper-Zero-Studio-linux-x86_64.tar.gz` entpacken und `./install.sh` ausführen. Das legt Startmenü-Eintrag,
  Symbole in allen Größen (hicolor, scalable, symbolic – GNOME, KDE Plasma, XFCE, Cinnamon, MATE, LXQt) und die
  AppStream-Beschreibung an. `sudo ./install.sh` installiert systemweit und richtet die udev-Regel für den
  USB-Zugriff ein; ohne sudo den Benutzer in die Gruppe `dialout` aufnehmen.

## Entwicklung

```bash
cd studio
flutter pub get
flutter run -d linux            # bzw. windows / macos
flutter analyze && flutter test
```

- Flutter **3.50.1** (wie der N8 Client).
- Die Tests laufen gegen den Emulator aus `tools/portstudio` (Python mit `protobuf` und `pyserial`;
  `PORTSTUDIO_PYTHON` zeigt bei Bedarf auf den Interpreter) und gegen einen simulierten ESP32-S3-ROM.
- Ohne Hardware testen: `python -m portstudio.emulator --root ./emu-sd` in `tools/portstudio` starten und in den
  Einstellungen als festen Anschluss `socket://127.0.0.1:7777` eintragen.
- Symbole neu erzeugen: `python3 tools/brand/embo_brand.py` im Repo-Wurzelverzeichnis (App-Symbol mit Embo,
  Banner, Favicons, Icon-Set), danach hier `tool/icons.sh` (braucht `rsvg-convert` und Pillow). Die SVGs betten Embo
  als PNG ein; in der App zeigt die Seitenleiste deshalb `assets/brand/studio-256.png`.
- Screenshots für Handbuch und Release: `SCREENSHOTS=1 flutter test test/screenshots_test.dart --update-goldens`
  (der Emulator zeigt im Live-Bild Embo).
- Protobuf-Klassen (`lib/proto`) stammen aus `tools/portstudio/proto/src` (flipperzero-protobuf 0.25):
  `protoc --dart_out=lib/proto -I ../tools/portstudio/proto/src ../tools/portstudio/proto/src/*.proto`

## Aufbau

```
lib/device/    USB-Seriell bzw. TCP, Aufwecken, RPC-Rahmen, Speicher/System/Apps/Bildschirm
lib/firmware/  Image-Prüfung, Partitionstabelle, ROM-Flasher (SLIP, zlib, MD5), Release-Quellen
lib/content/   SD-Inhalt (ZIP/Ordner), Abgleich, FAP-Metadaten und Symbole
lib/core/      AppController (Verbindung, Auftragswarteschlange, Releases), Einstellungen
lib/ui/        Seiten und N8-Bausteine
packaging/     Linux: .desktop, AppStream, Installer, udev-Regel, Symbole
```
