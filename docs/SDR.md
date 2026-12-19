# SDR – Empfänger für alle Funkmodule des T-Embed

App für den LilyGo T-Embed CC1101 (`sdcard/apps/SubGhz/sdr.fap`, Quelltext in `applications_user/sdr/`, früher
„RF Spektrum“). Aufgebaut wie ein kleines OpenWebRX+: Spektrum und Wasserfall für jedes Funkmodul, dazu Decoder, die
Meldungen mit Uhrzeit untereinander auflisten und auf die SD-Karte schreiben.

Start: *Apps → Sub-GHz → SDR*.

| Menüpunkt | Was es macht |
|---|---|
| Sub-GHz (CC1101), 2.4 GHz (nRF24), 2.4 GHz (ESP32-SDR), 2.4 GHz kombiniert, WLAN-Kanäle | Spektrum/Wasserfall, siehe unten |
| **POCSAG-Pager** | Funkrufe dekodieren (CC1101) |
| **Meshtastic (LoRa)** | Pakete eines Meshtastic-Knotens anzeigen |
| **MeshCore (LoRa)** | Pakete eines MeshCore-Knotens anzeigen |
| **DMR / dPMR (Sprache)** | DMR- und dPMR-Rufe dekodieren, Sprache über den N8-Vocoder (CC1101), Kanalliste |
| **BLE-Geräte (ESP32)** | passiver BLE-Scan mit Hersteller, Beacons, Sensoren, Trackern |
| **2,4 GHz Tastatur/Maus (nRF24)** | Funktastaturen, -mäuse und Presenter (Enhanced ShockBurst) finden |
| > rtl_433 Sensoren, > Wetterstationen, > wM-Bus Zähler, > Kfz-Funkschlüssel, > Sub-GHz Analyzer | startet die passende Decoder-App von der SD-Karte (SDR schließt sich, die App öffnet sich) |
| Einstellungen | alle Einstellungen aller Bildschirme an einem Ort (siehe *OK-Menü*) |
| Hilfe | Kurzanleitung auf dem Gerät |

> Noch nicht auf Hardware getestet. Die Decoder sind am PC mit erzeugten Signalen und Protokollrahmen geprüft
> (`applications_user/sdr/tests/run.sh`).

## Decoder

Der Decoder-Bildschirm zeichnet nativ in HD (320×170, Embo-Stil): oben Name und Frequenz, rechts der Zustand
(z. B. `1200 Bd` oder `Ruf TS2`), darunter ein Pegelstreifen (Empfangsstärke über die Zeit, neueste rechts) und die
Meldungen, neueste oben, die gewählte hervorgehoben. Bei DMR und dPMR stehen darüber **Infokarten** je Zeitschlitz:
Sprechgruppe bzw. Ziel, sprechende ID, Farbcode, Dauer oder „vor m:ss“, Bitfehlerrate, Notruf/verschlüsselt. Unten
stehen Empfangswerte (Syncs, EMB-/CCH-Quote, AFC-Korrektur) und der Tastenhinweis.

![DMR mit beiden Zeitschlitzen](rf_spectrum/hd/dec_dmr.png) ![dPMR](rf_spectrum/hd/dec_dpmr.png)
![POCSAG](rf_spectrum/hd/dec_pocsag.png) ![BLE-Geräte](rf_spectrum/hd/dec_ble.png)

| Eingabe | Wirkung |
|---|---|
| Drehen | durch die Meldungen blättern |
| Kurz drücken | **OK-Menü** mit den Einstellungen dieses Decoders |
| Lang drücken | ganze Meldung anzeigen (Drehen scrollt), nochmal drücken oder Zurück: Liste |
| Gedrückt halten + drehen | je nach Decoder: Frequenz bzw. neu verbinden |
| Zurück | Menü |

Jede Meldung wird außerdem in `apps_data/sdr/pocsag.csv`, `meshtastic.csv`, `meshcore.csv`, `dmr.csv`, `ble.csv` bzw. `nrf24.csv` angehängt
(Zeitstempel;Daten). Abschalten im OK-Menü unter *SD-Protokoll*.

### OK-Menü und Audio

