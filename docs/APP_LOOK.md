# App-Look „Akzentleiste“ (alle Apps im Embo-Stil)

Daniel wählte am 17.12.2026 aus drei Entwürfen die Variante **A Akzentleiste**: Jede App bekommt eine eigene,
gedeckte Akzentfarbe passend zu Embo und dem Logo. Schlicht, etwas farbiger, nicht verspielt.

![Vorher / nachher](display/app-look/vorher-nachher.png)

## Was sich ändert (HD-Anzeige, Menü-Look an)

- **Gefüllte Flächen und Rahmen** einer App (Auswahlbalken, Softkeys, Eingabefelder, Bildlaufleiste,
  Fortschrittsbalken, Tasten) erscheinen in der Akzentfarbe der App, invertierter Text darauf dunkel.
- **Text und Linien** sind warmweiß (`#F3EDE4`) statt in der Profilfarbe; auf hellen Profilen fast schwarz.
- **Akzentleiste:** 3 Pixel am linken Rand in der App-Farbe (im Rand außerhalb des 128×64-Bildes).
- **Native Listen** (Submenü, Einstellungslisten) nehmen die Akzentfarbe für die Auswahl.
- Hintergrund und Profil-Verlauf bleiben wie eingestellt. Desktop und Hauptmenü behalten die Profilfarbe.
- Aus: Einstellungen → Sound & Display → Menu Look (dann klassisch wie bisher).

## Farben

| Bereich | Farbe | | Bereich | Farbe |
|---|---|---|---|---|
| Sub-GHz, Einstellungen, Rest | `#F28C28` Embo-Orange | | Bluetooth, USB, nRF24 | `#5492EC` |
| NFC | `#34B8A8` Petrol | | WLAN, ESP | `#68BE6E` |
| 125 kHz RFID, iButton | `#A080DC` | | GPIO, Werkzeuge, Debug, Medien | `#E0B640` |
| Infrarot | `#E8604C` | | Spiele | `#DC6EA0` |

Zuordnung: zuerst der SD-Ordner der App (`/ext/apps/<Kategorie>/…`, also `fap_category`), sonst die appid
(Präfixe wie `nfc`, `ble`, `wifi`). Damit ziehen alle SD-Apps ohne Änderung mit.

## Technik

- `components/gui/hd_canvas/hdc.c`: neben der Abdeckungsmaske eine **Akzentmaske** (1 Byte/Pixel): `hdc_box`,
  `hdc_rbox`, `hdc_frame`, `hdc_rframe` setzen sie, Text, Linien und Bilder löschen sie (`hdc_accent_mask()`).
- `components/furi_hal/furi_hal_display.c`: `furi_hal_display_hd_set_theme(mask, on, ink, accent)` vor
  `commit_hd`; gemischt wird mit einer zweiten Farbtabelle, Teil-Updates vergleichen auch die Maske.
- `components/gui/hd_canvas/hdc_app.c`: Farbwahl (`hdc_app_theme_begin/end`, vom Loader beim App-Start/-Ende),
  `hdc_app_theme_commit()` aus `canvas_commit`.
- **Native HD-Zeichnung für Apps** (für FAPs exportiert): `hdc_app_surface_begin/end` gibt die 320×170-Farbebene mit
  den Farben des Looks, dazu `hdc_app_fill`, `_fill_round`, `_vgrad`, `_text` (Schriften Tiny/Mono = JetBrains Mono,
  Small/Body/Title = IBM Plex Sans), `_rgb`, `_mix`, `hdc_app_theme_set_rgb`. Erste Nutzerin: SDR-App
  (Spektrum, Protokoll-Scanner, docs/SDR.md). Schriften: `tools/native_ui/gen_app_fonts.py`.
- PC-Vorschau: `tools/native_ui/hd_host` (`make && ./hdhost`, dann `python3 comp_theme.py bild.png`).
