# Embo – das Maskottchen der Firmware

<p align="center"><img src="brand/embo/figur.png" alt="Embo, der Waschbär" width="420"></p>

**Embo** ist der Waschbär, der im T-Embed den Flipper-Delfin ersetzt. Nach ihm heißt die Firmware
**Embo Zero** (Einstellungen → About: „Embo Zero by Tafkardarso“). Embo ist grau mit dunkler Maske, cremefarbenem Gesicht,
bernsteinfarbenen Augen, orangem Halstuch und Ringelschwanz und hält meistens seinen T-Embed in den Pfoten.

Alle Animationen sind in voller Farbe (RGB565, 16 Bit) und in der echten Auflösung des Displays (320×170)
gezeichnet, nicht hochskaliert aus 128×64.

<p align="center">
<img src="brand/embo/gif/L1_Embo_Signal_320x170.gif" width="320">
<img src="brand/embo/gif/L2_Embo_Music_320x170.gif" width="320"><br>
<img src="brand/embo/gif/L1_Embo_Hello_320x170.gif" width="320">
<img src="brand/embo/gif/L3_Embo_Rain_320x170.gif" width="320">
</p>

## Alle Animationen

![Alle Embo-Animationen](brand/embo/alle_animationen.png)

### Leerlauf (SD-Karte, `/ext/embo/`)

| Ordner | Szene | Level |
|---|---|---|
| `L1_Embo_Signal_320x170` | Embo fängt ein Funksignal | 1–3 |
| `L1_Embo_Sleep_320x170` | schläft unter dem Mond | 1–3 |
| `L1_Embo_Hello_320x170` | winkt | 1–3 |
| `L1_Embo_Snack_320x170` | nascht | 1–3 |
| `L1_Embo_Trash_320x170` | stöbert in der Tonne | 1–3 |
| `L1_Embo_Coding_320x170` | programmiert am Schreibtisch | 1–3 |
| `L1_Embo_Reading_320x170` | liest | 1–3 |
| `L2_Embo_Music_320x170` | hört Musik | 2–3 |
| `L2_Embo_Nfc_320x170` | liest eine NFC-Karte | 2–3 |
| `L2_Embo_Infrared_320x170` | spielt mit der Fernbedienung | 2–3 |
| `L2_Embo_Soldering_320x170` | lötet | 2–3 |
| `L2_Embo_Wifi_320x170` | sucht WLANs | 2–3 |
| `L3_Embo_Satellite_320x170` | horcht auf Satelliten | 3 |
| `L3_Embo_Rain_320x170` | im Regen mit Schirm | 3 |

### Tageszeit, Jahreszeit und Anlässe (SD-Karte, je 48 Bilder)

| Ordner | Szene | läuft bei (Tag in `schedule.txt`) |
|---|---|---|
| `L1_Embo_Morning_320x170` | gähnt mit Kaffee am Sonnenaufgangs-Fenster | `morning` (6–10 Uhr) |
| `L1_Embo_Winter_320x170` | Mütze, Schal, Schneemann, Schneefall | `winter` (Dez–Feb) |
| `L1_Embo_Summer_320x170` | Strand, Sonnenbrille, Eis | `summer` (Jun–Aug) |
| `L1_Embo_Autumn_320x170` | Drachen, fallende Blätter | `autumn` (Sep–Nov) |
| `L1_Embo_Advent1..4_320x170` | Adventskranz mit 1–4 brennenden Kerzen | `advent1` … `advent4` (Woche ab dem n-ten Advent) |
| `L1_Embo_Christmas_320x170` | Baum, Geschenke, „Frohe Weihnachten!“ | `christmas` (24.–26.12.) |
| `L1_Embo_NewYear_320x170` | Feuerwerk über der Stadt, Wunderkerze, „2027“ | `silvester`, `newyear` |
| `L1_Embo_Halloween_320x170` | Hexenhut, Kürbisse, Fledermäuse | `halloween` |
| `L1_Embo_Easter_320x170` | Osterkorb, Eier, Blumenwiese | `easter` (Karfreitag–Ostermontag) |
| `L1_Embo_Birthday_320x170` | Torte, Partyhut, Konfetti | `birthday` (eigener Geburtstag oder Kalender) |
| `L1_Embo_Holiday_320x170` | Hängematte, „Feiertag!“ | `holiday` (gesetzlicher Feiertag oder Urlaub/Ferien im Kalender) |