In jedem Bildschirm (Spektrum, Scanner, jeder Decoder) öffnet kurzes Drücken die Einstellungen dieses Bildschirms;
Zurück übernimmt sie, der Empfang läuft mit den neuen Werten weiter. Alle Werte bleiben auf der SD-Karte
(`apps_data/sdr/sdr.conf`). Frequenzen lassen sich drehend im Raster verstellen oder mit OK als MHz eintippen.

| Bereich | Einstellungen |
|---|---|
| Audio | Lautstärke, Töne bei Treffern (Funkruf, Tracker, DMR-Ruf, Scanner) |
| Spektrum | Ansicht, Mittelung, Spitzen halten/abklingen, Pegelbereich, Wasserfall-Tempo, Markerschritt, CC1101-Band, **Mithören FM/AM** mit Squelch |
| Scanner | Bänder fürs Hopping |
| POCSAG | Frequenz, Kanal, Baudraten, nur-Ton-Rufe zeigen |
| DMR / dPMR | Frequenz, **Kanal (OK öffnet die Kanalliste)**, Betriebsart DMR/dPMR, Raster (6,25/12,5/25 kHz), Farbcode-Filter, Zeitschlitz-Filter, Sprache an/aus, Datenrufe zeigen |
| Meshtastic/MeshCore | Verbindung (WLAN/UART), Baudrate, IP-Adressen |

**Mithören:** Im Spektrum (CC1101) bleibt der Empfänger auf der Markerfrequenz, der Demodulator geht über den
Lautsprecher (FM begrenzt, AM als Hüllkurve). Squelch schaltet unter dem eingestellten Pegel stumm.


### POCSAG-Pager (CC1101)

- CC1101 im 2-FSK-Modus (Hub 4,8 kHz, Filter 58 kHz), demodulierte Daten asynchron an GDO0.
- 512, 1200 und 2400 Baud gleichzeitig; die Rate, die das Synchronwort findet, dekodiert. Polarität automatisch.
- BCH(31,21)-Fehlerkorrektur: bis zu 2 Bitfehler pro Codewort. Nicht reparierbare Codewörter werden als
  „[n Fehler]“ markiert (numerisch als `?`).
- Anzeige: `RIC`, Funktion A–D, Text oder Ziffern (Funktion D bzw. lesbarer Inhalt → Text), reine Töne als „Nur Ton“.
  Deutsche Umlaute des 7-Bit-Zeichensatzes ([ \ ] { | } ~) werden als Ae, Oe, Ue, ae, oe, ue, ss ausgegeben.
- Frequenzen (Links/Rechts): DAPNET 439,9875 MHz (Amateurfunk-Funkruf), e*Message 466,075 und 466,230 MHz.
  Gedrückt halten + drehen lang (Links/Rechts lang): ±12,5 kHz. Die zuletzt benutzte Frequenz bleibt gespeichert.
- 466 MHz liegt knapp über dem im CC1101-Datenblatt genannten Bereich (bis 464 MHz), aber im Bereich der Firmware
  (378–481 MHz). Die Empfindlichkeit kann dort geringer sein.

### Meshtastic und MeshCore (LoRa)

LoRa (Chirp-Spreizspektrum) kann weder der CC1101 noch der nRF24 empfangen – der T-Embed CC1101 hat kein LoRa-Funkteil.
Die SDR-App liest deshalb einen vorhandenen LoRa-Knoten über dessen Client-Schnittstelle aus, wie es auch die
Handy-Apps tun:

| Verbindung | Meshtastic | MeshCore |
|---|---|---|
| **WLAN** (Standard) | TCP-Port 4403 des Knotens (Knoten mit WLAN, z. B. Heltec V3, T-Beam) | Firmware „Companion Radio (WiFi)“, TCP-Port 5000 |
| **UART** (GPIO43 TX / GPIO44 RX) | Serial-Modul im Modus PROTO | Firmware „Companion Radio (USB/Serial)“ |

- WLAN: Der T-Embed muss vorher über das WLAN-Menü der Firmware verbunden sein. Die IP-Adresse des Knotens unter
  *Einstellungen → Meshtastic-IP* bzw. *MeshCore-IP* eintragen (optional mit `:Port`).
