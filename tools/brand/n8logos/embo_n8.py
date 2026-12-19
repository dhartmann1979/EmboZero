#!/usr/bin/env python3
"""Embo Zero im N8schicht-Design: Logo-Satz, App-/Web-Symbole und Funktions-Iconset.

    python3 tools/brand/n8logos/embo_n8.py

Baut auf dem gemeinsamen N8schicht-Logo-Generator auf (n8make.py / n8brand.py, 1:1 aus
adn-frn-server/tools/n8logos): Nachthimmel-Plakette, Mondsichel, Sterne, „N8“, Produkt-Pille.
Ausgabe nach docs/brand/n8/:
  embozero.svg|png, embozero-logo.svg|png, embozero-symbol.svg, embozero-mini.svg   (Firmware)
  embostudio.*                                                                         (Embo Zero Studio)
  embo.*                                                                               (Maskottchen Embo)
  banner.svg|png        Banner 1280x400 im N8-Stil (README, Releases, Portal)
  web/                  favicon.ico, favicon-16/32, apple-touch-icon, icon-192/512, site.webmanifest
  iconset/<id>.svg|png  Funktions-Symbole (Sub-GHz, NFC, RFID …) als N8-Mini-Plaketten 128 px
  iconset/uebersicht.png
Braucht rsvg-convert (librsvg2-bin) und Pillow.
"""
from __future__ import annotations

import io
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import n8make as M  # noqa: E402

ROOT = HERE.parents[2]
OUT = ROOT / "docs" / "brand" / "n8"
FONT = M.FONT

# ---- Embo, der Waschbär, als Vektor (um 0,0, ca. 130 px breit) -------------------------------------------------
EMBO_FACE = '''<g>
      <path d="M-58 -22 L-50 -66 L-14 -44 Z" fill="#5d6680" stroke="#c9dcff" stroke-width="4" stroke-linejoin="round"/>
      <path d="M58 -22 L50 -66 L14 -44 Z" fill="#5d6680" stroke="#c9dcff" stroke-width="4" stroke-linejoin="round"/>
      <path d="M-48 -30 L-46 -56 L-24 -42 Z" fill="#232a48"/><path d="M48 -30 L46 -56 L24 -42 Z" fill="#232a48"/>
      <ellipse cx="0" cy="2" rx="62" ry="52" fill="#9aa4bd" stroke="#c9dcff" stroke-width="4"/>
      <path d="M-50 -14 Q-28 -34 -6 -20 L6 -20 Q28 -34 50 -14 Q30 -26 6 -12 L-6 -12 Q-30 -26 -50 -14Z" fill="#eef2fb"/>
      <path d="M-58 4 Q-34 -24 -6 -6 L6 -6 Q34 -24 58 4 Q40 26 10 12 L-10 12 Q-40 26 -58 4Z" fill="#1b2140"/>
      <path d="M0 -50 L-7 -14 L7 -14 Z" fill="#4a5374"/>
      <circle cx="-26" cy="0" r="11" fill="#ffd60a"/><circle cx="26" cy="0" r="11" fill="#ffd60a"/>
      <circle cx="-25" cy="1" r="5.5" fill="#0c1230"/><circle cx="27" cy="1" r="5.5" fill="#0c1230"/>
      <circle cx="-28" cy="-3" r="2.4" fill="#fff"/><circle cx="24" cy="-3" r="2.4" fill="#fff"/>
      <ellipse cx="0" cy="30" rx="30" ry="21" fill="#eef2fb"/>
      <ellipse cx="0" cy="20" rx="9" ry="6" fill="#0c1230"/>
      <path d="M-11 34 Q0 42 11 34" fill="none" stroke="#0c1230" stroke-width="3.5" stroke-linecap="round"/>
    </g>'''

M.G["embo"] = EMBO_FACE
# T-Embed (Querformat): Gehäuse, Display mit Embo, Drehrad mit LED
M.G["tembed"] = f'''<rect x="-70" y="-40" width="140" height="80" rx="40" fill="#1f2a5a" stroke="#c9dcff" stroke-width="5"/>
      <rect x="-56" y="-27" width="74" height="54" rx="8" fill="#0a84ff"/>
      <rect x="-56" y="-27" width="74" height="54" rx="8" fill="url(#pill)" opacity="0.35"/>
      <g transform="translate(-19 3) scale(0.36)">{EMBO_FACE}</g>
      <circle cx="42" cy="0" r="21" fill="#0c1230" stroke="#9fb7e8" stroke-width="4"/>
      <circle cx="42" cy="0" r="13" fill="none" stroke="#9fb7e8" stroke-width="2" stroke-dasharray="3 4" opacity="0.7"/>
      <circle cx="42" cy="0" r="6.5" fill="#ff9f0a"/>'''