Die Neujahrs-Animation hat die Jahreszahl eingebacken: für das nächste Jahr in `produce.py` (`'year'`) ändern und
neu packen.

## Wann welche Animation läuft (`/ext/embo/schedule.txt`)

Jede Zeile ordnet einem Animationsordner Tags zu (`Ordner: tag, tag`). Animationen ohne Zeile laufen wie bisher
immer. Eine Animation mit Zeile läuft nur, solange mindestens einer ihrer Tags gilt, dafür häufiger: passende
Tageszeit oder Jahreszeit ×3, ein Anlass ×12. Jede Animation wechselt spätestens nach 15 Minuten
(`Duration: 900` in `meta.txt`), damit die Tageszeit sichtbar wird.

Tags (deutsch oder englisch): `morning/morgen` 6–10, `day/tag` 10–17, `evening/abend` 17–22, `night/nacht`
22–6, `spring/fruehling`, `summer/sommer`, `autumn/herbst`, `winter`, `weekend/wochenende`, `advent`,
`advent1`…`advent4`, `nikolaus`, `christmas/weihnachten`, `silvester`, `newyear/neujahr`,
`valentine/valentinstag`, `carnival/karneval/fasching` (Weiberfastnacht bis Aschermittwoch), `easter/ostern`,
`halloween`, `holiday/feiertag/urlaub/ferien`, `birthday/geburtstag`, `happy/froh`, `hungry/hungrig`,
`tired/muede`, `sad/traurig/beleidigt`.

## Embo als Haustier (Tamagotchi)

Embo hat drei Werte von 0 bis 100. Sie laufen mit der Uhr weiter, auch wenn das Gerät aus ist:

| Wert | sinkt | steigt |
|---|---|---|
| **Futter** | ca. 4 pro Stunde (in gut einem Tag leer) | **Füttern** +35 (über 90: „Ich bin satt!“) |
| **Energie** | 6 pro Stunde, wenn das Gerät tagsüber an ist; Spielen −10 | nachts (22–6 Uhr) und bei ausgeschaltetem Gerät 14/h, **Schlafen** 25/h |
| **Laune** | 2,5 pro Stunde, schneller bei Hunger (<25) oder Müdigkeit (<20), nachts kaum | jede Benutzung des Geräts (Sub-GHz, NFC, IR …, höchstens alle 2 Min.) +3, **Streicheln** +8, **Spielen** +15 |

Auf dem Desktop öffnet **Rechts** den Embo-Bildschirm (wenn für Rechts keine Lieblings-App eingestellt ist; früher
kam dort der Pass). Dort stehen die drei Werte und Füttern, Streicheln, Spielen, Schlafen/Aufwecken. Schlafend wacht
Embo von allein auf, wenn er ausgeruht ist und es Tag ist. Embo stirbt nie und es geht nichts verloren; schlimmstenfalls
ist er beleidigt.

Die Werte wählen die Leerlauf-Animationen über die Tags `hungry` (Futter < 30), `tired` (Energie < 25 oder schläft),
`sad` (Laune < 30) und `happy`; `hungry`, `tired` und `sad` zählen wie Anlässe ×12. Dazu gehören
`L1_Embo_Hungry_320x170`, `L1_Embo_Tired_320x170` und `L1_Embo_Sulk_320x170`; `L1_Embo_Sleep_320x170` läuft auch bei
`tired`. Zustand: `/int/.embo_pet.state`; Code: `applications/services/desktop/embo_pet.c`, Bildschirm
`views/desktop_view_embo.c`, Bilder `tools/embo/sprites.py` (`EmboPet*`, Schwarzweiß-Ersatz per `--pet-c`).

