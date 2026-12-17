#!/usr/bin/env python3
"""Erzeugt App-Symbol, Icon-Set, Favicons und Banner mit Embo (Entwurf A „Embo über dem Gerät“,
klein 16–32 px: Embo-Kopf, Banner: Embo im Display). Embo liegt als freigestelltes PNG in
docs/brand/embo/ (erzeugt mit tools/brand/embo_matte.py aus tools/embo) und wird als Data-URI in
die SVGs eingebettet, damit die SVGs eigenständig bleiben (rsvg-convert, flutter_svg).

Aufruf aus dem Repo-Wurzelverzeichnis:  python3 tools/brand/embo_brand.py
Danach:  (cd studio && tool/icons.sh)   für Linux/Windows/macOS/Android-Symbole der App.
Braucht rsvg-convert (librsvg2-bin) und Pillow.
"""
import base64, re, shutil, subprocess, tempfile
from pathlib import Path
from PIL import Image

R = Path(__file__).resolve().parents[2]
EMBO = R / 'docs/brand/embo'

def uri(p, maxw=None):
    im = Image.open(p)
    if maxw and im.width > maxw:
        im = im.resize((maxw, round(im.height * maxw / im.width)), Image.LANCZOS)
    tmp = Path(tempfile.mktemp(suffix='.png')); im.save(tmp, optimize=True)
    d = base64.b64encode(tmp.read_bytes()).decode(); tmp.unlink()
    return 'data:image/png;base64,' + d, im.size

HEAD, HS = uri(EMBO / 'embo-kopf.png')
HEADR, _ = uri(EMBO / 'embo-kopf-rund.png')
HEAD_S, _ = uri(EMBO / 'embo-kopf-rund.png', 160)

DEFS = '''<defs>
<linearGradient id="bg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#2A1608"/><stop offset="1" stop-color="#0B0704"/></linearGradient>
<radialGradient id="glow" cx="0.25" cy="0.15" r="0.9"><stop offset="0" stop-color="#FF8A1F" stop-opacity="0.5"/><stop offset="1" stop-color="#FF8A1F" stop-opacity="0"/></radialGradient>
<linearGradient id="lcd" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFC46B"/><stop offset="1" stop-color="#FF8A1F"/></linearGradient>
<clipPath id="sq"><rect x="8" y="8" width="240" height="240" rx="56"/></clipPath>
</defs>'''
BG = '''<rect x="8" y="8" width="240" height="240" rx="56" fill="url(#bg)"/>
<rect x="8" y="8" width="240" height="240" rx="56" fill="url(#glow)"/>'''
RIM = '<rect x="8.5" y="8.5" width="239" height="239" rx="55.5" fill="none" stroke="#FF8A1F" stroke-opacity="0.35"/>'
ARCS = '''<g fill="none" stroke="#FF8A1F" stroke-linecap="round" stroke-width="8">
<path d="M188 70 a26 26 0 0 1 22 22" stroke-opacity="0.95"/><path d="M190 44 a52 52 0 0 1 46 46" stroke-opacity="0.5"/></g>'''
DEVICE = '''<rect x="22" y="92" width="212" height="104" rx="52" fill="#141414" stroke="#4A3422" stroke-width="3"/>
<rect x="46" y="114" width="104" height="60" rx="7" fill="url(#lcd)"/>
<path d="M56 160 h8 v-8 h8 v-8 h8 v-8 h8 v8 h8 v8 h8 v-8 h8 v-8 h8 v-8 h8 v8 h8 v8 h4" fill="none" stroke="#1A0E00" stroke-width="7"/>
<circle cx="190" cy="144" r="27" fill="#0A0A0A" stroke="#2C2C2C" stroke-width="4"/>
<circle cx="190" cy="144" r="11" fill="#FF8A1F"/>'''

def img(href, x, y, w, size=HS):
    return f'<image x="{x}" y="{y}" width="{w}" height="{w * size[1] / size[0]:.1f}" href="{href}"/>'