# Studio: Monitor, davor der T-Embed mit Kabel
M.G["studio"] = f'''<rect x="-66" y="-62" width="118" height="82" rx="10" fill="#1f2a5a" stroke="#c9dcff" stroke-width="5"/>
      <rect x="-56" y="-52" width="98" height="62" rx="5" fill="#0a84ff"/>
      <path d="M-48 -14 L-34 -14 L-28 -34 L-18 4 L-10 -26 L-2 -8 L8 -20 L16 -14 L34 -14" fill="none" stroke="#ffd60a" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/>
      <path d="M-14 20 L-20 36 L20 36 L14 20" fill="#9fb7e8"/>
      <g transform="translate(34 42) scale(0.42)"><rect x="-70" y="-40" width="140" height="80" rx="40" fill="#1f2a5a" stroke="#c9dcff" stroke-width="9"/>
        <rect x="-56" y="-27" width="74" height="54" rx="8" fill="#ff9f0a"/><circle cx="42" cy="0" r="18" fill="#0c1230" stroke="#9fb7e8" stroke-width="6"/></g>'''

#        id            Titel                Untertitel                                   Glyphe    Pille          Pillenfarben
SET = [
    ("embozero",   "Embo Zero",          "Firmware für den LilyGo T-Embed",          "tembed", "EMBO ZERO",   ("#ff9f0a", "#bf5af2")),
    ("embostudio", "Embo Zero Studio",   "Flashen · SD · Apps · Fernbedienung",      "studio", "STUDIO",      ("#0a84ff", "#ff9f0a")),
    ("embo",       "Embo",               "Das Maskottchen von Embo Zero",            "embo",   "EMBO",        ("#ff9f0a", "#ffd60a")),
]