- UART: Nur mit dem Firmware-Profil „externer UART“. Im normalen T-Embed-Build sind GPIO43/44 die Steuerleitungen des
  nRF24; die App meldet dann „Kein UART-Anschluss“. Baudrate unter *Einstellungen → UART-Baud* (Standard 115200).
- Meshtastic: Nach dem Verbinden lädt die App die Knotenliste (Kurznamen statt Nummern) und zeigt dann jedes Paket:
  Textnachrichten, Positionen, Knoten-Infos, Telemetrie (Akku, Spannung, Kanalauslastung, Temperatur, Luftfeuchte,
  Luftdruck), Wegpunkte, Traceroute u. a.; Pakete aus fremden Kanälen als „Verschlüsselt (Kanal-Hash)“. RSSI geht in
  den Pegelstreifen, Hops und SNR stehen hinter dem Text. Alle 60 s ein Heartbeat hält die Verbindung offen.
- MeshCore: Die App meldet sich als „T-Embed SDR“ an, zeigt Funkparameter des Knotens (z. B. 869,618 MHz, BW 62,5 kHz,
  SF8), holt die Kontakte und dann wartende Direkt- und Kanalnachrichten. Zusätzlich erscheint jedes empfangene
  Funkpaket roh: Typ (ADVERT, TXT, GRP_TXT, ACK, PATH …), Routing (Flood/Direkt), Hops, RSSI, SNR; bei Adverts Name,
  Rolle (Chat, Repeater, Raum, Sensor) und Position.
- Links/Rechts: sofort neu verbinden. Bricht die Verbindung ab, versucht es die App alle 5 s erneut.
- Die App sendet nichts über LoRa; sie liest nur mit.

### DMR (CC1101, N8-Vocoder)

- CC1101 im 4-FSK-Modus, 4800 Baud (9600 bit/s), Daten aus dem FIFO. Repeater/Hotspot (beide Zeitschlitze,
  CACH) und Direktbetrieb; die Symbolzuordnung des CC1101 wird an den Synchronwörtern erkannt und bestätigt.
- Dekodiert: Slot-Type (Golay), Voice-LC-Header und Terminator (BPTC 196,96 + RS 12,9), eingebettetes LC aus den
  Superframes (Late Entry), CSBK und Datenkopf. Anzeige: TG oder Privatruf, Quell-ID, Farbcode, Zeitschlitz,
  Dauer, Bitfehler; jeder Ruf ist eine Zeile, die sich laufend aktualisiert.
- **Sprache:** AMBE+2-Rahmen (3 pro Burst) gehen an den **N8schicht-Vocoder 2.0.0** (`components/n8vocoder`,
  GPL-3.0, aus N8Crosslink) und als 8 kHz → 44,1 kHz auf den Lautsprecher. Eigener Audio-Thread (16 KB Stack).
- Kanäle: siehe *Kanalliste* unten; Links/Rechts blättert durch die Liste, lang ±Raster.
- Verschlüsselte Rufe (Privacy-Bits) werden angezeigt, aber nicht hörbar gemacht.
- Simplex-Hotspots senden nur in einem Zeitschlitz; der andere ist Rauschen. Der Zeitschlitz wird deshalb aus dem
  Wechsel der Bursts bestimmt (nicht aus dem verrauschten CACH), das EMB wird mit dem QR(16,7)-Code geprüft und ein
  um 1–2 Symbole verrutschter Burst (der CC1101 synchronisiert nach jeder Pause neu) wird wiedergefunden.
- **AFC:** Solange ein Signal eingerastet ist, führt die App den Empfänger nach der Frequenzschätzung des CC1101
  nach (FSCTRL0, ±63 kHz). Der Quarz des CC1101 liegt bei 433 MHz oft 5–10 kHz daneben, mehr als der Abstand der
  DMR-Symbole (±648/±1944 Hz). Die Korrektur steht unten als „AFC ±x kHz“.
