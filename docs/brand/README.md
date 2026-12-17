# Marke: T-Embed Flipper Zero mit Embo

Eigenes Design für den Fork, kein offizielles Flipper-Logo. Maskottchen ist **Embo**, der Waschbär
(statt des Flipper-Delfins, siehe [EMBO.md](../EMBO.md)).

| Datei | Inhalt |
|---|---|
| `banner.svg/.png`, `banner-1280.png` | Banner „T-Embed · Flipper Zero ESP32 Port“, Embo im Display |
| `studio/banner*` | Banner der App „T-Embed Flipper Zero Studio“ |
| `studio/studio-icon*.svg/.png`, `studio/favicon*` | App-Symbol: Embo über dem T-Embed, klein (16–32 px) nur der Kopf |
| `iconset/` | dasselbe Symbol als PNG 16–1024, `.ico`, `.icns`, SVG |
| `embo/` | Embo freigestellt (`embo-freigestellt.png`, `embo-kopf*.png`), Animations-Vorschauen, T-Embed-Bilder |
| `banner-basis.svg`, `studio/banner-basis.svg` | Banner ohne Embo (Vorlage für den Generator) |

Neu erzeugen: `python3 tools/brand/embo_brand.py`, danach `cd studio && tool/icons.sh`.
Embo freistellen (falls die Figur in `tools/embo` geändert wird): `python3 tools/brand/embo_matte.py`
(rendert zweimal auf Schwarz und Weiß und berechnet daraus den Alphakanal; dauert einige Minuten).