# ---- Funktions-Iconset (N8-Mini-Plaketten, Farbe = Akzent der App im Gerät) -----------------------------------
ICON_GLYPHS = {
    "subghz": ('Sub-GHz', ("#f28c28", "#ff9f0a"), '''<path d="M0 -6 L-26 66 M0 -6 L26 66 M-15 34 L15 34" stroke="#c9dcff" stroke-width="9" stroke-linecap="round" fill="none"/>
      <circle cx="0" cy="-12" r="13" fill="#f28c28"/>
      <g fill="none" stroke="#f28c28" stroke-width="9" stroke-linecap="round"><path d="M-28 -40 A40 40 0 0 0 -28 16"/><path d="M28 -40 A40 40 0 0 1 28 16"/>
      <path d="M-50 -60 A70 70 0 0 0 -50 36" opacity="0.6"/><path d="M50 -60 A70 70 0 0 1 50 36" opacity="0.6"/></g>'''),
    "nfc": ('NFC', ("#34b8a8", "#5ac8fa"), '''<rect x="-48" y="-50" width="84" height="100" rx="16" fill="#123a3a" stroke="#34b8a8" stroke-width="8"/>
      <path d="M-24 26 L-24 -26 L12 26 L12 -26" fill="none" stroke="#eef2fb" stroke-width="10" stroke-linecap="round" stroke-linejoin="round"/>
      <g fill="none" stroke="#34b8a8" stroke-width="8" stroke-linecap="round"><path d="M50 -22 A30 30 0 0 1 50 22"/><path d="M64 -38 A50 50 0 0 1 64 38" opacity="0.6"/></g>'''),
    "rfid": ('125 kHz RFID', ("#a080dc", "#bf5af2"), '''<rect x="-58" y="-58" width="116" height="116" rx="18" fill="none" stroke="#a080dc" stroke-width="8"/>
      <rect x="-38" y="-38" width="76" height="76" rx="12" fill="none" stroke="#a080dc" stroke-width="8" opacity="0.8"/>
      <rect x="-18" y="-18" width="36" height="36" rx="7" fill="#eef2fb"/><circle r="8" fill="#ff453a"/>'''),
    "ir": ('Infrarot', ("#e8604c", "#ff9f0a"), '''<rect x="-28" y="-36" width="56" height="104" rx="14" fill="#3a1f2a" stroke="#e8604c" stroke-width="7"/>
      <circle cx="0" cy="-14" r="9" fill="#ff453a"/><g fill="#eef2fb"><circle cx="-11" cy="14" r="6"/><circle cx="11" cy="14" r="6"/><circle cx="-11" cy="34" r="6"/><circle cx="11" cy="34" r="6"/></g>
      <g fill="none" stroke="#e8604c" stroke-width="7" stroke-linecap="round"><path d="M-18 -54 A26 26 0 0 1 18 -54"/><path d="M-32 -70 A46 46 0 0 1 32 -70" opacity="0.6"/></g>'''),
    "ibutton": ('iButton', ("#a080dc", "#5e5ce6"), '''<circle cx="0" cy="-14" r="40" fill="#2a2450" stroke="#a080dc" stroke-width="8"/><circle cx="0" cy="-14" r="20" fill="#eef2fb"/>
      <path d="M0 26 L0 50 M-26 60 L26 60" stroke="#a080dc" stroke-width="9" stroke-linecap="round"/>'''),
    "badusb": ('Bad USB', ("#5492ec", "#0a84ff"), '''<rect x="-20" y="-70" width="40" height="34" rx="6" fill="none" stroke="#9fb7e8" stroke-width="7"/>
      <rect x="-46" y="-38" width="92" height="96" rx="20" fill="#1f3a6a" stroke="#5492ec" stroke-width="7"/>
      <circle cx="-18" cy="0" r="10" fill="#ff453a"/><circle cx="18" cy="0" r="10" fill="#ff453a"/><rect x="-20" y="26" width="40" height="9" rx="4" fill="#ff453a"/>'''),
    "u2f": ('U2F', ("#5492ec", "#30d158"), '''<circle cx="-26" cy="-26" r="30" fill="none" stroke="#5492ec" stroke-width="10"/><circle cx="-26" cy="-26" r="9" fill="#ff453a"/>
      <path d="M-4 -4 L56 56 M30 30 L44 16 M44 44 L58 30" stroke="#5492ec" stroke-width="10" stroke-linecap="round"/>'''),
    "gpio": ('GPIO', ("#e0b640", "#ffd60a"), '''<rect x="-44" y="-44" width="88" height="88" rx="10" fill="#3a3214" stroke="#e0b640" stroke-width="7"/>
      <g stroke="#e0b640" stroke-width="7" stroke-linecap="round"><path d="M-26 -46 V-66 M0 -46 V-66 M26 -46 V-66 M-26 46 V66 M0 46 V66 M26 46 V66"/></g>
      <circle cx="-24" cy="-24" r="8" fill="#ff453a"/>'''),
    "ble": ('Bluetooth', ("#5492ec", "#5ac8fa"), '''<path d="M-28 -30 L30 26 L0 56 L0 -56 L30 -26 L-28 30" fill="none" stroke="#5ac8fa" stroke-width="10" stroke-linecap="round" stroke-linejoin="round"/>'''),
    "wifi": ('WLAN', ("#68be6e", "#30d158"), '''<g fill="none" stroke="#68be6e" stroke-width="11" stroke-linecap="round"><path d="M-64 -10 A92 92 0 0 1 64 -10"/><path d="M-42 14 A60 60 0 0 1 42 14"/><path d="M-20 38 A28 28 0 0 1 20 38"/></g>
      <circle cx="0" cy="58" r="10" fill="#eef2fb"/>'''),
    "sdr": ('SDR', ("#f28c28", "#bf5af2"), '''<rect x="-64" y="-50" width="128" height="100" rx="14" fill="#141a3a" stroke="#c9dcff" stroke-width="5"/>
      <path d="M-54 30 L-40 20 L-30 26 L-20 -10 L-12 14 L-2 -36 L8 10 L18 -4 L28 22 L40 12 L54 26" fill="none" stroke="#ffd60a" stroke-width="6" stroke-linecap="round" stroke-linejoin="round"/>
      <rect x="-54" y="36" width="108" height="6" rx="3" fill="url(#pill)"/>'''),
    "apps": ('Apps', ("#dc6ea0", "#bf5af2"), '''<g><rect x="-58" y="-58" width="50" height="50" rx="12" fill="#ff9f0a"/><rect x="8" y="-58" width="50" height="50" rx="12" fill="#ff453a"/>
      <rect x="-58" y="8" width="50" height="50" rx="12" fill="#5ac8fa"/><rect x="8" y="8" width="50" height="50" rx="12" fill="#dc6ea0"/></g>'''),
    "archive": ('Archiv', ("#ffd60a", "#ff9f0a"), '''<path d="M-62 -40 L-62 52 L62 52 L62 -28 L-4 -28 L-18 -46 L-56 -46 Z" fill="#ffd60a" stroke="#c9dcff" stroke-width="5" stroke-linejoin="round"/>
      <rect x="-62" y="-18" width="124" height="70" rx="8" fill="#ff9f0a"/>'''),
    "settings": ('Einstellungen', ("#8e8e93", "#5ac8fa"), '''<g fill="#c9dcff"><circle r="40"/>''' + ''.join(
        f'<rect x="-11" y="-62" width="22" height="30" rx="5" transform="rotate({a})"/>' for a in range(0, 360, 45)) +
        '''</g><circle r="16" fill="#0c1230"/>'''),
    "embo": ('Embo', ("#ff9f0a", "#ffd60a"), EMBO_FACE),
}


