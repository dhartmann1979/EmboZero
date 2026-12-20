# Handbuch Embo Zero Studio

![Embo Zero Studio](../../docs/brand/n8/embostudio-logo.png)

Embo Zero Studio verwaltet die Firmware Embo Zero auf dem LilyGo T-Embed CC1101 über USB, WLAN oder Bluetooth:
Firmware, SD-Karte, Apps und Dateien, dazu ein Live-Bild des Displays. Es gibt die App für Windows, macOS, Linux und Android. Für den schnellen Einstieg siehe [Schnellstart](ANLEITUNG.md).

**Inhalt:** [Oberfläche](#oberfläche) · [Verbinden](#verbinden-usb-wlan-bluetooth) · [Android](#android) · [Gerät](#gerät) ·
[Statistik](#statistik) · [Embo](#embo) · [Anpassen](#anpassen-theme-wlan-frn) · [Dateien](#dateien) · [Apps](#apps) ·
[SD-Karte](#sd-karte) · [Firmware](#firmware) · [Einstellungen](#einstellungen) ·
[Automatische Updates](#automatische-updates) · [Releases](#releases-veröffentlichen) · [Fehlerhilfe](#fehlerhilfe)

## Oberfläche

Die App ist im Design der N8schicht gehalten (Farbprofil **N8 Night**: Nachthimmel, Glasflächen, Akzent in
Himmelblau, wie die Firmware ab 2.6) und dem T-Embed nachempfunden: dunkles Gehäuse und der LED-Ring des Drehrads
als Anzeige für Akku, SD-Karte und Fortschritt. Andere Farbprofile, darunter das frühere Bernstein „T-Embed“, gibt
es unter *Einstellungen*.

- **Seitenleiste** (breite Fenster): Logo (N8-Plakette mit Studio-Monitor und T-Embed), die neun Seiten, unten der Verbindungszustand mit *Verbinden* bzw.
  *Trennen*. Zahlen an den Seiten zeigen verfügbare App-Updates und eine neuere Firmware.
- **Untere Leiste** (schmale Fenster und Android): dieselben Seiten; *Verbinden/Trennen* sitzt oben rechts.
- **Statuszeile** oben: Seitentitel, Firmware, Board, freier SD-Speicher, Akku, das gewählte Release und der
  laufende Auftrag.
- **Update-Hinweis:** erscheint, wenn es eine neue Version der App (*Jetzt aktualisieren*, *Später*) oder eine
  neuere Firmware für das verbundene Gerät gibt (*Zur Firmware*).
- **Auftragsleiste** unten mit LED-Ring: bei längeren Aufgaben (Upload, Abgleich, Flashen) mit Fortschritt und
  *Abbrechen*. Aufträge laufen nacheinander – der T-Embed kann immer nur eine Sache zur Zeit.

## Verbinden: USB, WLAN, Bluetooth

*Verbinden* öffnet die Auswahl:

- **USB:** Kabel anstecken – die App findet den T-Embed von selbst, weckt die Flipper-Schnittstelle und verbindet
  sich (auch automatisch beim Anstecken).
- **WLAN:** Der T-Embed meldet sich im WLAN als „T-Embed …“ (mDNS-Dienst `_tembed-rpc._tcp`, Port 6574). Die App
  listet alle Geräte im selben Netz. Beim ersten Mal wird **gekoppelt**: Die App zeigt einen 6-stelligen Code, der
  T-Embed zeigt *App koppeln?* mit demselben Code – dort *Ja* drücken. Danach verbindet sich die App ohne Rückfrage
  und versucht es von selbst wieder, wenn kein USB-Gerät steckt. Ohne Kopplung kommt niemand im Netz an das Gerät.
  Abschalten am Gerät: Datei `/ext/.no_wifi_rpc` anlegen.
- **Bluetooth:** Lupe antippen, Gerät wählen. Genutzt wird der Flipper-kompatible Bluetooth-Dienst der Firmware
  (Android, Linux, macOS). Bluetooth und WLAN schließen sich am T-Embed aus. Über Bluetooth reicht die Bandbreite
  nicht für Live-Bild und SD-Abgleich, beides bleibt dort aus.

## Android

![Android](screenshots/android-geraet.png)

- **Installieren:** `Embo-Zero-Studio-android.apk` aus dem Release laden und öffnen (einmalig
  „Apps aus dieser Quelle installieren“ erlauben).
- **Update vor dem Verbinden:** Beim Start sieht die App zuerst nach einer neuen Version und installiert sie auf
  Wunsch (*Jetzt installieren*), erst danach verbindet sie sich mit dem T-Embed. *Später* überspringt das.
- **USB-C (OTG):** T-Embed per USB-C-Kabel anstecken und den USB-Zugriff erlauben. Die App spricht den T-Embed direkt
  an (auch Flashen und Reset in den Flash-Modus funktionieren). Alternativ WLAN oder Bluetooth.

## Gerät

![Gerät](screenshots/geraet.png)

- **Live-Bild:** Das Display erscheint groß und in Farbe (320×170, Schalter *Live*), daneben das **Drehrad**. Ab
  Firmware 2.8.0 kommt das Farbbild in Streifen von höchstens 64 KB; bis 2.7.0 war das ganze Bild (106 KB) zu groß
  für ein Protobuf-Feld, kam abgeschnitten an und die App blieb bei „Warte auf Bild …“. Mit Firmware 2.7.0 schaltet
  die App nach zwei Versuchen auf das klassische 128×64-Bild um. Das Drehrad bedienst
  du wie am Gerät: Mausrad oder Wischen = hoch/runter, Antippen = OK, lange drücken = langer Druck. Dazu *Links*,
  *Rechts* und *Zurück* (lange drücken = langes Zurück) sowie die Tastatur: Pfeile, Enter/Leertaste = OK,
  Esc/Rücktaste = Zurück, mit gehaltener Umschalttaste = langer Druck.
- **Zustand:** Akku und freier SD-Speicher als LED-Ringe.
- **Foto:** speichert das aktuelle Bild als PNG (vierfach vergrößert).
- **Gerät:** Firmware, Board, ob OTA-Updates möglich sind, API-Version, SD-Karte, Akku. *Alle Werte* zeigt sämtliche
  Angaben des Geräts. *Uhrzeit setzen* übernimmt die Uhrzeit des Rechners, *Neustart* startet den T-Embed neu.

## Statistik

![Statistik](screenshots/statistik.png)

Hardware-Werte des T-Embed live, einmal pro Sekunde, mit Verlauf der letzten fünf Minuten (ab Firmware 2.8.0):

- **Kacheln:** CPU-Last beider Kerne und Takt, freier interner RAM (mit Tiefstwert seit dem Start), freier PSRAM,
  Chip-Temperatur, Laufzeit und Anzahl Tasks, WLAN-Signal mit Netz und IP-Adresse.
- **Graphen:** CPU-Last je Kern, RAM und PSRAM belegt, Temperatur, Akku (mit Spannung) und WLAN-Signal. Mit der Maus
  über einen Graphen fahren (Android: wischen) zeigt Zeitpunkt und Werte.
- **Rechenzeit je Task:** die zehn Tasks mit der meisten Rechenzeit in der letzten Sekunde, Kern (blau 0, orange 1)
  und der kleinste freie Stack seit dem Start – so fallen hängende oder knappe Tasks sofort auf.
- **Abstürze** (ab 2.8.3): letzter Neustartgrund und die Liste aus `/ext/embo/crash.log`. Das Gerät schreibt
  nach jedem Absturz (Panic, Watchdog, Unterspannung) beim nächsten Start eine Zeile dorthin – bei einem Fehlerbericht
  bitte mitschicken.
- *Anhalten* friert die Anzeige ein, *Verlauf leeren* beginnt neu. Während Übertragungen pausiert die Messung.

## Embo

![Embo](screenshots/embo.png)

Eigene Abteilung für Embo, das Tamagotchi (ab Firmware 3.1.0). Das Studio fragt alle drei Sekunden nach:

- **Embo:** Bild und Stimmung, die drei Werte Futter, Laune und Energie, dazu die Knöpfe *Füttern*, *Streicheln*,
  *Spielen* und *Schlafen*/*Aufwecken*. Embo reagiert am Gerät genauso, als hättest du am Drehrad gedrückt.
- **Letzte 24 Stunden:** Verlauf der drei Werte im Viertelstundentakt (mit der Maus darüber fahren zeigt die Werte).
- **Kacheln:** aktueller Ort mit Aufenthaltsdauer, Zuhause, Anzahl Orte, letzter Scan.
- **Orte:** alle Orte mit Zeitanteil, Besuchen und einem Balken je Tagesstunde (wann Embo dort ist). Mit dem Stift
  umbenennen, mit dem Papierkorb vergessen.
- **Letzter Scan:** die Netze aus dem letzten Umschauen mit Signal und Kanal. *Jetzt umschauen* startet einen Scan
  (das WLAN schaltet sich dafür kurz ein).

Ältere Firmware zeigt hier nur einen Hinweis.

## Anpassen: Theme, WLAN, FRN

![Anpassen – Theme](screenshots/anpassen-theme.png)

- **Theme:** alle zwölf Farbprofile als Vorschau, eigene Feldfarbe als Hex-Wert oder per Farbpunkt, dazu
  Bildschirm-Skalierung, native HD-Menüs und feste HD-Statusleiste. *Aufs Gerät übertragen* startet am T-Embed die
  Theme-App mit diesen Werten, sie übernimmt und speichert sie sofort (ab Firmware 2.8.0). Läuft am Gerät gerade eine
  andere App, erst zum Hauptbildschirm zurück.

![Anpassen – WLAN](screenshots/anpassen-wlan.png)

- **WLAN:** die auf der SD-Karte gespeicherten Netze (`/ext/wifi/<Netz>.txt`). *Netz hinzufügen* legt ein Netz mit
  Passwort an, der Stift ändert das Passwort, der Papierkorb löscht. *Als Nächstes verbinden* merkt das Netz vor:
  beim nächsten Einschalten des WLANs am T-Embed verbindet es sich damit und behält es als Standardnetz
  (Datei `/ext/wifi/.connect`, ab 2.8.0).

![Anpassen – FRN](screenshots/anpassen-frn.png)

- **FRN:** Zugang (Rufzeichen, Name, E-Mail, Kennwort, Ort, Land, Band, Beschreibung), Server mit Ausweich-Server,
  Kanäle, Heimat- und Start-Kanal sowie Betrieb und Audio (QRV/QRL/QRT, Lautstärke, Mikrofon-Verstärkung,
  Sendezeit-Begrenzung, AGC, Töne, WLAN-CPS) der FRN-App. Gespeichert wird der Codeplug des N8-Clients
  (`/ext/apps_data/frn/codeplug.n8cp`): dieselbe Datei schreibt der N8-Client im CPS-Modus über WLAN, und *Als
  Datei sichern* / *Aus Datei laden* tauschen sie mit dem N8-Client am PC. Unbekannte Einträge bleiben erhalten.
  Danach in der FRN-App *Neu laden* wählen.

## Dateien

![Dateien](screenshots/dateien.png)

Explorer für **SD-Karte** (`/ext`) und **internen Speicher** (`/int`). Klick auf einen Ordner öffnet ihn, die
Pfadleiste und der Pfeil führen zurück.

- *Dateien hochladen* / *Ordner hochladen* in den aktuellen Ordner
- Menü ⋮ an jedem Eintrag: *Herunterladen* (Ordner samt Inhalt), *Umbenennen*, *Löschen*, bei `.fap`
  *Auf dem Gerät starten*
- Doppelklick auf eine Datei lädt sie herunter

## Apps

![Apps](screenshots/apps.png)

Vergleicht den **Katalog** (alle `.fap` aus der `sdcard.zip` des Releases) mit den Apps auf der SD-Karte
(`/ext/apps/<Kategorie>/`):

| Status | Bedeutung |
|---|---|
| nicht installiert | im Katalog, nicht auf der Karte |
| installiert | gleiche Datei wie im Katalog (Größe, nach ↻ auch MD5) |
| Update verfügbar | auf der Karte, aber anders als im Katalog |
| nur auf dem Gerät | selbst installiert, nicht im Katalog |

- **x aktualisieren** bringt alle veralteten Apps auf den neuen Stand.
- Download-Knopf an der Karte installiert eine App, inklusive ihrer Daten aus `apps_assets/<appid>/`.
- Menü ⋮: *Neu installieren*, *Auf dem Gerät starten*, *Entfernen*.
- *Eigene .fap installieren* fragt nach der Kategorie (Ordner unter `/ext/apps`).
- Suche, Statusfilter und Kategorie-Chips grenzen die Liste ein.
- *Katalog aus ZIP* nimmt eine beliebige `sdcard.zip` statt der aus dem Release.
- Eine App, die auf der Karte in einem anderen Ordner liegt, wird über ihre appid erkannt und dort aktualisiert,
  wo sie liegt – es entsteht keine zweite Kopie.
- Die Apps im Release werden bei jedem Release gegen die neue Firmware gebaut (passende API, siehe
  [Releases](#releases-veröffentlichen)).

**Neue App: RF Spektrum** (*Misc*) – Spektrum-Analyzer und Wasserfall für CC1101, nRF24 und den ESP32-Funkteil
(ESP32-SDR nach ESP-SDR). Bedienung und Hinweise: [docs/RF_SPEKTRUM.md](../../docs/RF_SPEKTRUM.md).

## SD-Karte

![SD-Karte](screenshots/sd-karte.png)

1. **SD-Inhalt** wählen: *Aus Release*, *ZIP wählen* oder *Ordner wählen* (z. B. der `sdcard`-Ordner des Repos).
   Eine ZIP mit einem Oberordner `sdcard/` wird automatisch richtig entpackt.
2. **Prüfen**: vergleicht Ordner für Ordner mit der Karte – genauso wie das WLAN-Update auf dem Gerät. Grundlage
   ist der Stand des letzten Abgleichs (`/ext/files.txt` und `/ext/version.txt`):
   - *neu*: fehlt auf der Karte
   - *geändert*: hat sich im Release seit dem letzten Abgleich geändert
   - Dateien, die das Release nicht geändert hat, bleiben unangetastet – auch wenn man sie auf der Karte selbst
     bearbeitet hat.
   Gibt es noch keinen Stand (erster Abgleich), zählt die Dateigröße. Mit *Jede Datei per MD5 vergleichen* wird
   jede Datei geprüft und auf der Karte veränderte Dateien werden auf den Release-Stand zurückgesetzt (gründlich,
   aber langsam).
3. **Dateien übertragen**: kopiert nur, was *neu* oder *geändert* ist. Es wird nie etwas gelöscht. Erst wenn alles
   angekommen ist, schreibt die App `files.txt` und `version.txt` – ein abgebrochener Abgleich wird beim nächsten Mal
   nachgeholt. *Stand der Karte* zeigt die Version des letzten vollständigen Abgleichs.

Mit *SD-Karte und Apps automatisch aktuell halten* (Einstellungen) läuft das beim Verbinden von selbst, sobald die
Firmware mindestens so neu ist wie das Release (neue Apps brauchen die passende Firmware).

**Sicherung:** *Ganze SD-Karte sichern* kopiert `/ext` komplett in einen Ordner `tembed-sd-<Datum>` auf dem Rechner.

### Embo-Animationen

Ab der Embo-Firmware zeigt der Leerlauf-Bildschirm den Waschbären **Embo** in Farbe statt des Delfins
([mehr dazu](../../docs/EMBO.md)). Die 28 Animationen liegen unter `/ext/embo/L*_Embo_*_320x170/` und kommen mit dem
SD-Abgleich aufs Gerät; `manifest.txt` wird dabei ersetzt. Welche Animation wann läuft (Tageszeit, Jahreszeit,
Feiertage, Geburtstag), steht in `/ext/embo/schedule.txt`; Bundesland und eigener Kalender in `/ext/embo/calendar.txt`.
Der alte Ordner `/ext/dolphin` wird beim ersten Start einmalig nach `/ext/embo` umgezogen; die alten
Delfin-Animationen werden dabei gelöscht, eigene Animationen bleiben erhalten.

![Embo](../../docs/brand/embo/gif/L1_Embo_Hello_320x170.gif)

## Firmware

![Firmware](screenshots/firmware.png)

- **Installiert:** Version und Board des Geräts; ein Hinweis zeigt, ob das gewählte Release neuer ist.
- **Releases:** Version wählen, Dateien und Notizen ansehen.
  - **Update installieren (OTA):** lädt `furi_esp32.bin` nach `/ext/update/`, der T-Embed prüft und installiert sie
    selbst und startet neu. Braucht das OTA-Partitionslayout (wird unter *Gerät* angezeigt).
  - **Komplett flashen:** schreibt `bootloader.bin` (0x0), `partition-table.bin` (0x8000) und `furi_esp32.bin`
    (erste App-Partition) über den ROM-Bootloader des ESP32-S3 und prüft alles per MD5. Die App schickt das Gerät
    dazu selbst in den Download-Modus. Die SD-Karte bleibt erhalten, Einstellungen im internen Speicher können
    zurückgesetzt werden.
- **Aus Dateien:** eigene Builds – eine `furi_esp32.bin` per OTA, oder einen Ordner (z. B. `build_t_embed` oder ein
  entpacktes `firmware-…zip`) komplett flashen.

## Einstellungen

![Einstellungen](screenshots/einstellungen.png)

- **Firmware-Quelle:**
  - *Embo Zero* – `dhartmann1979/EmboZero` (Standard, mit SD-Inhalt und Apps)
  - *Ursprung* – `Sor3nt/Flipper-Zero-ESP32-Port`, der ESP32-Port, auf dem Embo Zero aufbaut (ohne Embo)
  - *Eigene Quelle* – `besitzer/repo`, eine URL mit `version.txt` und den Dateien, oder ein lokaler Ordner
- *Vorabversionen anzeigen*, *App-Katalog automatisch laden*
- **Automatische Updates:** *App selbst aktualisieren*, *Auf neue Firmware hinweisen*, *SD-Karte und Apps
  automatisch aktuell halten* (alle ab Werk an), *Jetzt nach Updates sehen*
- **Verbindung:** automatisch verbinden, Gerät wecken, Live-Bild beim Verbinden; *Fester Anschluss* nur wenn die
  Suche nicht klappt (z. B. `/dev/ttyACM1`, `COM5`) oder für den Emulator (`socket://127.0.0.1:7777`). Darunter die
  gefundenen Anschlüsse: *Flipper-RPC* (Schnittstelle der Firmware) und *Konsole/Download* (USB des ESP32-S3).
- **Aussehen:** Farbprofil (Standard *T-Embed*), Schrift, Größe, Glas-Effekte
- **Protokoll:** alle Meldungen der Sitzung, zum Kopieren bei Fehlern

Downloads werden mit ihrer SHA-256-Prüfsumme aus dem Release geprüft und zwischengespeichert.

## Flasher

![Flasher](screenshots/flasher.png)

Die Seite **Flasher** bringt den T-Embed per USB auf die neueste Firmware von Embo Zero – ohne esptool, Python oder
Web-Flasher. Sie ist der Umstiegsweg für Geräte mit der Firmware des Ursprungsprojekts oder einem Embo-Zero-Stand vor 2.0.0-dh3 und die
Rettung nach einem fehlgeschlagenen Update.

- Oben steht, was am USB hängt: *Verbunden* (mit Firmware-Version), *Gerät am USB erkannt* (Konsole oder
  Download-Modus) oder *Kein Gerät*. Die Liste aktualisiert sich alle 2 Sekunden selbst.
- **WLAN-Update** zeigt, ob die installierte Firmware Updates schon von Embo Zero holt. Firmware vor 2.0.0-dh3 fragt
  noch beim Ursprungsprojekt nach; das Menü zeigt dann ein Abzeichen und der Hinweis oben führt hierher.
- **<Version> flashen** schreibt Bootloader, Partitionstabelle und Firmware des neuesten Releases (wie *Firmware →
  Komplett flashen*). Die App schickt ein verbundenes Gerät selbst in den Download-Modus. Reagiert es nicht:
  **BOOT halten, USB einstecken, loslassen** – dann erscheint *Gerät am USB erkannt*.
- Nach dem Neustart verbindet sich die App wieder und gleicht die SD-Karte ab.
- **Reset in den Flash-Modus** schaltet den T-Embed ohne BOOT-Taste in den Download-Modus: ein verbundenes Gerät per
  Neustart-Befehl, sonst über die USB-Konsole mit der Reset-Sequenz von esptool (DTR/RTS). Die App wartet, bis der
  ROM-Bootloader antwortet, und verbindet sich solange nicht automatisch. **Normal starten** verlässt den
  Flash-Modus wieder ohne zu flashen.

## Automatische Updates

Alles kommt aus den GitHub-Releases von Embo Zero
([Releases](https://github.com/dhartmann1979/EmboZero/releases)).

| Was | Wie | Wann |
|---|---|---|
| Embo Zero Studio | Hinweis *Jetzt aktualisieren*: lädt das Paket für das eigene System (`Embo-Zero-Studio-…`), prüft die SHA-256-Prüfsumme aus dem Release, ersetzt die Programmdateien und startet neu | beim Start und alle 6 Stunden |
| Firmware per USB | Hinweis beim Verbinden, *Firmware → Update installieren* (OTA über die SD-Karte) | beim Verbinden |
| SD-Karte und Apps per USB | Abgleich wie oben unter [SD-Karte](#sd-karte) | beim Verbinden |
| Firmware und SD per WLAN | am T-Embed: *Settings → Update Firmware* | Prüfung einmal pro Start nach dem WLAN-Connect |

**App-Update:** Linux ersetzt `port_studio`, `lib/` und `data/` im Installationsordner (Symbole und
Startmenü-Eintrag bleiben), Windows den Programmordner, macOS das Programm *Embo Zero Studio.app*. Fehlen die
Schreibrechte – etwa nach `sudo ./install.sh` in `/opt/port-studio` –, öffnet die App die Release-Seite; dann das
neue Paket wie beim ersten Mal installieren. *Später* blendet diese Version aus, bis eine neuere kommt.

**WLAN-Update auf dem Gerät:** Die Firmware lädt aus dem Update-Kanal von Embo Zero, den der Release-Workflow bei jedem
Release füllt (Branch `update`, abgerufen über
`https://raw.githubusercontent.com/dhartmann1979/EmboZero/update/t-embed/latest/`):
`version.txt`, `furi_esp32.bin`, `furi_esp32.bin.sha256`, `files.txt` und den entpackten SD-Inhalt.

- Ist das WLAN verbunden, sieht die Firmware einmal pro Start nach. Gibt es eine andere Version, blinkt die LED
  kurz und im Menü **Settings** steht statt *Update Firmware* **Update -> <Version>**.
- Ein Klick darauf startet das kombinierte Update: erst die Firmware (Download, SHA-256-Prüfung, Installation in die
  zweite App-Partition, Neustart), danach beim nächsten Aufruf die SD-Karte (nur geänderte Dateien).
- Alle Downloads laufen über HTTPS mit Prüfung des Server-Zertifikats. Ein abgebrochener oder beschädigter Download
  wird verworfen und nie installiert.
- Automatische Prüfung abschalten: leere Datei `/ext/.no_update_check` auf der SD-Karte anlegen.

## Releases veröffentlichen

Ein Tag `v<version>` auf `main` startet `.github/workflows/release.yml`:

```bash
git tag v2.0.0-dh1 && git push origin v2.0.0-dh1
```

Der Workflow setzt die Version in die Firmware, baut sie mit ESP-IDF 5.4.1, baut die SD-Apps aus
`applications_user/` gegen diese Firmware neu (`tools/rebuild_sd_apps.sh`, mit Symbolprüfung; schlägt eine App
fehl, bleibt die vorgebaute Datei und die Release-Notizen nennen sie), erzeugt `sdcard.zip`, `files.txt` und
`furi_esp32.bin.sha256`, baut die App für Linux, Windows und macOS (`Embo-Zero-Studio-version.txt` enthält ihre Version)
und legt alles in ein GitHub-Release. Zum Schluss füllt er den Update-Kanal (Branch `update`) für das WLAN-Update. Versionen mit Bindestrich
(`-dh1`, `-rc1`) werden als Vorabversion markiert. Alternativ unter *Actions → Release → Run workflow* mit Version.

## Fehlerhilfe

| Problem | Lösung |
|---|---|
| App schließt sich ohne Meldung | Behoben in App 0.4.1 (Lesen vom seriellen Port). Tritt es noch auf: beim nächsten Start nennt die App den Pfad zu `port_studio.log` (Linux `~/.local/share/de.dien8schicht.port_studio/`) – die Datei mitschicken |
| „Kein Gerät gefunden“ | Datenkabel prüfen; Linux: USB-Rechte (`sudo ./install.sh` oder Gruppe `dialout`); *Gerät wecken* einschalten |
| Verbindet nicht, Konsole gefunden | Firmware zu alt oder ohne Flipper-Schnittstelle → *Komplett flashen* |
| „Gerät beschäftigt (App offen?)“ | Auf dem T-Embed die laufende App beenden (Zurück) |
| OTA nicht möglich | Altes Partitionslayout → einmal *Komplett flashen* |
| Kein Download-Port beim Flashen | BOOT halten, USB einstecken, loslassen, erneut *Komplett flashen* |
| Releases laden nicht | Internetverbindung, GitHub-Limit (60 Abrufe/Stunde) – später erneut, oder lokale Quelle |
| macOS meldet „nicht verifiziert“ | Rechtsklick auf die App → *Öffnen* |
| Live-Bild bleibt bei „Warte auf Bild …“ | Behoben mit Firmware 2.8.0 (Farbbild in Streifen). Mit 2.7.0 zeigt die App nach etwa 12 s das klassische Mono-Bild. Sonst: Live-Schalter aus und wieder an, USB kurz trennen |
| Statistik: „liefert noch keine Hardware-Werte“ | Firmware älter als 2.8.0 → *Firmware → Update installieren* |
| Theme übertragen: „Am Gerät läuft gerade eine App“ | Am T-Embed zum Hauptbildschirm zurück, dann erneut *Aufs Gerät übertragen* |
| Linux: Verbindung bricht beim Einstecken ab | ModemManager greift sich den Port. `sudo ./install.sh` erneut ausführen (die udev-Regel schließt das Gerät jetzt aus) oder `sudo systemctl stop ModemManager` |
| App-Update: „Keine Schreibrechte …“ | Systemweit installiert (`/opt/port-studio`): neues Paket laden und `sudo ./install.sh` ausführen |
| SD-Abgleich startet nicht von selbst | Firmware ist älter als das Release – erst *Firmware → Update installieren*, beim nächsten Verbinden folgt die Karte |
| WLAN-Update: „checksum mismatch“ | Download beschädigt oder während eines Releases geladen – *Update Firmware* erneut starten |
| WLAN-Update schlägt mit Firmware vor 2.0.0-dh3 fehl | Diese Firmware fragt noch beim Ursprungsprojekt nach → einmal *Flasher → flashen*, danach kommen Updates von Embo Zero |
| WLAN-Update: „version.txt: HTTP 404“ | Update-Kanal leer oder falsches Board – Release-Lauf prüfen, per USB aktualisieren |
| WLAN-Update: „version.txt: ESP_ERR_…“ / „download: ESP_ERR_…“ | Keine Verbindung zu GitHub: WLAN ohne Internet, Captive Portal oder Zertifikat abgelehnt. Anderes WLAN probieren oder per USB (*Flasher*) |
| WLAN-Update: „download: connection lost“ / „incomplete“ | Verbindung abgerissen – erneut starten, näher an den Router |
| „Update failed“ mit „ota_begin/ota_write/image invalid: …“ | Flashen in die zweite App-Partition gescheitert – per USB *Flasher → flashen* |
| Meldung „Das Gerät ist vor dem letzten Start abgestürzt …“ | Die Firmware merkt sich den letzten Absturz (Art, Adresse, Task). Text aus dem Protokoll kopieren und melden – damit lässt sich die Ursache finden |

Weitere Hilfe: Protokoll in den Einstellungen kopieren und im Repository als Issue melden.