- **Rohdaten 30 s (SD)** im OK-Menü: schreibt die Rohdaten des Demodulators nach
  `apps_data/sdr/raw_dmr_<Hz>.bin` (bzw. `raw_dpmr_…`). Am PC wertet `applications_user/sdr/tests/replay.c` sie mit
  demselben Decoder aus (`tests/run.sh` baut ihn nach `/tmp/sdr_tests/replay`).

### dPMR (CC1101, N8-Vocoder)

- dPMR (ETSI TS 102 490/658) mit 2400 Baud 4-FSK im 6,25-kHz-Raster, z. B. **dPMR446**. Gleicher Bildschirm wie
  DMR; die Betriebsart kommt aus dem gewählten Kanal (freie Frequenzen: *Betriebsart* im OK-Menü).
- Erkennt Rahmen am Sync FS2 (bestätigt über die CRC7 der Steuerkanäle, Symbolzuordnung und gespiegeltes Spektrum
  automatisch), auch mitten in einem Ruf (Late Entry). Ende über FS4 oder Signalverlust.
- Anzeige: Ruf-ID (an …) und Absender-ID als 7-stellige dPMR-Nummer, Kanalcode (CC 0–63), Dauer, Sync-Fehlerrate,
  Notruf; „verschl.“ bei Sprachverschleierung (Version 3). Sprache: 8 AMBE+2-Rahmen je 160 ms an den N8-Vocoder.
- Hardware-Grenze: dPMR nutzt ±1050 Hz Hub (außen), die kleinste 4-FSK-Einstellung des CC1101 ist 1,59 kHz. Die
  äußeren Symbole liegen dadurch nahe an der Entscheidungsschwelle – wie gut das in der Praxis dekodiert, muss am
  Gerät geprüft werden.
- Aufbau aus DSD/DSD-FME (ISC-Lizenz) übernommen: Syncs, Verwürfler, Verschachtelung, Hamming(12,8), CRC7,
  Kanalcode-Tabelle, ID-Darstellung.

### Kanalliste (DMR / dPMR)

Im OK-Menü auf *Kanal* drücken öffnet die Liste; die Auswahl stellt Frequenz und Betriebsart ein.

| Gruppe | Kanäle |
|---|---|
| DMR Amateurfunk (70 cm) | S0 433,450 · Simplex 433,6125 · Hotspot 433,400 / 433,500 / 438,800 / 439,950 MHz |
| DMR446 (Tier I, anmeldefrei) | K1–K16: 446,00625 … 446,19375 MHz (12,5 kHz) |
| dPMR446 (anmeldefrei) | K1–K32: 446,003125 … 446,196875 MHz (6,25 kHz); die ursprünglichen 16 dPMR446-Kanäle sind K17–K32 |

### BLE-Geräte (ESP32)

- Passiver Scan über den Bluetooth-Teil des ESP32 (sendet nichts), eine Zeile je Gerät mit Pegel und Zähler.
- Erkennt: Apple (FindMy/AirTag, AirPods, Nearby), iBeacon, Microsoft, Samsung (SmartTag), Google (Fast Pair,
  Finder-Netz), Tile, Eddystone UID/URL/TLM, BTHome v2, Xiaomi MiBeacon, ATC/pvvx-Thermometer, Govee, Ruuvi,
  Exposure Notification, DULT-Tracker; Herstellername aus der Company-ID.
- Tracker-Ton (OK-Menü): piept, wenn ein neuer Tracker auftaucht.

### 2,4 GHz Tastatur/Maus (nRF24)

- nRF24L01+ im Lauschmodus (Goodspeed-Trick: 2-Byte-Adresse = Präambel, CRC aus, 2 Mbit/s), Kanäle 2–84.
  Jede Aufnahme wird nach einem Enhanced-ShockBurst-Paket mit gültiger CRC16 durchsucht. Nur Empfang.
- Erkennt Logitech Unifying (Prüfsumme), Microsoft-Funkmäuse/-tastaturen und sonstige ESB-Verbindungen.
  Anzeige: Adresse, Kanal, Paketzahl. Bei einem Treffer bleibt der Empfänger 1,5 s auf dem Kanal.

### Weitere Decoder (eigene Apps)

