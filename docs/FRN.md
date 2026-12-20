# FRN-App: Free Radio Network auf dem T-Embed

Seit **Embo Zero 2.8** ist der T-Embed ein kleines FRN-Funkgerät. Die App sieht aus und funktioniert wie der
**N8 Client im MiniPoC-Modus**: großes Rufzeichen, Empfangs- und Sende-Anzeige, Pegelbalken, Kanal oben.
Gesprochen wird über das eingebaute Mikrofon, gehört über den Lautsprecher.

Zu finden unter **Apps → WiFi → FRN** (SD-Karte `apps/WiFi/frn.fap`). Der T-Embed braucht dafür ein WLAN
(*Settings → WiFi* oder Embo Zero Studio).

![Empfang](frn/bilder/01_empfang.png)

## Bedienung

| Du willst … | So geht's |
|---|---|
| **senden** | Drehrad **gedrückt halten** (PTT), loslassen beendet |
| **lauter / leiser** | Drehrad **drehen** (rechts = lauter), in 5-%-Schritten |
| **Menü** mit allen Einstellungen | Drehrad **zweimal kurz** drücken |
| nächste Seite | **Seitentaste** kurz |
| App verlassen | **Seitentaste** lang |

Die App hat fünf Seiten, oben rechts steht *n/5*:

1. **Funk:** Sprecher groß, Name, Ort und Gerät, Zustand *Bereit / Empfang / Senden* mit Zeit, Pegel, *zuletzt gehört*.
2. **Gehört:** die letzten Sprecher mit Uhrzeit und Dauer.
3. **Im Raum:** alle Stationen im Raum mit Status (QRV, QRL, QRT) und Gerät.
4. **Nachrichten:** Textnachrichten im Raum.
5. **Info:** Server, Raum, Verbindung, Pakete, IP-Adresse und Mikrofon-Pegel.

![Senden](frn/bilder/02_senden.png)

Beim Senden wird der Rahmen rot, das eigene Rufzeichen steht groß da und der Balken zeigt den Mikrofon-Pegel.
Ein kurzer Ton meldet, dass der Server das Senden freigegeben hat. Wer nichts hört, bekommt einen tiefen Ton
(Kanal belegt). Nach dem Sendezeit-Limit (Standard 3 Minuten) beendet die App das Senden von selbst.

| | |
|---|---|
| ![Bereit](frn/bilder/03_bereit_lautstaerke.png) | ![Gehört](frn/bilder/05_gehoert.png) |
| ![Im Raum](frn/bilder/06_im_raum.png) | ![Nachrichten](frn/bilder/07_nachrichten.png) |

## Einrichten

Beim ersten Start fehlt das FRN-Konto. Es gibt drei Wege, es einzutragen:

![Erster Start](frn/bilder/04_erster_start.png)

1. **Am T-Embed:** 2× OK → *Konto* (Rufzeichen, Name, Ort, E-Mail, Kennwort, Gerätename) und *Server*.
2. **Embo Zero Studio:** Seite *FRN* liest und schreibt die Einstellungen per USB, mit Kennwort.
3. **N8 Client im CPS-Modus**: am PC per USB-Kabel (ab N8 Client 1.85.0) oder über WLAN (ab 1.84.0), siehe unten.

Voreingestellt ist der Server *Auf der NachtSchicht* (`frn.auf-der-nachtschicht.de:10024`, Backup
`frn-backup.auf-der-nachtschicht.de:10024`). Ist die Verbindung weg, versucht die App es nach 3 bis 60 Sekunden
neu, abwechselnd mit dem Backup-Server. Lehnt der Server das Konto ab (falsches Kennwort, gesperrt), hört sie auf
und zeigt den Grund.

### Das Menü

| Eintrag | Was er tut |
|---|---|
| Verbinden / Trennen | FRN-Verbindung auf- oder abbauen |
| Kanal | Kanal aus der Kanalliste (aus der CPS) oder *Server-Profil* |
| Raum wählen | Raum auf dem Server (Liste kommt vom Server) |
| Betriebsart | QRV, QRL oder QRT |
| Lautstärke, Mikrofon dB, AGC | Ton einstellen; AGC gleicht leises Sprechen aus |
| Freigabe-Ton, Roger-Piep | Töne beim Senden |
| Sendezeit-Limit | 1, 2, 3, 5 oder 10 Minuten |
| Beim Start verbinden, Backup-Server | Verhalten der Verbindung |
| Konto, Server | Zugangsdaten |
| N8-Client CPS an/aus | Programmier-Dienst im WLAN erlauben |
| Kennwort über WLAN annehmen | ob die CPS das Kennwort mitschicken darf |
| Konfiguration neu laden | Datei von der SD-Karte neu lesen |

