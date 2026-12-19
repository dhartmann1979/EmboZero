#!/usr/bin/env python3
"""Setzt die PPM-Screens von n8shots zu PNGs (2x, mit T-Embed-Rahmen) und einer Übersicht zusammen.
    python3 sheet.py <ppm-dir> <out-dir> [Titel]"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

src, out = Path(sys.argv[1]), Path(sys.argv[2])
title = sys.argv[3] if len(sys.argv) > 3 else "Embo Zero · HD-Oberfläche im N8schicht-Design"
out.mkdir(parents=True, exist_ok=True)
F = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
def font(n):
    try: return ImageFont.truetype(F, n)
    except OSError: return ImageFont.load_default()
CAP = {
    "01_hauptmenue_liste": "Hauptmenü als Liste", "01b_hauptmenue_liste_nfc": "Liste, NFC gewählt",
    "02_hauptmenue_kacheln": "Hauptmenü als Kacheln", "03_einstellungen_farbprofil": "Einstellungen: Farbprofil",
    "04_dialog": "Dialog mit Glas-Knöpfen", "05_dateibrowser": "Dateibrowser", "06_app_empfang": "App: Sub-GHz-Empfang",
    "07_frequenzanalyse": "App: Frequenzanalyse", "08_statusleiste": "Statusleiste mit allen Symbolen", "09_zahleneingabe": "Zahleneingabe (neu in HD)", "10_datum_uhrzeit": "Datum und Uhrzeit (neu in HD)",
}
shots = sorted(src.glob("*.ppm"))
tiles = []
for p in shots:
    im = Image.open(p).convert("RGB").resize((640, 340), Image.NEAREST)
    # T-Embed-Rahmen: dunkles Gehäuse mit runden Ecken
    fr = Image.new("RGBA", (680, 380), (0, 0, 0, 0))
    d = ImageDraw.Draw(fr)
    d.rounded_rectangle((0, 0, 679, 379), 34, fill=(24, 30, 52, 255), outline=(201, 220, 255, 70), width=2)
    fr.paste(im, (20, 20))
    fr.save(out / f"{p.stem}.png")
    tiles.append((p.stem, fr))
cols = 2
cw, ch = 700, 430
rows = (len(tiles) + cols - 1) // cols
sheet = Image.new("RGB", (cols * cw + 40, rows * ch + 110), (7, 11, 23))
dr = ImageDraw.Draw(sheet)
for y in range(sheet.height):  # Nachthimmel
    t = y / sheet.height
    dr.line([(0, y), (sheet.width, y)], fill=(int(7 + 22 * t), int(11 + 5 * t), int(23 + 50 * t)))
dr.text((32, 30), title, font=font(36), fill=(245, 247, 251))
for k, (stem, fr) in enumerate(tiles):
    x, y = 20 + (k % cols) * cw, 100 + (k // cols) * ch
    sheet.paste(fr, (x + 10, y), fr)
    dr.text((x + 14, y + 388), CAP.get(stem, stem), font=font(22), fill=(201, 220, 255))
sheet.save(out / "uebersicht.png")
print(len(tiles), "Screens →", out)