def badge(gid: str, title: str, cols, glyph: str) -> str:
    """N8-Mini-Plakette 128 px mit eigener Glyphe (wie mini() im N8-Generator)."""
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" role="img" aria-label="{title}">
  <!-- Embo Zero im N8schicht-Design: {gid} (tools/brand/n8logos/embo_n8.py) -->
  <defs><linearGradient id="sky" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#14204a"/><stop offset="0.55" stop-color="#0c1230"/><stop offset="1" stop-color="#251055"/></linearGradient>
    <linearGradient id="pill" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="{cols[0]}"/><stop offset="1" stop-color="{cols[1]}"/></linearGradient>
    <linearGradient id="moon" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff3b0"/><stop offset="1" stop-color="#ff9f0a"/></linearGradient>
    <clipPath id="b"><rect width="128" height="128" rx="30"/></clipPath></defs>
  <rect width="128" height="128" rx="30" fill="url(#sky)"/>
  <g clip-path="url(#b)"><rect y="114" width="128" height="14" fill="url(#pill)"/>
    <g fill="#fff"><circle cx="104" cy="16" r="1.6" opacity="0.8"/><circle cx="116" cy="34" r="1.1" opacity="0.6"/><circle cx="14" cy="92" r="1.2" opacity="0.5"/></g></g>
  <path d="M24 14 a14 14 0 1 0 12 22 a11 11 0 1 1 -12 -22z" fill="url(#moon)"/>
  <g transform="translate(68 64) scale(0.6)">{glyph}</g>
</svg>
'''


def banner() -> str:
    """Breites Banner 1280x400 für README, Release und Portal."""
    defs = M.DEFS.format(c1="#ff9f0a", c2="#bf5af2", clip='<clipPath id="badge"><rect width="1280" height="400" rx="40"/></clipPath>')
    stars = "".join(f'<circle cx="{x}" cy="{y}" r="{r}" opacity="{o}"/>' for x, y, r, o in [
        (520, 50, 3, .9), (760, 34, 2.2, .7), (1030, 64, 2.6, .8), (1210, 140, 2, .6), (660, 360, 1.8, .5), (880, 110, 1.6, .6),
        (300, 40, 2, .7), (90, 330, 2, .5), (1180, 330, 1.8, .5), (450, 120, 1.4, .5)])
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1280 400" role="img" aria-label="Embo Zero – Die N8schicht">
  <!-- Embo Zero Banner im N8schicht-Design (tools/brand/n8logos/embo_n8.py) -->
  {defs}
  <rect width="1280" height="400" rx="40" fill="url(#sky)"/>
  <g clip-path="url(#badge)"><circle cx="220" cy="150" r="380" fill="url(#glow)"/><g fill="#fff">{stars}
    <path d="M980 30 l4 11 11 4 -11 4 -4 11 -4 -11 -11 -4 11 -4z" opacity="0.95"/></g>
    <path d="M0 360 Q640 310 1280 360 L1280 400 L0 400z" fill="#070a1c" opacity="0.6"/></g>
  <g transform="translate(40 20) scale(0.7)"><circle cx="142" cy="146" r="78" fill="url(#moon)" mask="url(#crescent)"/></g>
  <g transform="translate(330 236) scale(2.2)">{M.G["tembed"]}</g>
  <g transform="translate(500 84) scale(0.5)">{M.ANTENNA}</g>
  <line x1="600" y1="80" x2="600" y2="320" stroke="#c9dcff" stroke-opacity="0.25" stroke-width="3"/>
  <text x="640" y="118" font-family="{FONT}" font-weight="800" font-size="26" letter-spacing="6" fill="#ffd60a">DIE N8SCHICHT · T-EMBED CC1101</text>
  <text x="636" y="214" font-family="{FONT}" font-weight="900" font-size="104" letter-spacing="-2" fill="url(#txt)">Embo Zero</text>
  <text x="640" y="266" font-family="{FONT}" font-weight="600" font-size="34" fill="#c9dcff" opacity="0.9">Firmware · HD-Oberfläche · ESP32-S3</text>
  <rect x="640" y="294" width="250" height="48" rx="24" fill="url(#pill)"/>
  <text x="765" y="327" text-anchor="middle" font-family="{FONT}" font-weight="800" font-size="25" letter-spacing="5" fill="#fff">EMBO ZERO</text>
  <text x="910" y="327" font-family="'JetBrains Mono',monospace" font-weight="600" font-size="19" letter-spacing="1" fill="#9fb7e8">SUB-GHZ · NFC · IR · WLAN</text>
</svg>
'''