### Mit dem N8 Client programmieren (CPS)

**Am USB-Kabel (ab N8 Client 1.85.0, Windows, macOS, Linux):** T-Embed anstecken, im N8 Client
*CPS → Mit Gerät verbinden*. Unter *USB* steht **Embo Zero (T-Embed)**, ADB ist dafür nicht nötig. Der Client
schaltet den T-Embed selbst in den Programmier-Modus und liest und schreibt den Codeplug direkt auf der SD-Karte,
ohne PIN und mit Kennwort. Die FRN-App muss dafür nicht laufen. Läuft sie, übernimmt sie den neuen Stand nach
etwa 3 Sekunden selbst (verbindet nur neu, wenn sich die Anmeldung geändert hat). Auch WLAN-Netze lassen sich so
speichern: das Netz landet in `/ext/wifi`, und der T-Embed verbindet sich beim nächsten WLAN-Start damit.
Das Embo Zero Studio muss dabei geschlossen sein, weil es die USB-Schnittstelle belegt.

**Über WLAN:** Solange die FRN-App läuft, wartet sie im WLAN auf den N8 Client, genau wie ein Android-Gerät mit N8 Client.

1. Im N8 Client am PC *CPS → Mit Gerät verbinden → WLAN*. Der T-Embed erscheint als *Embo Zero (T-Embed)*.
2. Am T-Embed **„Gerät programmieren?“** mit OK erlauben.
3. Die **PIN** vom T-Embed-Display im N8 Client eingeben.
4. Codeplug lesen, ändern, schreiben. Vorher legt die App eine Sicherung an, *Rückgängig* in der CPS stellt sie her.

| | |
|---|---|
| ![Erlauben](frn/bilder/09_cps_erlauben.png) | ![PIN](frn/bilder/10_cps_pin.png) |

Das **Kennwort** schickt der N8 Client nur mit, wenn am T-Embed *Kennwort über WLAN annehmen* an ist
(Standard: aus). Sonst bleibt das Kennwort auf dem Gerät unverändert. WLAN-Netze stellt die CPS über WLAN beim
T-Embed nicht ein, das geht am USB-Kabel, im Embo Zero Studio oder unter *Settings → WiFi*.

## Gateway FRN ↔ PMR446 (ab 2.8.2)

Im Menü schaltet **Modus: Gateway FRN-PMR** den T-Embed zum Gateway. Der eingebaute CC1101 arbeitet dann auf einem
analogen PMR446-Kanal (Schmalband-FM, 12,5 kHz):

- **FRN → PMR:** Spricht jemand in FRN, tastet der T-Embed den Kanal und sendet den Ton, auf Wunsch mit CTCSS-Ton.
  Nach dem Durchgang bleibt er noch den *PTT-Nachlauf* lang auf Sendung.
- **PMR → FRN:** Öffnet die Rauschsperre (Pegel über *Squelch* und, wenn *Ton-Squelch* an ist, der richtige
  CTCSS-Ton), sendet der T-Embed den Ton nach FRN. Kurze Aussetzer überbrückt der Squelch-Nachlauf.
- Nach eigenem Senden hört das Gateway kurz nicht hin (Sperrzeit), damit es sich nicht selbst zurückschickt.
- **Senden auf PMR ist ab Werk aus.** Ohne diesen Schalter hört das Gateway nur mit und gibt PMR nach FRN weiter.

| | |
|---|---|
| ![Gateway bereit](frn/bilder/11_gateway_bereit.png) | ![PMR nach FRN](frn/bilder/12_gateway_pmr_nach_frn.png) |
| ![FRN nach PMR](frn/bilder/13_gateway_frn_nach_pmr.png) | ![Gateway-Info](frn/bilder/14_gateway_info.png) |