## Kalender (`/ext/embo/calendar.txt`)

Die Firmware rechnet Advent, Ostern, Karneval und die bundesweiten Feiertage selbst aus (auch ohne WLAN). Die Datei
wird beim ersten Abgleich als Vorlage angelegt:

```
Country: DE
State: NW          # Bundesland (BW BY BE BB HB HH HE MV NI NW RP SL SN ST SH TH) für Landesfeiertage
Timezone: CET-1CEST,M3.5.0,M10.5.0/3
Birthday: 03-14    # eigener Geburtstag MM-TT (optional)
Ics: https://…     # optional: eigener Kalender (iCal/ICS, auch webcal://)
Online: on         # off: kein Abgleich übers Netz
```

Mit WLAN holt die Firmware einmal am Tag die Feiertage von `date.nager.at` (dieses und nächstes Jahr) und, falls
eingetragen, den ICS-Kalender. Das Ergebnis liegt in `/ext/embo/calendar/holidays.txt` und `events.txt` und gilt
auch offline weiter. Ein Termin löst jeden Tag aus, der als Wort in seinem Titel steht: „Geburtstag Mama“ →
`birthday`, „Urlaub Ostsee“ → `holiday`, „Halloween-Party“ → `halloween`. Jährlich wiederholte Termine gelten jedes
Jahr. Die Uhrzeit kommt per SNTP, sobald
WLAN verbunden ist.

## Embo-Bilder in den Screens (`/ext/embo/ui/`)

Im Anzeigemodus **HD** ersetzen farbige Embo-Bilder die 14 alten Delfin-/Flipper-Bilder der Screens (Gespeichert,
Gelöscht, Erfolg, Warnung, Warten, NFC/RFID/iButton …). Sie liegen als `*.hds` auf der SD-Karte (Kopf `HDS1`,
Breite, Höhe, RGB565 im Panel-Byteformat, dann 8-Bit-Alpha) und werden beim ersten Gebrauch in den PSRAM geladen.
Fehlt eine Datei, zeigt der Screen das geglättete Schwarzweiß-Bild. Erzeugen:

```sh
python3 tools/embo/sprites.py sdcard/embo/ui --hds   # oder ohne --hds: PNG-Vorschau
```

![Embo-Bilder statt Delfin](brand/embo/embo_screens.png)

### Eingebaut (Flash, funktionieren ohne SD-Karte)

| Name | Wann |
|---|---|
| `L1_Tv_128x47` | Leerlauf-Ersatz ohne SD-Animationen |
| `L1_BadBattery_128x47` | Akku schwach |
| `L1_NoSd_128x49` | keine SD-Karte |
| `L0_NoDb_128x51` | SD ohne Datenbank (`/ext/Manifest` fehlt) |
| `L0_SdBad_128x51` | SD-Karte defekt / nicht lesbar |
| `L0_SdOk_128x51` | SD-Karte erkannt |
| `L0_Url_128x51` | Link-Hinweis |
| `L0_NewMail_128x51` | neue Nachricht |

Die Namen sind die alten, weil der Animations-Manager sie im Code anspricht. Inhalt und Bilder sind neu.
Jede eingebaute Animation hat zusätzlich 1-Bit-Bilder (128×64) als Rückfall, falls die Farbebene nicht verfügbar ist.

## Wie das technisch läuft

