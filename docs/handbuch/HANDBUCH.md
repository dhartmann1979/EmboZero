<!-- n8logo -->
<p align="center"><img src="../brand/n8/embozero-logo.png" alt="Embo Zero" width="340"></p>
<!-- /n8logo -->

# Embo Zero · Das Handbuch

![Embo Zero im N8schicht-Design](../brand/n8/banner.png)

> **Ausgabe 2.8.3 · Dezember 2026.** Embo Zero ist die Firmware für den LilyGo T-Embed CC1101: Sub-GHz, NFC, RFID,
> Infrarot, Bluetooth, WLAN und GPIO in einer HD-Oberfläche mit 320×170 Pixeln, mit Embo dem Waschbären und
> seit 2.6 im Design der N8schicht-Familie. Dieses Handbuch zeigt jeden Bildschirm und erklärt, was du dort tust.
> Für den schnellen Einstieg reicht die [Anleitung](ANLEITUNG.md). Die Begleit-App hat ein eigenes
> [Handbuch](../../studio/docs/HANDBUCH.md).

**Inhalt:** [Bedienung](#1-bedienung-drehrad-und-tasten) · [Startbildschirm](#2-der-startbildschirm-mit-embo) ·
[Statusleiste](#3-die-statusleiste) · [Hauptmenü](#4-das-hauptmenü) · [Listen und Einstellungen](#5-listen-und-einstellungen) ·
[Dialoge](#6-dialoge) · [Dateien](#7-dateien-auswählen) · [Eingaben](#8-eingaben-text-zahlen-datum) ·
[Apps](#9-apps-am-beispiel-sub-ghz) · [Theme](#10-theme-farben-und-darstellung) · [Symbole](#11-die-symbole) ·
[Fehlerhilfe](#12-fehlerhilfe) · [Herkunft](#herkunft-und-lizenz)

---

## 1. Bedienung: Drehrad und Tasten

Der T-Embed hat ein **Drehrad mit Druckfunktion** und eine **Seitentaste**. Damit erreichst du alle fünf
Richtungen des Flipper-Bedienkonzepts:

| Am Gerät | Taste | Wirkung |
|---|---|---|
| Drehrad drehen | ▲ / ▼ | in Listen hoch und runter |
| Drehrad **gedrückt halten und drehen** | ◀ / ▶ | Werte ‹ › ändern, Reiter wechseln, Embo öffnen |
| Drehrad kurz drücken | **OK** | öffnen, auswählen, bestätigen |
| Drehrad lang drücken | **Zurück** | eine Ebene zurück |
| Seitentaste | **Zurück** | eine Ebene zurück, Dialog abbrechen |

Der LED-Ring um das Drehrad zeigt Zustände: cyan beim Suchen nach Updates, grün bei Erfolg, rot bei Fehlern.

## 2. Der Startbildschirm mit Embo

<img src="../brand/embo/t-embed-embo-hallo.png" alt="Embo auf dem T-Embed" width="46%" align="right">

Nach dem Start begrüßt dich **Embo**, der Waschbär. Er hat Animationen für Tageszeit, Jahreszeit und Feiertage
und reagiert darauf, was du mit dem Gerät machst: Er liest NFC-Karten, lötet, hört Musik oder schläft nachts.

- **Drehrad drücken** öffnet das Hauptmenü.
- **Drehrad nach links drehen (▲)** öffnet das **Schnellmenü**, **nach rechts drehen (▼)** das Archiv.
- **◀** (Drehrad gedrückt halten und gegen den Uhrzeigersinn drehen) öffnet deine Apps.
- **Embos Pflege-Bildschirm** öffnest du am einfachsten über den Eintrag **Embo** im Hauptmenü (seit 2.8.3).
  Auf dem Startbildschirm geht es auch mit **▶** (gedrückt halten und im Uhrzeigersinn drehen). Embo stirbt
  nicht, er wird höchstens müde oder beleidigt.
- Die Animationen liegen auf der SD-Karte unter `/ext/embo`. Ohne Karte zeigt Embo eine eingebaute Auswahl.

<br clear="right">

### Das Schnellmenü (seit 2.7 in HD)

![Schnellmenü](bilder/15_schnellmenue.png)

Sechs Glas-Kacheln für das, was du oft brauchst: **Bluetooth** und **WiFi** (mit grünem *ON* oder grauem *OFF*),
**qFlipper** (Verbindung zum PC), **USB Storage** (SD-Karte als USB-Laufwerk am PC), **Web Files**
(Dateien im Browser) und **Mesh**. Drehen wählt die Kachel, kurz drücken schaltet oder öffnet sie. Ein
eingeschalteter Schalter zeigt sein Symbol in Grün. Oben rechts steht, welche Kachel gewählt ist (*1/6*).

![USB-Speicher](bilder/17_usb_speicher.png)

Bei **USB Storage** zeigt ein farbiger Ring den Zustand: grün = am PC eingebunden, gelb = der PC benutzt das
Laufwerk noch, rot = Fehler. Erst am PC auswerfen, dann *Disconnect*.

### Embos Pflege (seit 2.7 in HD)

![Embo im Hauptmenü](bilder/24_hauptmenue_embo.png)

Seit 2.8.3 hat Embo einen eigenen Eintrag im Hauptmenü, mit Waschbär-Symbol. Drehrad drücken öffnet die Pflege,
**Zurück** bringt dich ins Menü. Futter, Laune und Energie sind dieselben wie auf dem Startbildschirm.

![Embo-Pflege](bilder/16_embo_pflege.png)

Links Embo in Farbe, rechts seine drei Werte als Balken mit Prozent: **Futter**, **Laune**, **Energie**. Darunter
vier Knöpfe: *Füttern*, *Streicheln*, *Spielen*, *Schlafen* (bzw. *Aufwecken*). Drehen wählt den Knopf, kurz
drücken führt ihn aus. Embo antwortet für drei Sekunden in einer Sprechblase und mit passendem Bild:

![Embo reagiert](bilder/16b_embo_reaktion.png)

### Embo schaut sich um: Orte (neu in 3.1)

![Embo-Pflege mit Umschauen und Orte](bilder/30_embo_aktionen.png)

Die Pflege hat zwei neue Knöpfe. **Umschauen** lässt Embo die WLAN-Netze in der Nähe scannen. Er merkt sich, welche
Netze zusammen auftauchen, und erkennt daran Orte wieder. Ist das WLAN aus, schaltet Embo es für den Scan kurz ein und
danach wieder aus.

![Embo schaut sich um](bilder/30c_embo_schaut.png)

Danach sagt er, was er gefunden hat: „Neuer Ort: …“, „Wieder in …“ oder „Ich bin noch in …“. Ein neuer Ort heißt
zuerst wie das stärkste Netz dort, im Studio kannst du ihn umbenennen. Ist das WLAN ohnehin an, schaut Embo alle
10 Minuten von selbst nach (nicht, während eine App läuft).

![Embos Orte](bilder/30b_embo_orte.png)

**Orte** zeigt die Statistikkarte: wo Embo gerade ist und seit wann, und die Orte mit der meisten Zeit, jeweils mit
Balken. Den Ort, an dem er die meisten Nächte verbringt, nennt er von selbst **Zuhause**. Embo merkt sich bis zu
12 Orte in `/ext/embo/places.dat`. Gespeichert werden nur Prüfsummen der Netzadressen, keine Passwörter und kein
Standort; Handy-Hotspots mit zufälliger Adresse überspringt er.

## 3. Die Statusleiste

![Statusleiste](bilder/08_statusleiste.png)

Oben steht immer die **HD-Statusleiste** im Stil der N8schicht-Kopfzeile: links die Mondsichel und der Name der
geöffneten App, rechts die Zustände. Die feine Linie unten trägt die **Akzentfarbe der App** und läuft nach rechts
ins Violett aus.

| Symbol | Bedeutung |
|---|---|
| Schloss | Gerät gesperrt |
| Doppelpfeil | Verbindung zu Embo Zero Studio (USB, WLAN oder Bluetooth) |
| Bluetooth | blau = verbunden, weiß = an |
| WLAN-Bögen | mit einem WLAN verbunden |
| SD-Karte | eingesteckt; rot durchgestrichen = Karte nicht lesbar |
| Uhrzeit, Akku | Ladestand in Prozent, Blitz = lädt, rot unter 15 % |

Abschalten: *Settings → Theme → Status Bar*.

## 4. Das Hauptmenü

![Hauptmenü als Liste](bilder/01_hauptmenue_liste.png)

Das Hauptmenü gibt es in zwei Formen (*Settings → Interface → Menu style*):

- **List** (Standard): große Zeilen mit Farb-Symbol. Die gewählte Zeile hat einen leuchtenden Rand in der
  Akzentfarbe und links einen kleinen Verlaufsbalken. Oben rechts steht, wo du bist (*1/11*).
- **Tiles**: Kacheln aus Glas, jede in der Farbe ihrer App. Die Punkte unten zeigen, welche Seite du siehst.

![Hauptmenü als Kacheln](bilder/02_hauptmenue_kacheln.png)
![Kacheln mit Embo](bilder/24b_kacheln_embo.png)

Die Einträge im Überblick:

| Eintrag | Wofür |
|---|---|
| **Sub-GHz** | Funk 300–928 MHz lesen, speichern, senden (Garagentore, Wetterstationen, Funksteckdosen) |
| **125 kHz RFID** | EM4100, HID Prox und andere Zugangskarten |
| **NFC** | 13,56-MHz-Karten: lesen, emulieren, NFC Magic |
| **Infrared** | Fernbedienungen lernen, Universal-Fernbedienungen |
| **GPIO** | Pins schalten, UART-Brücke, Erweiterungsmodule |
| **iButton** | Dallas-Schlüssel |
| **Bad USB** | Tastatur-Skripte über USB |
| **U2F** | Sicherheitsschlüssel für Anmeldungen |
| **Embo** | Embos Pflege: füttern, streicheln, spielen, schlafen legen (neu in 2.8.3) |
| **Apps** | alle Apps der SD-Karte, nach Bereichen sortiert |
| **Archive** | gespeicherte Signale, Karten und Fernbedienungen |
| **Settings** | alle Einstellungen |

## 5. Listen und Einstellungen

![Einstellungen mit Werten](bilder/03_einstellungen_farbprofil.png)

Listen mit Werten erkennst du an den Pfeilen **‹ Wert ›** in der gewählten Zeile: Drehen wählt die Zeile,
**gedrückt halten und drehen ändert den Wert**, kurz drücken öffnet den Eintrag, falls er ein Untermenü hat. Die Überschrift steht klein über der Liste, mit einem
Verlaufsbalken in der Akzentfarbe.

Alles zur Darstellung steht seit 2.7 in einem eigenen Menüpunkt: *Settings → **Theme***
(siehe [Kapitel 10](#10-theme-farben-und-darstellung)). Unter *Sound & Display* bleiben Helligkeit, Leuchtdauer,
LED-Ring, Night Shift und Lautstärke.

Zeilen mit einem einzelnen Pfeil **Wert ›** (ohne ‹) öffnen beim Drücken einen eigenen Bildschirm, zum Beispiel
die Profil-Galerie.

## 6. Dialoge

![Dialog](bilder/04_dialog.png)

Dialoge fragen nach, bevor etwas passiert. Die Knöpfe stehen unten als **Pillen**: links (◂) die Zurück-Seite,
rechts (▸) die Aktion, in der Mitte (●) die OK-Aktion. Die **farbige Verlaufs-Pille** ist die vorgeschlagene
Wahl, die gläserne die Alternative. ◀ und ▶ (Drehrad gedrückt halten und drehen) lösen die Knöpfe links und rechts
aus, kurz drücken die Mitte, die Seitentaste bricht ab.

### Meldungen, Hinweise und Fortschritt (neu in 3.0)

![Meldung](bilder/26_popup_gespeichert.png)

Alle Meldungen (*Gespeichert!*, *Sende …*, Fehler) erscheinen in HD: links das Bild, meist Embo, mit einem
weichen Schein in der App-Farbe, rechts Titel und Text.

![Gesperrt](bilder/27_hinweis_gesperrt.png)
![Laden](bilder/27b_laden.png)

Kurze Hinweise (gesperrt, entsperrt, wie man entsperrt) kommen als Glaskarte über den Bildschirm und verschwinden
von selbst. Beim Einstecken des Ladekabels zeigt Embo Zero ein paar Sekunden die **Ladekarte** mit Ladestand und
geschätzter Restzeit; der LED-Ring füllt sich dabei grün bis zum Ladestand, die nächste LED atmet.

![Firmware-Update](bilder/28_fortschritt_update.png)
![SD-Abgleich](bilder/28b_fortschritt_sd.png)

Längere Vorgänge (Firmware-Update, WLAN-Modul-Update, SD-Abgleich, Infrarot-Suchlauf) zeigen einen
**Fortschrittsring** mit Prozent. Der **LED-Ring zeigt denselben Fortschritt**: die LEDs füllen sich reihum in
der eingestellten LED-Farbe. Bei Übertragungen vom Studio (Dateien, SD-Abgleich) läuft das ebenso; ohne bekannte
Größe kreist ein Lichtpunkt. Danach geht der Ring wieder in seinen normalen Zustand.

## 7. Dateien auswählen

![Dateibrowser](bilder/05_dateibrowser.png)

Wenn eine App eine Datei braucht (Signal senden, Karte emulieren …), öffnet sich der Dateibrowser:

- **Ordner** haben einen Pfeil ›, Drücken öffnet sie, *Back* oben führt eine Ebene zurück.
- **Dateien** zeigen ihre Endung (SUB, NFC, IR …) als kleines Dokument-Symbol.
- Der Balken rechts zeigt, wie weit du in einem langen Ordner bist.
- Das **Archiv** (*Hauptmenü → Archive*) sieht genauso aus. Reiter (Favoriten, Sub-GHz, NFC …) und Ordner stehen
  oben in der Statusleiste, z. B. *Sub-GHz › Garage*; die Punkte unten zeigen, auf welchem Reiter du bist.
  ◀ / ▶ wechselt den Reiter, OK auf einer Datei öffnet ein Menü mit Starten, Umbenennen, Kopieren, Löschen und
  Favorit. Dateien tragen die Farbe der App, die sie öffnet, Favoriten einen goldenen Stern, lange Namen laufen
  in der ausgewählten Zeile durch.

## 8. Eingaben: Text, Zahlen, Datum

**Text** (Dateinamen, WLAN-Passwörter) tippst du auf der Bildschirmtastatur: Drehen wechselt die Tastenreihe,
gedrückt halten und drehen wandert in der Reihe, kurz drücken schreibt den Buchstaben.

**Zahlen** (neu in HD seit 2.6) gibst du auf dem Ziffernblock ein. Oben steht die Zahl groß im Glasfeld, links
darüber der erlaubte Bereich. Drehen wechselt die Tastenreihe, gedrückt halten und drehen wählt die Taste. *Del* löscht die letzte Ziffer, *+/-* wechselt das Vorzeichen (nur wo negative Werte
erlaubt sind), *OK* übernimmt. Liegt die Zahl außerhalb des Bereichs, bleibt *OK* grau.

![Zahleneingabe](bilder/09_zahleneingabe.png)

**Datum und Uhrzeit** (neu in HD seit 2.6, z. B. *Settings → Clock & Alarm*): sechs Glasfelder für Jahr, Monat,
Tag, Stunde, Minute und Sekunde. Drehen wechselt zwischen Datum und Uhrzeit, gedrückt halten und drehen wählt
das Feld (leuchtender Rand). **Kurz drücken** schaltet in den Bearbeiten-Modus (Feld in Akzentfarbe mit ▲▼),
dann ändert Drehen den Wert. Nochmal drücken übernimmt.
Graue Felder kann die App nicht ändern.

![Datum und Uhrzeit](bilder/10_datum_uhrzeit.png)

## 9. Apps am Beispiel Sub-GHz

![Sub-GHz-Empfang](bilder/06_app_empfang.png)

Jede App hat ihre **eigene Akzentfarbe** (Sub-GHz orange, NFC türkis, RFID violett, Infrarot rot, BLE/USB blau,
WLAN grün, GPIO gelb, Spiele pink). Der Nachthimmel bleibt dabei gleich, nur Auswahl, Ränder und Knöpfe
wechseln die Farbe. So weißt du immer, wo du bist.

**Empfangen:** *Sub-GHz → Read*. Jedes erkannte Signal erscheint als Karte mit Frequenz-Plakette, Protokoll und
Daten. Unten steht die **Fußleiste**: links *Config* (Frequenz, Modulation), Mitte der aktuelle Empfang, rechts
die Zusatzfunktion. OK auf einer Karte öffnet die Details mit *Speichern* und *Senden*.

![Frequenzanalyse](bilder/07_frequenzanalyse.png)

**Frequenzanalyse:** *Sub-GHz → Frequency Analyzer* zeigt die stärkste Frequenz in der Nähe groß an, darunter
die Signalstärke als Balken. Halte die Fernbedienung nah an den T-Embed und drücke ihre Taste.

**SDR-App:** *Apps → Sub-GHz → SDR* zeigt Spektrum und Wasserfall aller Funkmodule und dekodiert POCSAG, DMR,
dPMR und vieles mehr, siehe [SDR.md](../SDR.md).

### Fernbedienungen in HD (neu in 2.8.3)

![Fernbedienung](bilder/25_fernbedienung.png)

Gelernte Fernbedienungen (*Infrared → Saved Remotes*) zeigen ihre Tasten jetzt quer als Glas-Knöpfe, sechs pro
Seite. Drehen geht Taste für Taste von links nach rechts, gedrückt halten und drehen blättert eine Seite weiter.
Die Punkte unten zeigen die Seite, oben rechts steht die Nummer der Taste. Die Knöpfe **+** (neue Taste lernen) und
**Edit** stehen am Ende und haben einen farbigen Rand:

![Fernbedienung, Seite 2](bilder/25b_fernbedienung_seite2.png)

![Universal-Fernbedienung](bilder/29_universal_fernbedienung.png)

Auch die **Universal-Fernbedienungen** (*Infrared → Universal Remotes*: TV, Audio, Klima, Ventilator, Projektor,
LEDs) sind jetzt Glas-Kacheln mit Symbol und Beschriftung. Drehen wählt die nächste Taste, Drücken sendet.

### FRN: Funken übers Internet (neu in 2.8)

![FRN Empfang](bilder/20_frn_empfang.png)

*Apps → WiFi → FRN* macht den T-Embed zum Free-Radio-Network-Funkgerät im Look des N8 Client MiniPoC.
**Drehrad gedrückt halten = Senden**, **drehen = Lautstärke**, **zweimal drücken = Menü** mit allen Einstellungen,
**Seitentaste** = nächste Seite (Gehört, Im Raum, Nachrichten, Info), lang = beenden.

![FRN Senden](bilder/21_frn_senden.png)

Das FRN-Konto trägst du im Menü, im Embo Zero Studio oder mit dem **N8 Client im CPS-Modus** über WLAN ein. Der
T-Embed fragt dann „Gerät programmieren?“ und zeigt eine PIN, die du im N8 Client eingibst.

![FRN PIN](bilder/22_frn_cps_pin.png)

**Gateway (ab 2.8.2):** *Menü → Modus: Gateway FRN-PMR* verbindet FRN mit einem analogen PMR446-Kanal über den
eingebauten CC1101. FRN-Ton geht auf den Funkkanal, eine offene Rauschsperre geht nach FRN. Senden auf PMR ist ab Werk
aus.

![FRN-Gateway](bilder/23_frn_gateway.png)

Alles Weitere: [FRN.md](../FRN.md).

## 10. Theme: Farben und Darstellung

![Theme-Menü](bilder/12_theme_liste.png)

*Settings → Theme* (neu in 2.7) sammelt alles, was das Aussehen bestimmt:

| Zeile | Was sie tut |
|---|---|
| **Color Profile ›** | öffnet die Profil-Galerie (unten) |
| **Background** | eigene Feldfarbe aus der Palette (Black … Purple, *Spectrum* = Farbwechsel) |
| **Foreground** | eigene Schrift-/Akzentfarbe aus der Palette |
| **Custom Color ›** | öffnet den Farbwähler für eine beliebige Feldfarbe |
| **Screen Scaling** | *HD* (Standard, alles nativ), *Smooth*, *Sharp 2x* oder *Classic* (Original 128×64) |
| **Menu Look** | native HD-Menüs an oder aus |
| **Status Bar** | HD-Statusleiste oben an oder aus |

### Die Profil-Galerie

![Profil-Galerie](bilder/13_theme_galerie.png)

**Drehen blättert durch die zwölf Profile, und der ganze Bildschirm trägt sofort das Profil**, auf das du
gerade zeigst. Links siehst du eine Musterzeile wie im Menü, rechts Name, kurze Beschreibung und Beispiel-Knopf,
unten alle Profile als Farbpunkte (Feldfarbe mit Akzent-Punkt in der Mitte). **Drücken** übernimmt das Profil,
die **Seitentaste** stellt das alte wieder her.

![Alle zwölf Profile](bilder/theme-galerie.png)

Die Profile: *Classic* (Flipper-Orange), *T-Embed* (Bernstein), **N8 Night** (Standard, Nachthimmel mit
Eisblau), *Ocean*, *Aurora*, *Ember*, *Violet*, *Graphite*, *Daylight* (hell), *Terminal*, *Retro LCD* und
*Contrast*. Dieselben Profile hat auch Embo Zero Studio.

### Eigene Farbe

![Farbwähler](bilder/14_farbwaehler.png)

*Custom Color* öffnet den HD-Farbwähler: links die Farbe groß mit Hex-Wert, rechts je ein Regler für Rot, Grün und
Blau. Jeder Regler zeigt als Verlauf, wie die Farbe aussieht, wenn du nur diesen Kanal änderst.

- **Drehen** wählt den Regler, **Drücken** schaltet ihn in den Bearbeiten-Modus (größerer Knopf mit Ring).
- Im Bearbeiten-Modus ändert **Drehen** in 5er-Schritten, **gedrückt halten und drehen** in 1er-Schritten.
- Nochmal drücken beendet das Bearbeiten, **Save** übernimmt die Farbe, die Seitentaste verwirft sie.

Der ganze Bildschirm zeigt die Farbe schon während du drehst. Bei hellen Farben macht die Firmware Schrift und
Akzent automatisch dunkler, damit alles lesbar bleibt.

**Gespeichert wird erst beim Übernehmen oder beim Verlassen des Menüs**, nicht bei jedem Dreh-Schritt.
Das schont die SD-Karte und den Datenbus, den sich Display und Karte teilen.

## 11. Die Symbole

![Funktions-Symbole](../brand/n8/iconset/uebersicht.png)

Für Doku, Studio und Portal gibt es jede Funktion als Symbol im N8schicht-Design: Nachthimmel-Plakette mit
Mondsichel und einem Farbstreifen in der Akzentfarbe der App. Alle Größen liegen in
[`docs/brand/n8/iconset`](../brand/n8/iconset), das Logo-Set mit Banner, App-Symbolen und Favicons in
[`docs/brand/n8`](../brand/n8).

## 12. Fehlerhilfe

| Problem | Lösung |
|---|---|
| Bildschirm bleibt nach dem Flashen schwarz | Im Studio auf der Seite **Flasher** *Normal starten*; siehe [Anleitung](ANLEITUNG.md#wenn-etwas-hakt) |
| Menüs sehen grob/pixelig aus | *Settings → Theme → Screen Scaling* auf **HD** und *Menu Look* an |
| Farben passen nicht | *Settings → Theme → Color Profile* öffnen, **N8 Night** wählen, drücken |
| Embo fehlt / „No SD“ | SD-Karte (FAT32) mit dem Inhalt aus `sdcard.zip` einsetzen oder in Studio *SD abgleichen* |
| App startet nicht („API mismatch“) | SD-Apps passen nicht zur Firmware: in Studio die SD-Karte abgleichen |

## Herkunft und Lizenz

Embo Zero basiert auf dem [Flipper-Zero-ESP32-Port von Sor3nt](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port)
und steht wie dieser unter der GPL-3.0. Embo, das Logo-Set und die HD-Oberfläche sind eigene Arbeiten
(„Embo Zero by Tafkardarso“). Die Screenshots in diesem Handbuch sind mit dem echten Firmware-Code am PC
gerendert (`tools/native_ui/n8_host` und `tools/native_ui/theme_host`), die Daten darin sind Beispiele.

<!-- n8family -->
---
<p align="center"><sub>Gestaltet im Design der <b>N8schicht</b>-Familie</sub><br>
<img src="../brand/n8/embozero-mini.svg" width="34" alt="Embo Zero"> <img src="../brand/n8/embostudio-mini.svg" width="34" alt="Embo Zero Studio"> <img src="../brand/n8/embo-mini.svg" width="34" alt="Embo">
</p>
<!-- /n8family -->
