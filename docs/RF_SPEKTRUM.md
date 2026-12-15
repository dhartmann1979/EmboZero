# RF Spektrum – Spektrum-Analyzer für alle Funkmodule

App für den LilyGo T-Embed CC1101 (`sdcard/apps/Misc/rf_spectrum.fap`, Quelltext in
`applications_user/rf_spectrum/`). Sie zeigt das Spektrum und einen Wasserfall für jedes Funkmodul des Geräts und
bindet das Projekt **ESP-SDR** ein: Der ESP32-S3 nutzt seinen eigenen WLAN-Empfänger als 2,4-GHz-SDR, und CC1101
und nRF24 laufen als weitere Quellen im selben Analyzer.

Start: *Apps → Misc → RF Spektrum*, dann eine Quelle wählen.

> Die Bilder unten sind mit der echten Zeichenroutine der App am PC gerendert (simulierte Signale), keine Fotos vom
> Gerät. Die App ist noch nicht auf Hardware getestet.

## Quellen

| Quelle | Bereich | Messung | Einheit |
|---|---|---|---|
| **Sub-GHz (CC1101)** | 300–348, 387–464, 779–928 MHz, Zoom-Fenster | RSSI-Sweep, 128 Punkte, Filter passend zur Schrittweite | dBm |
| **2.4 GHz (nRF24)** | 2400–2525 MHz, 1 MHz/Kanal | RPD-Bit (> ca. −64 dBm), 4 Durchläufe → Belegung | % |
| **2.4 GHz (ESP32-SDR)** | 2400–2484 MHz | Roh-I/Q des ESP32-S3-Empfängers, FFT | dBFS |
| **2.4 GHz kombiniert** | 2400–2484 MHz | ESP32-SDR-Spektrum plus nRF24-Belegung als Balken oben | dBFS / % |
| **WLAN-Kanäle (ESP32)** | Kanal 1–13 | passiver WLAN-Scan, jedes Netz als 20-MHz-Kanalform | dBm |

### Sub-GHz (CC1101)

![CC1101, Peak-Anzeige](rf_spectrum/cc1101_peak.png)

Fenster (Taste gedrückt halten und drehen wechselt): 433,92 ±1 MHz, 433,92 ±5 MHz, 387–464 MHz, 315 ±1 MHz,
300–348 MHz, 868,3 ±1 MHz, 868 ±5 MHz, 915 ±4 MHz, 779–928 MHz. Die App kalibriert jeden der 128 Messpunkte einmal und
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

## Bedienung (T-Embed)

| Eingabe | Wirkung |
|---|---|
| Drehen | Marker verschieben (1 Pixel) |
| Gedrückt halten + drehen | CC1101: Frequenzfenster wechseln; sonst Marker in 8er-Schritten |
| Kurz drücken | Anzeige wechseln: **Live**, **Peak** (mit Spitzenwerten), **Wasserf.** (Wasserfall), **Split** (Spektrum über Wasserfall) |
| Zurück / lange drücken | zurück zur Quellenauswahl, dort beendet Zurück die App |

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

Firmware-API (`components/esp_sdr/esp_sdr.h`, für Apps exportiert): `esp_sdr_get_state`,
`esp_sdr_arm_for_next_boot`, `esp_sdr_start`, `esp_sdr_tune`, `esp_sdr_rate_hz`, `esp_sdr_capture`, `esp_sdr_stop`;
dazu neu exportiert `power_reboot`. Auf anderen Chips als dem ESP32-S3 meldet die API `EspSdrStateUnsupported`.
Den Speicherblock merkt sich die Firmware über eine Markierung im RTC-Speicher, die nur einen Software-Neustart
übersteht; der Konstruktor gibt den Block bei jedem anderen Start mit `heap_caps_add_region()` frei.

## Auf Hardware noch zu prüfen

- ESP32-SDR: kommt die Aufnahme mit dem normalen WLAN-Empfangspfad zustande? Falls nicht, schaltet die Firmware
  beim ersten Timeout Empfänger und Wandlertakt über die ROM-Funktionen ein (wie ESP-SDR) und versucht es noch einmal.
  Erscheint „Messung fehlgeschlagen“, bitte das Protokoll (`EspSdr`) schicken.
- Lage der Frequenzen (z. B. WLAN-Router auf Kanal 6 → Buckel um 2437 MHz), Pegel der AGC.
- CC1101-Fenster und nRF24 gegen die eingebauten Analyzer der Firmware vergleichen.