Für Sensoren und Fernbedienungen gibt es auf der SD-Karte bereits ausgereifte Decoder-Apps. Das SDR-Menü startet sie
direkt (die Firmware öffnet sie, sobald SDR geschlossen ist): **rtl_433** (über 200 Sensor-Protokolle),
**Wetterstationen**, **wM-Bus Zähler** (Wasser/Wärme/Strom, 868 MHz), **Kfz-Funkschlüssel** (ProtoPirate) und den
**Sub-GHz Analyzer**. Fehlt eine App auf der Karte, meldet SDR das.

Für die Spektrum-Ansicht gibt es passende CC1101-Fenster: **LoRa 869,4–869,7** (Meshtastic 869,525 / MeshCore
869,618 MHz – zeigt LoRa-Aktivität als Energie, ohne Dekodierung), **POCSAG 466** und **DAPNET 439,99**.

## Spektrum

### Quellen

| Quelle | Bereich | Messung | Einheit |
|---|---|---|---|
| **Sub-GHz (CC1101)** | 300–348, 387–464, 779–928 MHz, Zoom-Fenster | RSSI-Sweep, 256 Punkte, Filter passend zur Schrittweite | dBm |
| **2.4 GHz (nRF24)** | 2400–2525 MHz, 1 MHz/Kanal | RPD-Bit (> ca. −64 dBm), 4 Durchläufe → Belegung | % |
| **2.4 GHz (ESP32-SDR)** | 2400–2484 MHz | Roh-I/Q des ESP32-S3-Empfängers, FFT | dBFS |
| **2.4 GHz kombiniert** | 2400–2484 MHz | ESP32-SDR-Spektrum plus nRF24-Belegung als Balken oben | dBFS / % |
| **WLAN-Kanäle (ESP32)** | Kanal 1–13 | passiver WLAN-Scan, jedes Netz als 20-MHz-Kanalform | dBm |

### Sub-GHz (CC1101)

![CC1101, Peak-Anzeige](rf_spectrum/cc1101_peak.png)

Fenster (Taste gedrückt halten und drehen wechselt): 433,92 ±1 MHz, 433,92 ±5 MHz, 387–464 MHz, 315 ±1 MHz,
300–348 MHz, 868,3 ±1 MHz, 868 ±5 MHz, LoRa 869,35–869,75 MHz, POCSAG 465,9–466,4 MHz, DAPNET 439,9–440,1 MHz,
915 ±4 MHz, 779–928 MHz. Die App kalibriert jeden der 256 Messpunkte einmal und
stimmt danach nur noch um – wie der Sub-GHz-Spektrum-Worker der Firmware. Der HF-Umschalter des T-Embed wird pro
Fenster passend gesetzt. Frequenzen außerhalb der CC1101-Bänder bleiben leer.

### 2.4 GHz (nRF24)

![nRF24](rf_spectrum/nrf24_live.png)

Der nRF24 hat kein RSSI, nur das RPD-Bit („Signal über etwa −64 dBm“). Jeder Kanal wird pro Sweep viermal kurz
abgehört, angezeigt wird der Anteil der Treffer; der Wert steigt sofort und fällt langsam ab, damit kurze Pakete
sichtbar bleiben. Nur auf dem T-Embed (CE = GPIO43, CSN = GPIO44).

### 2.4 GHz (ESP32-SDR)

![ESP32-SDR, Spektrum über Wasserfall](rf_spectrum/sdr_split.png)
![ESP32-SDR, Wasserfall](rf_spectrum/sdr_waterfall.png)

Pro WLAN-Kanalmitte (2412, 2417 … 2472 MHz) nimmt die Firmware einen Burst von 4096 I/Q-Werten mit 40 MS/s auf.
Die App rechnet daraus vier Hann-gefensterte 1024-Punkt-FFTs (Auflösung 39 kHz) und mittelt sie. Jede Aufnahme liefert
±2,5 MHz um ihre Mitte; die Spalte direkt auf der Empfangsfrequenz (dort sitzt der Gleichanteil) übernimmt der
Nachbarkanal. So entsteht ein lückenloses Bild von 2400 bis 2484 MHz mit 1 MHz pro Pixel. Pro Pixel wird der
stärkste FFT-Wert gezeigt (Spitzenwert-Detektor), damit schmale Träger sichtbar bleiben.

