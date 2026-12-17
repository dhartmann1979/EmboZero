# Schnellstart: T-Embed mit T-Embed Flipper Zero Studio

![T-Embed Flipper Zero](../../docs/brand/banner-1280.png)

In fünf Schritten vom Download bis zur laufenden Firmware mit Apps. Danach hält sich alles selbst aktuell
(Schritt 6).

Nach dem Flashen begrüßt dich auf dem T-Embed **Embo**, der Waschbär, der hier den Flipper-Delfin ersetzt:

![T-Embed mit Embo](../../docs/brand/embo/t-embed-embo-hallo.png)

## 1. App laden

Auf [GitHub → Releases](https://github.com/dhartmann1979/FlipperZeroESP32Port/releases) das neueste Release öffnen und
die Datei für das eigene System laden:

| System | Datei | Start |
|---|---|---|
| Windows | `T-Embed-Flipper-Zero-Studio-windows-x86_64.zip` | entpacken, `port_studio.exe` |
| macOS | `T-Embed-Flipper-Zero-Studio-macos.zip` | entpacken, nach *Programme* ziehen, beim ersten Mal Rechtsklick → *Öffnen* |
| Android | `T-Embed-Flipper-Zero-Studio-android.apk` | öffnen und installieren (Quelle einmal erlauben); T-Embed per USB-C, WLAN oder Bluetooth |
| Linux | `T-Embed-Flipper-Zero-Studio-linux-x86_64.tar.gz` | entpacken, `sudo ./install.sh`, dann „T-Embed Flipper Zero Studio“ im Startmenü |

Unter Linux richtet `sudo ./install.sh` auch die USB-Rechte ein. Ohne sudo: `./install.sh` und einmal
`sudo usermod -aG dialout $USER` (danach ab- und wieder anmelden).

## 2. T-Embed anschließen

USB-C-Kabel einstecken (ein Datenkabel, kein reines Ladekabel). Die App sucht das Gerät selbst, weckt die
Flipper-Schnittstelle auf und verbindet sich. Oben in der Statusleiste steht dann **Verbunden** mit Firmware-Version,
freiem SD-Speicher und Akkustand.

## 3. Firmware aktualisieren

Seite **Firmware**:

- **Update installieren** – der normale Weg. Die Firmware wird auf die SD-Karte geladen, der T-Embed installiert sie
  selbst und startet neu. Einstellungen und SD-Inhalt bleiben.
- **Komplett flashen** – für ein neues Gerät, eine andere Firmware oder wenn das Gerät „altes Layout“ meldet. Schreibt
  Bootloader, Partitionstabelle und Firmware. Klappt der automatische Wechsel in den Download-Modus nicht:
  **BOOT-Taste halten, USB einstecken, loslassen**, dann erneut *Komplett flashen*.

**Umstieg auf den Fork:** Läuft auf dem T-Embed noch Upstream-Firmware oder ein Stand vor 2.0.0-dh3, holt das
WLAN-Update am Gerät seine Dateien noch vom Original-Projekt. Dann einmal die Seite **Flasher** öffnen und auf
*<Version> flashen* klicken. Danach kommen alle Updates aus dem Fork – per App und per WLAN.

## 4. SD-Karte befüllen

Passiert beim Verbinden von selbst, sobald die Firmware zum Release passt (Einstellung *SD-Karte und Apps automatisch
aktuell halten*, ab Werk an). Von Hand: Seite **SD-Karte** → *Aus Release* → **Prüfen** → **Dateien übertragen**.
Es kommt nur dazu, was fehlt oder sich im Release geändert hat; eigene Dateien und eigene Änderungen bleiben
unangetastet. Vor dem ersten Abgleich lohnt sich *Ganze SD-Karte sichern*. Danach zeigt der Leerlauf-Bildschirm
den Waschbären Embo in Farbe ([Embo](../../docs/EMBO.md)).

## 5. Apps installieren

Seite **Apps**: Jede App zeigt ihren Stand. **Aktualisieren** bringt alle veralteten Apps auf den Stand des Releases,
der Download-Knopf an einer Karte installiert einzeln. Eigene `.fap`-Dateien über *Eigene .fap installieren*.

## 6. Automatisch aktuell bleiben

- **App:** Gibt es eine neue Version von T-Embed Flipper Zero Studio, erscheint oben ein Hinweis – **Jetzt aktualisieren**
  lädt sie, ersetzt die Programmdateien und startet neu.
- **Firmware:** Beim Verbinden meldet die App eine neuere Firmware (Hinweis oben, *Zur Firmware* → *Update
  installieren*).
- **SD-Karte und Apps:** gleichen sich beim Verbinden mit dem Release ab (siehe Schritt 4).
- **Ohne PC, direkt am T-Embed:** WLAN verbinden. Die Firmware sieht dann einmal pro Start selbst nach; ist etwas
  Neues da, blinkt die LED kurz und unter **Settings** steht **Update -> <Version>**. Ein Klick lädt Firmware und
  SD-Inhalt aus dem neuesten Release (über HTTPS, Firmware mit SHA-256-Prüfung) und installiert sie.

Mehr dazu im [Handbuch](HANDBUCH.md).
