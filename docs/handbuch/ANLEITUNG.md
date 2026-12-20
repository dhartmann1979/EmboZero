<!-- n8logo -->
<p align="center"><img src="../brand/n8/embozero-logo.png" alt="Embo Zero" width="340"></p>
<!-- /n8logo -->

# Anleitung: In 10 Minuten zum laufenden Embo Zero

![Embo Zero](../brand/n8/banner.png)

Diese Anleitung bringt Embo Zero auf deinen LilyGo T-Embed CC1101 und zeigt die ersten Handgriffe am Gerät.
Alles Weitere erklärt das [Handbuch](HANDBUCH.md) mit Bildern zu jedem Bildschirm.

**Du brauchst:** den T-Embed CC1101, ein USB-C-**Datenkabel**, eine microSD-Karte (FAT32, ab 1 GB) und einen
PC mit Windows, macOS oder Linux oder ein Android-Handy.

## Schritt 1: Embo Zero Studio laden

<img src="../brand/n8/embostudio.png" alt="Embo Zero Studio" width="96" align="right">

Auf [GitHub → Releases](https://github.com/dhartmann1979/FlipperZeroESP32Port/releases) das neueste Release öffnen
und die Datei für dein System laden: `Embo-Zero-Studio-windows-x86_64.zip`, `-macos.zip`, `-linux-x86_64.tar.gz`
oder `-android.apk`. Unter Linux richtet `sudo ./install.sh` auch die USB-Rechte ein.
Das Studio aktualisiert sich ab dann selbst.

## Schritt 2: Flashen

1. T-Embed per USB-C anstecken. Das Studio findet ihn von selbst.
2. Seite **Flasher** öffnen und auf **<Version> flashen** klicken. Das schreibt Bootloader, Partitionen und
   Firmware in einem Rutsch.
3. Klappt der Wechsel in den Download-Modus nicht: **BOOT-Taste (das Drehrad) gedrückt halten, USB einstecken,
   loslassen**, dann noch einmal *flashen*.

Läuft schon Embo Zero, reicht auf der Seite **Firmware** der Knopf **Update installieren**: Einstellungen und
SD-Inhalt bleiben.

## Schritt 3: SD-Karte befüllen

Karte einstecken, das Studio gleicht sie beim Verbinden mit dem Release ab: Embo-Animationen, Apps und Datenbanken.
Ohne Studio: `sdcard.zip` aus dem Release in die Wurzel der FAT32-Karte entpacken.

## Schritt 4: Die ersten Handgriffe

![Hauptmenü](bilder/01_hauptmenue_liste.png)

| Du willst … | So geht's |
|---|---|
| ins Hauptmenü | Drehrad **kurz drücken** |
| blättern | Drehrad **drehen** |
| einen Wert ‹ › ändern | Drehrad **gedrückt halten und drehen** |
| zurück | **Seitentaste** oder Drehrad **lang drücken** |
| Kacheln statt Liste | *Settings → Interface → Menu style → Tiles* |
| ein anderes Farbprofil | *Settings → Theme → Color Profile*: drehen zeigt jedes Profil live, drücken übernimmt |
| Bluetooth, WLAN, USB-Laufwerk schnell schalten | am Startbildschirm Drehrad **nach links** drehen (Schnellmenü) |
| über FRN funken | *Apps → WiFi → FRN*: Drehrad **halten** = Senden, **drehen** = Lautstärke, **2× drücken** = Menü ([FRN.md](../FRN.md)) |

Probier zum Start *Sub-GHz → Frequency Analyzer* und drück eine Funk-Fernbedienung in der Nähe: Die Frequenz
erscheint groß auf dem Display.

## Schritt 5: Aktuell bleiben

- **Mit Studio:** Beim Verbinden meldet das Studio neue Firmware und gleicht SD-Karte und Apps ab.
- **Ohne PC:** Am T-Embed ein WLAN verbinden. Gibt es ein Update, steht unter **Settings**
  der Eintrag **Update → <Version>**. Ein Klick installiert Firmware und SD-Inhalt.

## Wenn etwas hakt

| Problem | Lösung |
|---|---|
| Display bleibt nach dem Flashen schwarz | Das Gerät hängt im Download-Modus. Im Studio auf der Seite **Flasher** *Normal starten* klicken (Abstecken allein hilft wegen des Akkus nicht) |
| Studio findet das Gerät nicht | anderes Kabel (Datenkabel!), unter Linux Gruppe `dialout`/`uucp` |
| „Bootloader antwortet nicht“ | BOOT-Taste halten, einstecken, loslassen, erneut flashen |
| Apps melden „API mismatch“ | SD-Karte im Studio abgleichen (Seite **SD-Karte → Prüfen → Übertragen**) |

Mehr: [Handbuch](HANDBUCH.md) · [Studio-Handbuch](../../studio/docs/HANDBUCH.md) ·
[Embo](../EMBO.md) · [SDR-App](../SDR.md)

<!-- n8family -->
---
<p align="center"><sub>Gestaltet im Design der <b>N8schicht</b>-Familie</sub><br>
<img src="../brand/n8/embozero-mini.svg" width="34" alt="Embo Zero"> <img src="../brand/n8/embostudio-mini.svg" width="34" alt="Embo Zero Studio"> <img src="../brand/n8/embo-mini.svg" width="34" alt="Embo">
</p>
<!-- /n8family -->