- **Neustart beim ersten Aufruf:** Der Empfänger schreibt seine Messwerte in einen festen 64-KB-Speicherblock. Damit
  der Block im Alltag nicht fehlt, gibt die Firmware ihn beim normalen Start an den Arbeitsspeicher zurück. Beim ersten
  Aufruf fragt die App deshalb nach einem Neustart; danach funktioniert der SDR bis zum nächsten Neustart oder
  Ausschalten, und so lange fehlen 64 KB RAM.
- Für die Messung übernimmt die App das Funkmodul exklusiv: eine bestehende WLAN-Verbindung und Bluetooth werden
  pausiert und beim Verlassen der Quelle wiederhergestellt. Läuft gerade eine andere Funk-App (Beacon-Spam, Evil
  Portal), meldet die App „Funk belegt“.
- Die Verstärkung regelt der Empfänger selbst (AGC). Die Werte in dBFS beziehen sich auf den Vollausschlag des
  Wandlers; verschiedene Kanäle sind nur grob vergleichbar. Oben rechts steht der Bereich der AGC-Stufen (`G38-52`).
- Sendet ein starkes Signal dauerhaft direkt neben dem Gerät, kann der Wandler übersteuern (gilt laut ESP-SDR für
  alle ESP32-Chips).

### 2.4 GHz kombiniert

![SDR + nRF24](rf_spectrum/combined_live.png)

Das ESP32-SDR-Spektrum unten, die nRF24-Belegung als hängende Balken oben (max. 8 Pixel). Oben rechts steht die
nRF24-Belegung an der Markerposition. Beide Empfänger laufen abwechselnd. Fehlt das nRF24-Modul, zeigt die App nur das
SDR-Bild („SDR (kein nRF24)“).

### WLAN-Kanäle (ESP32)

![WLAN-Kanäle](rf_spectrum/wifi_live.png)

Passiver Scan aller Kanäle (120 ms pro Kanal, keine Sendung), jedes gefundene Netz als 20-MHz-Kanal in seiner
Empfangsstärke. Oben rechts die Zahl der Netze. Eine Messung dauert etwa 2 Sekunden.

### Farbdisplay in voller Auflösung

Auf dem T-Embed zeichnet die App das Spektrum direkt in 320×170 Pixeln und in den Farben des App-Looks
(Sub-GHz-Orange): Kurve mit Farbverlauf, Spitzenwerte in Petrol, dB-Raster, Frequenzachse und ein
Farb-Wasserfall (Nachtblau → Petrol → Rost → Orange → Warmweiß). Der CC1101 misst dafür 256 statt 128 Punkte;
die anderen Quellen liefern weiter 128 Werte, die App verteilt sie weich auf 256 Spalten. Mit ausgeschaltetem
Menü-Look (Einstellungen → Sound & Display) oder auf Mono-Displays bleibt die 128×64-Ansicht.

![Split: Kurve über Farb-Wasserfall](rf_spectrum/hd/spec_split.png) ![Peak](rf_spectrum/hd/spec_peak.png)

## Protokoll-Scanner (CC1101)

Menü **Protokoll-Scanner**. Der CC1101 springt über 433,92 / 868,35 / 315 / 915 MHz (OOK 650 kHz) und
433,92 / 868,35 MHz (2-FSK), je 0,3 s, und bleibt bis zu 4 s auf einem Band, solange dort gesendet wird. Alles
Empfangene läuft durch sämtliche Decoder von Sub-GHz → Lesen (Princeton, CAME, Nice, KeeLoq, Star Line, …).

- **Liste:** Protokoll, Schlüssel/Daten, Frequenz, Modulation, Pegel, **Sicherheit** und Alter. Die Sicherheit sagt,
  wie oft derselbe Rahmen kam: 1× = 62 %, 2× = 86 %, ab 3× = 98 %. Feste Codes orange, Rolling Codes rot, Sonstige
  grün.