| Menüeintrag | Bedeutung |
|---|---|
| Modus | *Client* oder *Gateway FRN-PMR* |
| PMR-Kanal | Kanal 1–16 (446,00625–446,19375 MHz) |
| CTCSS | Ton beim Senden (38 Standardtöne) oder aus |
| Ton-Squelch | Empfang nur mit dem eingestellten CTCSS-Ton |
| Squelch | Pegelschwelle −120 bis −70 dBm; im Menü steht der aktuelle Pegel daneben |
| Senden auf PMR | an/aus (aus = nur Empfang) |
| Sendeleistung | −10, 0, +5 oder +10 dBm |
| Pegel zum PMR | Lautstärke des FRN-Tons auf dem Funkkanal |
| PTT-Nachlauf, PMR-Zeitlimit | Verhalten des Senders |
| Mithören | Gateway-Verkehr zusätzlich auf dem Lautsprecher |
| Frequenz-Korrektur | Die App gleicht die Quarzabweichung des CC1101 selbst ab (Schritte von 400 Hz) und merkt sich den Wert; der Eintrag setzt ihn zurück |

Beim Anmelden meldet sich das Gerät als **Gateway** (Client-Typ 1) mit der Band-Angabe wie beim N8 Client, z. B.
`446.08125FM CTC88.5`. Der FRN-Server erwartet dafür ein Konto, das als Gateway registriert ist. Alle Werte liegen
im Codeplug unter den N8-Namen (`opMode`, `gwFreq`, `gwTone`, `gwToneVal`, `gwTailMs`, `gwSqlHangMs`,
`gwLockoutMs`, `gwRadioTimeoutSec`) und lassen sich daher auch mit dem N8 Client (CPS) einstellen. Was nur den
T-Embed betrifft, heißt `emboPmr…`.

**Technik:** Der CC1101 läuft im asynchronen 2-FSK-Modus. Die Firmware tastet seinen GDO0-Pin über I2S1 mit
1,024 Mbit/s ab bzw. treibt ihn (`furi_hal_subghz_bits`). Senden: Sigma-Delta-Bitstrom, der Modulator springt so
schnell zwischen ±2,6 kHz, dass beim Empfänger sauberes FM ankommt. Empfang: Der Chip liefert nur „über/unter der
Mitte“; die Dichte der Einsen ergibt den Ton. Bei starken Signalen ist er dadurch hart begrenzt, also rauer als bei
einem Funkgerät, aber gut verständlich. Rechenweg und Prüfungen: `frn_fm.c`, `tests/test_fm.c`.

**Rechtliches:** PMR446 ist in der EU für zugelassene Handfunkgeräte mit fest angebrachter Antenne freigegeben.
Ein selbst gebautes Gateway mit Internetanbindung ist davon nicht gedeckt. Ob und wo du sendest, liegt bei dir.
Ohne *Senden auf PMR* empfängt das Gateway nur.

## Datei

Alles steht in `/ext/apps_data/frn/codeplug.n8cp`, im selben JSON-Format wie der N8-Client-Codeplug
(`"n8codeplug": 1`). Felder, die die App nicht kennt, bleiben erhalten, damit ein Codeplug ohne Verluste zwischen
N8 Client, Studio und T-Embed wandern kann. Vor jedem Schreiben über die CPS liegt der alte Stand in
`codeplug-vorher.n8cp`.

## Technik

- Protokoll: FRN-Client (Version 2014003) aus dem N8 Client nach C portiert, ein Netz-Thread, Abfrage jede Sekunde,
  Empfangs-Wächter 900 ms.
- Ton: GSM 06.10 (WAV49, 325 Byte = 200 ms) mit *libgsm* (TU Berlin). Empfang 8 kHz → 44,1 kHz zum Lautsprecher,
  Senden vom PDM-Mikrofon mit 16 kHz, Tiefpass, auf 8 kHz, AGC.
- Neue Firmware-Schnittstelle `furi_hal_mic` (PDM-Mikrofon an IO39/IO42) für Apps.
- Quellen und PC-Tests: `applications_user/frn/` (`tests/run.sh`, Vorschau `tests/hd_preview/run.sh`).

**Noch nicht auf dem Gerät getestet:** Mikrofon zusammen mit dem Lautsprecher, Pegel, PTT über die Drehrad-Taste,
das Gateway (Klang, Squelch, Frequenz-Korrektur).
Wenn etwas nicht klingt, hilft der serielle Log (Tag `FRN`).
