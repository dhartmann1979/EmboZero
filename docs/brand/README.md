# Marke: Embo Zero mit Embo

## Seit 2.6: N8schicht-Design (`n8/`)

Embo Zero gehört zur N8schicht-Familie und nutzt deren Logo-Set: Nachthimmel-Plakette, Mondsichel, „N8“ und
Produkt-Pille, gebaut mit demselben Generator wie alle N8-Systeme (`tools/brand/n8logos/n8make.py`, `n8brand.py`)
und eigenen Symbolen (T-Embed mit Embo, Studio-Monitor, Embo als Vektor).

| Datei | Inhalt |
|---|---|
| `n8/banner.svg/.png`, `banner-640.png` | Banner 1280×400 (README, Releases, Portal) |
| `n8/embozero.*`, `embozero-logo.*`, `-mini.*`, `-symbol.svg` | Firmware: App-Symbol 512, breites Logo 1200×360, Mini-Plakette, Symbol |
| `n8/embostudio.*` | Embo Zero Studio (auch Quelle der App-Symbole, `studio/tool/icons.sh`) |
| `n8/embo.*` | Maskottchen Embo als Vektor |
| `n8/web/`, `n8/web-studio/` | Favicon (16/32/48), Apple-Touch-Icon, 192/512, `site.webmanifest` |
| `n8/iconset/` | 15 Funktions-Symbole (Sub-GHz, NFC, RFID …) in 32/64/128/256 px + SVG, `uebersicht.png` |

Neu erzeugen: `python3 tools/brand/n8logos/embo_n8.py`, danach `cp docs/brand/n8/embostudio.svg studio/assets/brand/studio-icon.svg`,
`cp docs/brand/n8/embostudio-mini.svg studio/assets/brand/studio-icon-small.svg` und `cd studio && tool/icons.sh`.

## Bis 2.5: Embo-Logo (Archiv)

Eigenes Design für Embo Zero, kein offizielles Flipper-Logo. Maskottchen ist **Embo**, der Waschbär
(statt des Flipper-Delfins, siehe [EMBO.md](../EMBO.md)).

| Datei | Inhalt |
|---|---|
| `banner.svg/.png`, `banner-1280.png` | Banner „Embo Zero“, Embo im Display |
| `studio/banner*` | Banner der App „Embo Zero Studio“ |
| `studio/studio-icon*.svg/.png`, `studio/favicon*` | App-Symbol: Embo über dem T-Embed, klein (16–32 px) nur der Kopf |
| `iconset/` | dasselbe Symbol als PNG 16–1024, `.ico`, `.icns`, SVG |
| `embo/` | Embo freigestellt (`embo-freigestellt.png`, `embo-kopf*.png`), Animations-Vorschauen, T-Embed-Bilder |
| `banner-basis.svg`, `studio/banner-basis.svg` | Banner ohne Embo (Vorlage für den Generator) |

Neu erzeugen: `python3 tools/brand/embo_brand.py`, danach `cd studio && tool/icons.sh`.
Embo freistellen (falls die Figur in `tools/embo` geändert wird): `python3 tools/brand/embo_matte.py`
(rendert zweimal auf Schwarz und Weiß und berechnet daraus den Alphakanal; dauert einige Minuten).