- **Unbekannt:** Bursts, die kein Decoder kennt, die aber klar zwei Pulsbreiten haben (kein Rauschen, Pegel über
  −74 dBm), erscheinen mit ihren Pulsbreiten (z. B. „PWM 380/1140 us“), höchstens 4 Einträge.
- **Details (Drücken):** alle Zeilen des Decoders und das Pulsbild des letzten Bursts. **Lang drücken** speichert
  ein bekanntes Signal als `subghz/Scan_<Protokoll>_<n>.sub` (zum Senden über Sub-GHz → Gespeichert).
- **Gedrückt halten + drehen:** Band fest wählen (jede der sechs Stufen) oder zurück auf Auto.

![Scanner-Liste](rf_spectrum/hd/scan_list.png) ![Details](rf_spectrum/hd/scan_detail.png)

## Bedienung (T-Embed)

| Eingabe | Wirkung |
|---|---|
| Drehen | Marker verschieben (2 Messpunkte) |
| Gedrückt halten + drehen | CC1101: Frequenzfenster wechseln; sonst Marker in 16er-Schritten |
| Kurz drücken | **OK-Menü** (Einstellungen des Spektrums, Mithören) |
| Lang drücken | Anzeige wechseln: **Live**, **Peak** (mit Spitzenwerten), **Wasserf.** (Wasserfall), **Split** (Spektrum über Wasserfall) |
| Zurück | zurück zur Quellenauswahl, dort beendet Zurück die App |

Unten links stehen Frequenz und Pegel am Marker, unten rechts die Anzeigeart. Der Wasserfall zeigt die letzten 44
Durchläufe, neueste oben; die Graustufen sind gerastert, Schwarz beginnt wenige dB über dem Grundrauschen.

![CC1101 im Split-Modus](rf_spectrum/cc1101_split.png)

## ESP-SDR (Quelle und Lizenz)

- Projekt: **ESP-SDR** von ESPARGOS (Florian Euchner und Mitwirkende), <https://github.com/ESPARGOS/esp-sdr>,
  Übersicht <https://espargos.net/espsdr/>. Lizenz **GPL-3.0**. Bericht dazu: CNX Software, 4. Oktober 2026.
- ESP-SDR nutzt einen nicht dokumentierten Debug-Pfad („dump engine“) des ESP32-Funkteils, der die Basisband-I/Q-Werte
  des Empfängers in einen SRAM-Block kopiert. Es unterstützt u. a. den ESP32-S3 (80/40/16 MS/s, Bursts bis 16 380
  Werte).
- Übernommen in `components/esp_sdr/` (mit Herkunftsvermerk): die Register der Dump-Engine (Steuerung `0x60033d5c`,
  Kanalauswahl `0x60033d90`), der SRAM-Owner `0x600c101c` mit dem Bit für den Block `0x3fcd0000`, die Taktbits für
  80/40/16 MS/s, die Markierungsprüfung gegen abgeschnittene Aufnahmen und das Format der 32-Bit-Wörter. Aus der
  Dokumentation: Das I/Q-Signal ist spektral gespiegelt (RF über der Empfangsfrequenz liegt bei negativen
  Frequenzen), die App konjugiert deshalb.
- Anders als ESP-SDR: Abgestimmt wird über die normale WLAN-Kanalwahl (nur Kanalmitten 2412–2472 MHz, kein Tuning
  von 1,85–2,5 GHz), keine Eingriffe in die PHY-Bibliothek, keine feste Verstärkung, keine kontinuierliche Aufnahme.
  Die FFT läuft in der App statt in der Firmware. Der Speicherblock wird nur nach einem Neustart auf Wunsch reserviert.
- Der Port selbst basiert auf der Flipper-Zero-Firmware (GPL-3.0); die Lizenzen sind verträglich.

## Für Entwickler