def svg(comment, body):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256">\n'
            f'  <!-- {comment} -->\n{DEFS}\n{body}\n</svg>\n')

ICON = svg('T-Embed Flipper Zero Studio – App-Symbol mit Embo (eigenes Design, kein offizielles Flipper-Logo). '
           'Erzeugt von tools/brand/embo_brand.py',
           BG + f'<g clip-path="url(#sq)">{img(HEAD, 50, 26, 150)}'
           f'<g transform="translate(0,34) rotate(-8 128 140)">{DEVICE}</g></g>' + ARCS + RIM)
SMALL = svg('Kleine Form (16–32 px): Embo-Kopf. Erzeugt von tools/brand/embo_brand.py',
            BG + f'<g clip-path="url(#sq)">{img(HEAD_S, 26, 52, 204)}</g>'
            '<g transform="translate(4,-24)">' + ARCS + '</g>' + RIM)

def banner(src: Path, out: Path):
    s = src.read_text()
    s = re.sub(r'(<g transform="translate\(\d+ \d+\) rotate\(-\d+ 230 108\)">.*?<rect x="52" y="44" width="228" height="128" rx="(\d+)" fill="url\(#lcd\)"/>)(.*?)(<circle cx="364")',
               lambda m: m.group(1) + f'\n    <clipPath id="lcdclip"><rect x="52" y="44" width="228" height="128" rx="{m.group(2)}"/></clipPath>'
               f'\n    <g clip-path="url(#lcdclip)">{img(HEAD, 76, 44, 180)}</g>\n    ' + m.group(4), s, count=1, flags=re.S)
    assert 'lcdclip' in s, src
    s = s.replace('(kein offizielles Flipper-Logo)', '(kein offizielles Flipper-Logo), mit Embo – tools/brand/embo_brand.py', 1)
    out.write_text(s)

def png(svgp, out, w, h=None):
    subprocess.run(['rsvg-convert', '-w', str(w), '-h', str(h or w), str(svgp), '-o', str(out)], check=True)

def main():
    # Quellen der Banner: die bisherigen Banner ohne Embo (Banner-Entwurf 1 = Embo im Display)
    for d in (R / 'docs/brand', R / 'docs/brand/studio'):
        base = d / 'banner.svg'
        if 'embo_brand' not in base.read_text():
            shutil.copy(base, d / 'banner-basis.svg')
        banner(d / 'banner-basis.svg', base)
        png(base, d / 'banner.png', 2560, 800)
        png(base, d / 'banner-1280.png', 1280, 400)

    app = R / 'studio/assets/brand'
    (app / 'studio-icon.svg').write_text(ICON)
    (app / 'studio-icon-small.svg').write_text(SMALL)
    st = R / 'docs/brand/studio'
    (st / 'studio-icon.svg').write_text(ICON)
    (st / 'studio-icon-small.svg').write_text(SMALL)
    for s in (1024, 512, 180):
        png(st / 'studio-icon.svg', st / f'studio-icon-{s}.png', s)
    png(st / 'studio-icon-small.svg', st / 'favicon-32.png', 32)

    ic = R / 'docs/brand/iconset'
    (ic / 't-embed-flipper.svg').write_text(ICON)
    ims = {}
    for s in (16, 24, 32, 48, 64, 128, 256, 512, 1024):
        f = ic / f't-embed-flipper-{s}.png'
        png(st / ('studio-icon-small.svg' if s <= 32 else 'studio-icon.svg'), f, s)
        ims[s] = Image.open(f).convert('RGBA')
    ims[256].save(ic / 't-embed-flipper.ico', sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)],
                  append_images=[ims[s] for s in (16, 24, 32, 48, 64, 128)])
    ims[1024].save(ic / 't-embed-flipper.icns')
    ims[32].save(st / 'favicon.ico', sizes=[(16, 16), (32, 32)], append_images=[ims[16]])
    print('Embo-Branding erzeugt')

if __name__ == '__main__':
    main()
