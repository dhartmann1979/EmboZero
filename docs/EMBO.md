# Embo – das Maskottchen der Firmware

<p align="center"><img src="brand/embo/figur.png" alt="Embo, der Waschbär" width="420"></p>

**Embo** ist der Waschbär, der im T-Embed den Flipper-Delfin ersetzt. Die Firmware heißt ebenfalls Embo
(Einstellungen → About: „Embo Firmware by Tafkardarso“). Embo ist grau mit dunkler Maske, cremefarbenem Gesicht,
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

### Leerlauf (SD-Karte, `/ext/dolphin/`)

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
Duration: 3600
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
| `produce.py` | Liste `SCENES` und paralleles Rendern nach `out/frames` |
| `tca.py` | TCA2-Encoder und Referenz-Decoder |
| `pack.py` | schreibt `sdcard/dolphin/*`, `manifest.txt`, die C-Assets in `components/desktop/animations/` und GIF-Vorschauen |

```sh
cd tools/embo
python3 produce.py        # rendert alle Frames (ca. 40 s mit 4 Kernen)
python3 pack.py           # packt SD-Ordner, Manifest, eingebaute Assets und GIFs
```

Neue Szene: Funktion in `scenes.py` schreiben, Eintrag in `SCENES` (`produce.py`) ergänzen, beide Skripte laufen
lassen und die Firmware neu bauen, falls sich eingebaute Animationen geändert haben. Eingebaute Animationen kosten
Flash (heute ca. 1,5 MB), SD-Animationen nicht.