Aufbau von `applications_user/sdr/`: `sdr_app.c` (Menü, Einstellungen, Start anderer Apps), `rf_spectrum.c` +
`src_*.c` (Spektrum), `decoder_view.c` (Decoder-Bildschirm), `pocsag.c` (Decoder, ohne Furi-Abhängigkeiten) +
`rx_pocsag.c` (CC1101), `mesh_proto.c` (Meshtastic-/MeshCore-Protokoll, ohne Furi) + `mesh_link.c` (TCP/UART) +
`rx_mesh.c`, `dmr.c` (DMR-Kern, ohne Furi) + `dpmr.c` (dPMR-Kern) + `rx_dmr.c` (CC1101 4-FSK, Kanalliste) + `sdr_audio.c`
(Audio-Thread, N8-Vocoder), `ble_proto.c` + `rx_ble.c` (BLE), `esb.c` + `rx_nrf24.c` (nRF24), `sdr_settings.c`, `spectrum_hd.c` (HD-Zeichnung Spektrum), `scanner.c` (Protokoll-Scanner: Funk, Decoder) +
`scanner_hd.c` (Zeichnung). Host-Tests: `bash applications_user/sdr/tests/run.sh`; HD-Bilder am PC:
`applications_user/sdr/tests/hd_preview/run.sh`. Gezeichnet wird über `components/gui/hd_canvas/hdc_app.h`
(siehe docs/APP_LOOK.md); sdr.fap braucht deshalb eine Firmware mit diesen Symbolen. Für den Start anderer Apps exportiert die Firmware
neu `loader_enqueue_launch` – sdr.fap braucht deshalb eine Firmware ab dieser Version.

Firmware-API (`components/esp_sdr/esp_sdr.h`, für Apps exportiert): `esp_sdr_get_state`,
`esp_sdr_arm_for_next_boot`, `esp_sdr_start`, `esp_sdr_tune`, `esp_sdr_rate_hz`, `esp_sdr_capture`, `esp_sdr_stop`;
dazu neu exportiert `power_reboot`. Auf anderen Chips als dem ESP32-S3 meldet die API `EspSdrStateUnsupported`.
Den Speicherblock merkt sich die Firmware über eine Markierung im RTC-Speicher, die nur einen Software-Neustart
übersteht; der Konstruktor gibt den Block bei jedem anderen Start mit `heap_caps_add_region()` frei.

## Auf Hardware noch zu prüfen

- DMR: mit Rohdaten eines echten Hotspots/Repeaters prüfen (siehe *Rohdaten*); Lock auf einen echten Repeater/Hotspot (Symbolzuordnung des CC1101, Hub-Einstellung), Sprachqualität und
  ob der Vocoder in Echtzeit mitkommt (3 Rahmen je 60 ms).
- Mithören FM/AM: Pegel, Squelch, Rauschen.
- dPMR446 mit einem echten Funkgerät (Hub ±1050 Hz gegen die 1,59-kHz-Einstellung des CC1101).
- BLE-Scan neben WLAN, nRF24-Lauschmodus mit einer Logitech-/Microsoft-Maus.

- Protokoll-Scanner: Erkennung echter Fernbedienungen, Hopping-Takt, Unbekannt-Filter gegen Rauschen,
  Speichern als .sub; HD-Spektrum: Bildrate bei 256 Punkten.

- POCSAG: Empfang auf 439,9875 MHz (DAPNET-Sender in der Nähe) und 466,075 MHz; Polarität und Baudrate werden
  automatisch erkannt.
- Meshtastic über WLAN (Port 4403) und MeshCore WiFi-Companion (Port 5000).

- ESP32-SDR: kommt die Aufnahme mit dem normalen WLAN-Empfangspfad zustande? Falls nicht, schaltet die Firmware
  beim ersten Timeout Empfänger und Wandlertakt über die ROM-Funktionen ein (wie ESP-SDR) und versucht es noch einmal.
  Erscheint „Messung fehlgeschlagen“, bitte das Protokoll (`EspSdr`) schicken.
- Lage der Frequenzen (z. B. WLAN-Router auf Kanal 6 → Buckel um 2437 MHz), Pegel der AGC.
- CC1101-Fenster und nRF24 gegen die eingebauten Analyzer der Firmware vergleichen.
- Quellen der Protokolldetails: meshtastic/protobufs (mesh.proto, portnums.proto, telemetry.proto),
  meshcore-dev/MeshCore (examples/companion_radio/MyMesh.cpp, src/Packet.h, AdvertDataHelpers).
