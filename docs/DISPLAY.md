# Display, Farbprofile und Menü-Icons (T-Embed)

Der Flipper-Port zeichnet die Oberfläche wie das Original als 128×64-Bild in zwei Farben. Auf dem
320×170-Farbdisplay des T-Embed wird dieses Bild vergrößert und eingefärbt. Alle Einstellungen dazu findest du unter
**Settings → Theme** (seit 2.7; vorher Sound & Display).

> Die Bilder auf dieser Seite sind Vorschauen. Sie werden aus den echten Firmware-Grafiken mit derselben
> Skalierungs- und Farbberechnung wie auf dem Gerät erzeugt. Die Menüschrift ist darin eine Ersatzschrift.

## Menu Look: native 16-Bit-Menüs

Seit 2.0.0-dh14 zeichnet der T-Embed das **Hauptmenü, alle Untermenüs und alle Einstellungslisten direkt in
16-Bit-Farbe** auf das 320×170-Display. Die Schrift ist IBM Plex Sans (wie in der PC-App) mit Kantenglättung und
Umlauten, die Icons sind farbig und passen sich dem Farbprofil an. Bei Einstellungen zeigt die gewählte Zeile
‹ Wert ›, so siehst du, dass du mit dem Drehrad blättern kannst.

Alle übrigen Screens behalten die Flipper-Grafik, stehen aber auf dem Farbverlauf des Profils.

![Native Menüs](display/native-menues.png)
![Farb-Icons](display/farb-icons.png)

Umschalten: **Settings → Theme → Menu Look** (*Native* oder *Classic*). Der Farbverlauf unter den übrigen
Screens erscheint nur bei *Screen Scaling: Smooth*.

## Color Profile

Mit einem Profil setzt du Hintergrund und Vordergrund in einem Schritt. Es gibt 12 Profile: *Classic* (das
bisherige Schwarz auf Orange), die acht Profile der Desktop-App *Embo Zero Studio* (T-Embed, N8 Night,
Ocean, Aurora, Ember, Violet, Graphite, Daylight) sowie *Terminal*, *Retro LCD* und *Contrast*.

![Farbprofile](display/farbprofile.png)

- Wählst du danach **UI Background** oder **UI Foreground** einzeln, zeigt das Profil *Custom* an.
- *Spectrum* (Farbverlauf) und eine eigene Farbe über den Farbwähler (*Custom*) gibt es weiterhin.
- Deine bisherigen Einstellungen bleiben beim Update erhalten.

## Screen Scaling

| Modus | Wirkung |
|---|---|
| **HD** (Standard) | Jeder Screen wird direkt in 320×170 gezeichnet: Schrift in IBM Plex Sans / JetBrains Mono, Linien, Kreise und Rahmen geglättet, Tasten und Scrollbalken in eigener HD-Form, Embo-Farbbilder statt Delfin (siehe [EMBO.md](EMBO.md)). Was keine HD-Form hat (App-eigene Schriften und Bilder), wird geglättet hochskaliert. |
| **Smooth** | Das Bild füllt das Display. Die Kanten werden mit Zwischentönen geglättet, sodass alle Linien gleich breit wirken. |
| **Sharp 2x** | Jeder Flipper-Pixel wird genau 2×2 Display-Pixel groß und bleibt gestochen scharf. Das Bild ist mit 256×128 kleiner und hat einen Rand. |
| **Classic** | Die bisherige Darstellung: bildfüllend, aber jeder Pixel ist 2 oder 3 Display-Pixel breit. |

![Skalierung im Vergleich](display/skalierung.png)

## Flüssige Darstellung

- Das Display bekommt nur noch den Bereich, der sich seit dem letzten Bild geändert hat. Ein volles Bild sind rund
  97 KB auf dem SPI-Bus, den sich das Display mit SD-Karte, CC1101 und nRF24 teilt. Animationen, Cursor und blinkende
  Symbole kosten dadurch nur noch einen Bruchteil davon.
- Während die Oberfläche zeichnet, läuft die CPU mit 240 MHz. Im Leerlauf geht sie auf 80 MHz zurück und spart Strom.
- Wechselst du die Farben (Profil, Spectrum), wird sofort der ganze Bildschirm neu eingefärbt.

## Hauptmenü-Icons

Die Icons im Hauptmenü sind im Stil des neuen Logos gezeichnet: geschlossene Konturen mit runden Ecken,
1-Pixel-Striche und Pixeltreppen. Die Funk-Icons (Sub-GHz, NFC, Infrared, 125 kHz) zeigen eine kleine
Wellen-Animation.

![Neue Menü-Icons](display/menue-icons-entwurf.png)
![Menü auf dem Gerät](display/menue-neu-auf-geraet.png)

Die Pixel-Quellen liegen in `docs/brand/menu-icons/icons_14px.py`.

## Farbanimationen (Embo)

Die Leerlauf-Animationen zeigen Embo in voller Farbe und in 320×170. Dafür gibt es eine Hintergrundebene
(Backdrop) im PSRAM, die beim Commit überall dort durchscheint, wo die normale 128×64-Oberfläche nichts
zeichnet. Text, Uhr und Statusleiste bleiben darüber gut lesbar, die Farbprofile färben weiterhin die Schrift.
Sobald man ein Menü öffnet, schaltet das Display ohne Übergang zurück auf die normale Darstellung.
Details und Dateiformat: [EMBO.md](EMBO.md).

## Für Entwickler

- Native UI: `components/gui/native_ui/` (`nui.c` Zeichnen, `nui_list.c` Listen, `nui_screen.c` Anbindung an die
  Backdrop-Ebene von `furi_hal_display`). Schrift- und Icon-Daten erzeugt `tools/native_ui/gen_assets.py`.
  Eine View ruft `nui_screen_begin()` auf, zeichnet mit `nui_*` und lässt den Mono-Canvas leer.

- `components/furi_hal/furi_hal_display.c`: Teil-Updates (Dirty-Rect), Scale-Modi
  (`furi_hal_display_set_scale_mode()`), Farb-Dedup.
- Profile: `ui_profile_value[]` in `components/notification/notification.c`. Ein Profil wird in den bestehenden
  Feldern `ui_color_index`/`ui_fg_color_index` ab Index 32 gespeichert, damit sich das Settings-Format nicht ändert.
  Der Scale-Modus liegt in `/int/.display_scale.settings`.
- Farbebene: `furi_hal_display_backdrop_get()` / `_mark_dirty()` / `_request()` in `furi_hal_display.c`,
  Wiedergabe in `applications/services/desktop/animations/color_animation.c`.
