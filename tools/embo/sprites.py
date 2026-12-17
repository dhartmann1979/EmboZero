"""Embo colour sprites that replace the dolphin/Flipper pictures of the firmware
screens on the HD canvas. Each sprite is rendered in panel pixels (mono size x 2.4375)
with an alpha channel (difference matting over black and white).
Usage: python3 sprites.py OUTDIR"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import lib3
from lib3 import Canvas, hexc, mix, SS
from coon import raccoon, tembed, ORANGE, ORANGE_S, ORANGE_L, OL, DARK, FUR, CREAM
from props import radio_waves, bubble
import scenes
S = 2.4375

def matte(draw, w, h):
    ims = []
    for bg in ((0, 0, 0), (255, 255, 255)):
        c = Canvas(w, h, bg=bg)
        draw(c)
        ims.append(np.asarray(c.im.resize((w, h), Image.LANCZOS)).astype(np.float32))
    k, wt = ims
    a = 1.0 - (wt - k).mean(axis=2) / 255.0
    a = np.clip(a, 0, 1)
    rgb = np.where(a[..., None] > 0.004, k / np.maximum(a[..., None], 1e-3), 0)
    out = np.dstack([np.clip(rgb, 0, 255), a * 255]).astype(np.uint8)
    return Image.fromarray(out, 'RGBA')

def place(c, x, y, sc):
    c.sc = sc; c.ox = x; c.oy = y

def reset(c):
    c.sc = 1; c.ox = 0; c.oy = 0

def check(c, x, y, r=13):
    c.fill('ell', (x, y, r, r), hexc('2fbf71'), hexc('1d8a4f'), hexc('6fe3a4'), OL, 1.0)
    c.stroke([(x - r * 0.45, y + r * 0.02), (x - r * 0.1, y + r * 0.38), (x + r * 0.5, y - r * 0.35)], r * 0.2, hexc('ffffff'), curve=False)

# Coordinates are panel pixels of the finished sprite (mono size x 2.4375).
def sp_saved(c):  # 224 x 141
    place(c, 60, 2, 0.86)
    raccoon(c, 100, 0, look=(-0.5, 0.2), mouth=1, arms='up', tail=2)
    reset(c)
    scenes.sdcard(c, 52, 40, s=1.6)
    check(c, 102, 46, 15)

def sp_scanning(c):  # 300 x 127
    place(c, 0, 0, 0.8)
    raccoon(c, 80, 0, look=(1, -0.3), ear=(4, 4), brow=1, tail=1)
    reset(c)
    tembed(c, 70, 84, 0.95, wave=1.5)
    radio_waves(c, 150, 92, 3, -0.8, 0.5, 4, 7, 90, bg=(0, 0, 0), w=2.4)

def sp_nfc(c):  # 146 x 122
    c.fill('poly', [(14, 70), (126, 64), (132, 114), (20, 120)], hexc('f2efe6'), hexc('c9c4b6'), None, OL, 1.2)
    c.fill('poly', [(28, 80), (52, 79), (53, 96), (29, 97)], hexc('d8b14a'), hexc('a8842c'), hexc('f3d57a'), OL, 0.8)
    for k in range(3):
        c.stroke([(66, 98 + k * 6), (116 - k * 14, 96 + k * 6)], 1.4, hexc('9a958a'), curve=False)
    tembed(c, 26, 6, 1.35, wave=0.8)
    for k, r in enumerate((10, 18, 26)):
        a0, a1 = math.pi * 0.2, math.pi * 0.8
        pts = [(80 + r * math.cos(a0 + (a1 - a0) * i / 12), 50 + r * 0.45 * math.sin(a0 + (a1 - a0) * i / 12)) for i in range(13)]
        c.stroke(pts, 2.2, mix(ORANGE_L, (255, 255, 255), 0.25 * k))

def sp_warning(c):  # 110 x 102
    place(c, -6, 0, 0.66)
    raccoon(c, 70, 0, look=(0.6, -0.6), brow=1, mouth=0, ear=(5, 5), tail=0, notail=True)
    reset(c)
    c.fill('poly', [(92, 4), (110, 38), (74, 38)], hexc('ffcc33'), hexc('d99a00'), hexc('ffe580'), OL, 1.4)
    c.stroke([(92, 15), (92, 27)], 3.4, OL, curve=False)
    c.fill('ell', (92, 32.5, 2.0, 2.0), OL, None, None, None)

SPRITES = {
    # mono icon it replaces: (function, mono w, mono h)
    'DolphinSaved_92x58': (sp_saved, 92, 58),
    'Scanning_123x52': (sp_scanning, 123, 52),
    'NFC_manual_60x50': (sp_nfc, 60, 50),
    'WarningDolphin_45x42': (sp_warning, 45, 42),
}

def render(name):
    fn, w, h = SPRITES[name]
    return matte(fn, round(w * S), round(h * S))

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'sprites'
    os.makedirs(out, exist_ok=True)
    for name in SPRITES:
        im = render(name); im.save(os.path.join(out, name + '.png')); print(name, im.size)