- **Hintergrundebene (Backdrop):** `furi_hal_display.c` hält einen RGB565-Puffer für das ganze Panel im PSRAM
  (`furi_hal_display_backdrop_get()`). Eine Zeichenfunktion fordert ihn pro Frame mit
  `furi_hal_display_backdrop_request()` an. Beim Commit scheint die Farbebene überall dort durch, wo der
  128×64-Monopuffer leer ist; Text und Sprechblasen der normalen UI liegen darüber. Übertragen wird nur die
  geänderte Fläche (`furi_hal_display_backdrop_mark_dirty()`).
- **Abspielen:** `applications/services/desktop/animations/color_animation.c` dekodiert pro Frame nur die
  Bereiche, die sich gegenüber dem Grundbild ändern.
- **Erkennung:** Eine SD-Animation mit `Width`/`Height` über 255 in `meta.txt` gilt als Farbanimation und lädt
  `frames.tca` statt `frame_N.bm`.

### Format `frames.tca` (TCA2)

Alle Zahlen Little Endian.

```
Header (20 Byte):  "TCA2"  u16 width  u16 height  u16 frame_count  u16 reserved
                   u32 base_offset  u32 base_size
Tabelle:           frame_count × { u32 offset, u32 size, u32 0, u32 0 }
Grundbild:         RLE über width×height Pixel
Frame:             u16 count, count × { u16 x, y, w, h; u32 len }, danach die RLE-Daten der Bereiche
RLE (u16-Pixel):   Byte c < 0x80 → c+1 Pixel folgen wörtlich
                   Byte c ≥ 0x80 → das nächste Pixel wird (c−0x80)+3-mal wiederholt
```

Pixel sind RGB565 in der Byte-Reihenfolge des Panels (vertauscht). Das Grundbild ist pro Pixel der häufigste
Wert über alle Frames; ein Frame enthält bis zu 32 Rechtecke mit den Abweichungen.

### Beispiel `meta.txt`

```
Filetype: Flipper Animation
Version: 1

Width: 320
Height: 170
Passive frames: 24
Active frames: 0
Frames order: 0 1 2 … 23
Active cycles: 0
Frame rate: 8
Duration: 900
Active cooldown: 0

Bubble slots: 0
```

## Eigene Animationen bauen

Der Generator liegt in [`tools/embo/`](../tools/embo) (Python 3, Pillow, NumPy, SciPy, Schrift DejaVu Sans Bold):

| Datei | Inhalt |
|---|---|
| `lib3.py` | Zeichenfläche mit 4× Supersampling, Umrisse und Schattierung per Maske, RGB565 mit Dithering |
| `coon.py` | die Figur `raccoon()` (Blinzeln, Blick, Ohren, Schwanz, Mund, Arme, Kopfneigung …) |
| `props.py` | Requisiten: Sprechblase, Nachthimmel, Zimmer, Schreibtisch, Pflanzen, Noten, Funkwellen |
| `scenes.py` | die Szenen |
| `scenes2.py` | Tageszeit-, Jahreszeit- und Anlass-Szenen mit Mütze, Schal, Partyhut, Feuerwerk … |
| `sprites.py` | Embo-Bilder für die Screens (`/ext/embo/ui/*.hds`) |
| `produce.py` | Liste `SCENES` und paralleles Rendern nach `out/frames` |
| `tca.py` | TCA2-Encoder und Referenz-Decoder |
| `pack.py` | schreibt `sdcard/embo/*`, `manifest.txt`, die C-Assets in `components/desktop/animations/` und GIF-Vorschauen |

```sh
cd tools/embo
python3 produce.py        # rendert alle Frames (ca. 2 Min. mit 4 Kernen)
python3 pack.py           # packt SD-Ordner, Manifest, eingebaute Assets und GIFs
```

Neue Szene: Funktion in `scenes.py` schreiben, Eintrag in `SCENES` (`produce.py`) ergänzen, beide Skripte laufen
lassen und die Firmware neu bauen, falls sich eingebaute Animationen geändert haben. Eingebaute Animationen kosten
Flash (heute ca. 1,5 MB), SD-Animationen nicht.