def rsvg(svg: Path, png: Path, w: int, h: int | None = None) -> None:
    subprocess.run(["rsvg-convert", "-w", str(w), "-h", str(h or w), "-o", str(png), str(svg)], check=True)


def main() -> None:
    from PIL import Image, ImageDraw, ImageFont
    OUT.mkdir(parents=True, exist_ok=True)
    meta = []
    for sid, title, tag, glyph, label, cols in SET:
        files = {f"{sid}.svg": M.icon(sid, title, glyph, label, cols), f"{sid}-logo.svg": M.wide(sid, title, tag, glyph, label, cols),
                 f"{sid}-symbol.svg": M.symbol(sid, title, glyph, cols), f"{sid}-mini.svg": M.mini(sid, title, glyph, cols)}
        for name, text in files.items():
            (OUT / name).write_text(text.replace("tools/n8logos/make.py", "tools/brand/n8logos/embo_n8.py"), encoding="utf-8")
        rsvg(OUT / f"{sid}.svg", OUT / f"{sid}.png", 512)
        rsvg(OUT / f"{sid}-logo.svg", OUT / f"{sid}-logo.png", 1200, 360)
        rsvg(OUT / f"{sid}-mini.svg", OUT / f"{sid}-mini.png", 128)
        meta.append({"id": sid, "title": title, "tagline": tag, "pill": label})
    (OUT / "set.json").write_text(json.dumps({"set": "N8schicht", "version": 1, "systems": meta}, ensure_ascii=False, indent=1) + "\n")
    (OUT / "banner.svg").write_text(banner(), encoding="utf-8")
    rsvg(OUT / "banner.svg", OUT / "banner.png", 1280, 400)
    rsvg(OUT / "banner.svg", OUT / "banner-640.png", 640, 200)

    # Web-/App-Symbole wie in allen N8schicht-Projekten (n8brand.py icons)
    import n8brand
    n8brand.icons(OUT, "embozero", OUT / "web", "Embo Zero")
    n8brand.icons(OUT, "embostudio", OUT / "web-studio", "Embo Zero Studio")

    # Funktions-Iconset
    ic = OUT / "iconset"
    ic.mkdir(exist_ok=True)
    tiles = []
    for gid, (title, cols, glyph) in ICON_GLYPHS.items():
        (ic / f"{gid}.svg").write_text(badge(gid, title, cols, glyph), encoding="utf-8")
        for n in (32, 64, 128, 256):
            rsvg(ic / f"{gid}.svg", ic / (f"{gid}.png" if n == 128 else f"{gid}-{n}.png"), n)
        tiles.append((gid, title))
    # Übersicht
    cols_n, cell = 5, 220
    rows = (len(tiles) + cols_n - 1) // cols_n
    sheet = Image.new("RGB", (cols_n * cell + 40, rows * cell + 110), (7, 11, 23))
    d = ImageDraw.Draw(sheet)
    fnt = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
    try:
        f1, f2 = ImageFont.truetype(fnt, 34), ImageFont.truetype(fnt, 20)
    except OSError:
        f1 = f2 = ImageFont.load_default()
    d.text((28, 26), "Embo Zero · Funktions-Symbole im N8schicht-Design", font=f1, fill=(245, 247, 251))
    for k, (gid, title) in enumerate(tiles):
        x, y = 20 + (k % cols_n) * cell, 90 + (k // cols_n) * cell
        im = Image.open(ic / f"{gid}-256.png").convert("RGBA").resize((150, 150), Image.LANCZOS)
        sheet.paste(im, (x + 35, y + 6), im)
        w = d.textlength(title, font=f2)
        d.text((x + cell / 2 - w / 2, y + 166), title, font=f2, fill=(201, 220, 255))
    sheet.save(ic / "uebersicht.png")
    print(f"{len(SET)} Logos, Banner, Web-Symbole und {len(tiles)} Funktions-Symbole → {OUT}")


if __name__ == "__main__":
    main()
