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
from props import radio_waves, bubble, zzz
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
    waves(c, 150, 92, 3, -0.8, 0.5, 4, 7, 90, bg=(0, 0, 0), w=2.4)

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


def waves(c, cx, cy, t, a0, a1, n=3, speed=6, maxr=40, bg=None, w=2.0, col=ORANGE_L):
    """Radio waves for sprites: fade by width, not towards a background colour
    (sprites sit on any background)."""
    for k in range(n):
        r = ((t * speed + k * maxr / n) % maxr) + 5
        f = 1 - 0.55 * r / (maxr + 6)
        pts = [(cx + r * math.cos(a), cy + r * math.sin(a)) for a in [a0 + (a1 - a0) * i / 10 for i in range(11)]]
        c.stroke(pts, w * f, col, curve=False)

def chip(c, x, y, r=13):
    c.fill('poly', [(x - r, y - r), (x + r, y - r), (x + r, y + r), (x - r, y + r)], hexc('2b2d35'), hexc('15161b'), hexc('5a5e6c'), OL, 1.1)
    c.fill('poly', [(x - r * 0.5, y - r * 0.5), (x + r * 0.5, y - r * 0.5), (x + r * 0.5, y + r * 0.5), (x - r * 0.5, y + r * 0.5)], hexc('d8b14a'), hexc('a8842c'), hexc('f3d57a'), None)
    for k in (-0.6, 0, 0.6):
        for sx in (-1, 1):
            c.stroke([(x + sx * r, y + k * r), (x + sx * (r + 5), y + k * r)], 1.6, hexc('b8bcc8'), curve=False)
            c.stroke([(x + k * r, y + sx * r), (x + k * r, y + sx * (r + 5))], 1.6, hexc('b8bcc8'), curve=False)

def rays(c, x, y, r0, r1, n=8, col=hexc('ffd23a'), w=2.0, a0=0.0):
    for k in range(n):
        a = a0 + k * 2 * math.pi / n
        c.stroke([(x + math.cos(a) * r0, y + math.sin(a) * r0), (x + math.cos(a) * r1, y + math.sin(a) * r1)], w, col, curve=False)

def ibutton(c, x, y, r=12):
    c.stroke([(x - r * 0.2, y + r), (x - r * 0.4, y + r * 3.2)], 4.0, hexc('6a6f7c'), curve=False)
    c.fill('ell', (x, y, r, r), hexc('c9cdd6'), hexc('80858f'), hexc('f4f6fa'), OL, 1.2)
    c.fill('ell', (x, y, r * 0.62, r * 0.62), hexc('a3a8b3'), hexc('6d727d'), hexc('e6e9ef'), None)

def fedora(c, x):
    c.fill('ell', (x, 24, 60, 9), hexc('3b3f48'), hexc('1e2026'), hexc('5d6370'), OL, 1.2)
    c.fill('blob', [[(x - 34, 24), (x - 34, -6), (x - 12, -14), (x, -8)], [(x, -8), (x + 12, -14), (x + 34, -6), (x + 34, 24)]],
           hexc('3b3f48'), hexc('1e2026'), hexc('5d6370'), OL, 1.2)
    c.fill('poly', [(x - 35, 12), (x + 35, 12), (x + 35, 21), (x - 35, 21)], ORANGE, ORANGE_S, None, OL, 0.9)

def sp_done(c):  # 195 x 141: Embo cheering with a check mark
    place(c, 20, 4, 0.84)
    raccoon(c, 100, 0, look=(0.3, -0.2), mouth=1, arms='wave', tail=2, cheeks=1)
    reset(c)
    check(c, 172, 34, 14)

def sp_mafia(c):  # 290 x 151: deleted, Embo in a fedora drops it in the bin
    place(c, 6, 2, 0.92)
    raccoon(c, 80, 0, look=(1, 0.5), mouth=1, arms='hold', tail=1)
    sunglasses(c, 80)
    fedora(c, 80)
    reset(c)
    scenes.trash_can(c, 222, 76)
    scenes.trash_can(c, 222, 76, front=False, lid=-14)
    scenes.card(c, 214, 50, 0.5)
    for k in range(3):
        c.stroke([(196 + k * 10, 30 - k * 3), (198 + k * 10, 38 - k * 3)], 1.8, hexc('e8e2d4'), curve=False)

def sp_reading_ok(c):  # 144 x 154: surprised and happy
    place(c, -8, 6, 0.94)
    raccoon(c, 80, 0, look=(0.2, -0.4), mouth=1, arms='up', ear=(5, 5), cheeks=1, notail=True)
    reset(c)
    rays(c, 120, 22, 8, 17, 6, hexc('ffd23a'), 2.2, -0.4)

def sp_success(c):  # 222 x 134: holding a shining chip
    place(c, 0, 4, 0.8)
    raccoon(c, 70, 0, look=(1, -0.1), mouth=1, arms='wave2', tail=2, cheeks=1)
    reset(c)
    chip(c, 178, 38, 15)
    rays(c, 178, 38, 26, 34, 10, hexc('ffd23a'), 1.8)

def sp_wait(c):  # 144 x 132: waiting with a mug
    place(c, -4, 8, 0.82)
    raccoon(c, 88, 0, look=(0.6, -0.8), sleepy=1, arms='hold', tail=1, notail=True)
    reset(c)
    mug(c, 72, 108)
    for k in range(3):
        c.fill('ell', (118 + k * 9, 24 - k * 9, 2.4 + k * 0.8, 2.4 + k * 0.8), hexc('e8e2d4'), None, None, None)

def sp_nfc_emu(c):  # 124 x 156: Embo holds the T-Embed up, NFC waves go out
    place(c, -6, 14, 0.9)
    raccoon(c, 70, 0, look=(0.4, -0.7), arms='up', mouth=1, notail=True)
    reset(c)
    tembed(c, 50, 4, 0.9, wave=1.2)
    waves(c, 108, 16, 3, -1.4, 0.2, 3, 6, 30, bg=(0, 0, 0), w=2.0)

def _rfid(c, send):  # 236 x 149
    place(c, 0, 6, 0.86)
    raccoon(c, 64, 0, look=(1, 0), mouth=1 if send else 0, brow=0 if send else 1, arms='hold', notail=True)
    reset(c)
    tembed(c, 34, 102, 0.9, wave=2)
    chip(c, 200, 56, 15)
    if send:
        waves(c, 112, 70, 3, -0.6, 0.6, 3, 6, 70, bg=(0, 0, 0), w=2.4)
    else:
        waves(c, 186, 56, 3, math.pi - 0.6, math.pi + 0.6, 3, 6, 60, bg=(0, 0, 0), w=2.4)

def sp_rfid_send(c): _rfid(c, True)
def sp_rfid_recv(c): _rfid(c, False)

def sp_ibutton_ok(c):  # 224 x 134
    place(c, 0, 4, 0.8)
    raccoon(c, 70, 0, look=(1, -0.1), mouth=1, arms='wave2', tail=2, cheeks=1)
    reset(c)
    ibutton(c, 176, 34, 13)
    rays(c, 176, 34, 24, 32, 10, hexc('9ae6ff'), 1.8)

def flipped(fn):
    def draw(c):
        fn(c)
    draw.flip = True
    return draw

from scenes2 import sunglasses, mug

SPRITES = {
    # mono icon it replaces: (function, mono w, mono h)
    'DolphinSaved_92x58': (sp_saved, 92, 58),
    'Scanning_123x52': (sp_scanning, 123, 52),
    'NFC_manual_60x50': (sp_nfc, 60, 50),
    'WarningDolphin_45x42': (sp_warning, 45, 42),
    'WarningDolphinFlip_45x42': (flipped(sp_warning), 45, 42),
    'DolphinDone_80x58': (sp_done, 80, 58),
    'DolphinMafia_119x62': (sp_mafia, 119, 62),
    'DolphinReadingSuccess_59x63': (sp_reading_ok, 59, 63),
    'DolphinSuccess_91x55': (sp_success, 91, 55),
    'DolphinWait_59x54': (sp_wait, 59, 54),
    'NFC_dolphin_emulation_51x64': (sp_nfc_emu, 51, 64),
    'RFIDDolphinSend_97x61': (sp_rfid_send, 97, 61),
    'RFIDDolphinReceive_97x61': (sp_rfid_recv, 97, 61),
    'iButtonDolphinVerySuccess_92x55': (sp_ibutton_ok, 92, 55),
}


# ---- Embo pet screen (applications/services/desktop/embo_pet*.c), 56x56 mono ----
def heart(c, x, y, r=6, col=hexc('ff5a7a')):
    c.fill('blob', [[(x, y + r), (x - r * 1.6, y - r * 0.2), (x - r * 0.8, y - r * 1.3), (x, y - r * 0.5)],
                    [(x, y - r * 0.5), (x + r * 0.8, y - r * 1.3), (x + r * 1.6, y - r * 0.2), (x, y + r)]], col, mix(col, (0, 0, 0), 0.3), mix(col, (255, 255, 255), 0.4), OL, 0.9)

def _pet(c, **kw):
    place(c, 6, 4, 0.84)
    kw.setdefault('notail', True)
    raccoon(c, 76, 0, **kw)
    reset(c)

def pet_happy(c):
    _pet(c, look=(0.3, -0.1), mouth=1, arms='wave', cheeks=1, wavep=0.5)
def pet_hungry(c):
    _pet(c, look=(0.8, -0.6), brow=1, mouth=0, ear=(-3, -3), headdy=3)
    c.fill('ell', (114, 22, 16, 13), hexc('f4f0e6'), hexc('c9c4b6'), None, OL, 1.0)
    c.fill('poly', [(104, 31), (100, 40), (110, 33)], hexc('f4f0e6'), None, None, None)
    scenes.apple(c, 113, 23, r=7)
def pet_tired(c):
    _pet(c, look=(0, 0.3), sleepy=1.3, mouth=1, ear=(-2, -2), headdy=3)
    zzz(c, 1, 108, 44)
def pet_sad(c):
    _pet(c, look=(-0.3, 0.8), brow=2, mouth=0, ear=(-6, -6), headdy=5)
    c.fill('ell', (52, 72, 2.4, 3.6), hexc('8ad0ff'), None, hexc('d8f2ff'), None)
def pet_sleeping(c):
    _pet(c, blink=2, mouth=0, ear=(-4, -4), headdy=5)
    zzz(c, 2, 106, 40)
def pet_eat(c):
    _pet(c, look=(0, 0.4), mouth=1, arms='eat', cheeks=1)
    scenes.apple(c, 64, 80, bite=True, r=9)
def pet_love(c):
    _pet(c, blink=1, mouth=1, cheeks=1)
    heart(c, 112, 26, 7); heart(c, 26, 34, 5, hexc('ff8aa8')); heart(c, 120, 58, 4, hexc('ff8aa8'))
def pet_play(c):
    _pet(c, look=(0.2, -1), mouth=1, arms='up', cheeks=1)
    c.fill('ell', (76, 8, 9, 9), hexc('3a8ae8'), hexc('1e5ab0'), hexc('9ac8ff'), OL, 1.0)
    c.stroke([(67, 8), (85, 8)], 1.6, hexc('ffd23a'), curve=False)

PET_SPRITES = {
    'EmboPetHappy_56x56': (pet_happy, 56, 56),
    'EmboPetHungry_56x56': (pet_hungry, 56, 56),
    'EmboPetTired_56x56': (pet_tired, 56, 56),
    'EmboPetSad_56x56': (pet_sad, 56, 56),
    'EmboPetSleeping_56x56': (pet_sleeping, 56, 56),
    'EmboPetEat_56x56': (pet_eat, 56, 56),
    'EmboPetLove_56x56': (pet_love, 56, 56),
    'EmboPetPlay_56x56': (pet_play, 56, 56),
}

def mono_of(im, w, h):
    """1-bit line drawing of a sprite for the classic (non-HD) screens."""
    from PIL import ImageFilter
    a = np.asarray(im).astype(float)
    al = a[..., 3] / 255; lum = a[..., :3].mean(2)
    def red(x): return np.asarray(Image.fromarray(np.clip(x, 0, 255).astype(np.uint8)).resize((w, h), Image.BOX)).astype(int)
    A = red(al * 255); L = red(np.where(al > 0.5, lum, 255))
    inside = A > 110
    er = np.asarray(Image.fromarray((inside * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(3))) > 0
    return (inside & ~er) | (inside & (L < 70))

def write_pet_c(path, names):
    out = ['/* Generated by tools/embo/sprites.py --pet-c: mono fallbacks of the Embo pet',
           ' * pictures (colour versions: /ext/embo/ui/<name>.hds). Do not edit. */',
           '#include "embo_pet_icons.h"', '']
    for name in names:
        fn, w, h = PET_SPRITES[name]
        m = mono_of(render(name), w, h)
        data = [0]
        for y in range(h):
            for bx in range(0, w, 8):
                b = 0
                for i in range(8):
                    if bx + i < w and m[y, bx + i]: b |= 1 << i
                data.append(b)
        out.append('static const uint8_t _I_%s_0[] = {%s};' % (name, ','.join('0x%02x' % v for v in data)))
        out.append('static const uint8_t* const _I_%s[] = {_I_%s_0};' % (name, name))
        out.append('const Icon I_%s = {.width = %d, .height = %d, .frame_count = 1, .frame_rate = 0, .frames = _I_%s};' % (name, w, h, name))
        out.append('')
    open(path, 'w').write('\n'.join(out))

SPRITES.update(PET_SPRITES)


# ---- remaining dolphin pictures (17.12.2026): passport moods, power off, "move the device" ----
def star(c, x, y, r=5, col=hexc('ffd23a')):
    pts = []
    for k in range(10):
        a = -math.pi / 2 + k * math.pi / 5
        rr = r if k % 2 == 0 else r * 0.45
        pts.append((x + rr * math.cos(a), y + rr * math.sin(a)))
    c.fill('poly', pts, col, mix(col, (0, 0, 0), 0.25), mix(col, (255, 255, 255), 0.4), OL, 0.8)

def _passport(c, mood, level):
    # 46x49 mono -> 112 x 119 panel px; Embo's head and shoulders, stars for the level
    place(c, 2, 6, 0.74)
    if mood == 'happy':
        raccoon(c, 76, 0, look=(0.2, -0.2), mouth=1, arms='wave', cheeks=1, notail=True, wavep=0.4)
    elif mood == 'okay':
        raccoon(c, 76, 0, look=(0.4, 0.1), mouth=0, arms='hold', notail=True)
    else:
        raccoon(c, 76, 0, look=(-0.3, 0.8), brow=2, mouth=0, ear=(-6, -6), headdy=5, notail=True)
    reset(c)
    for k in range(level):
        star(c, 96, 14 + k * 15, 5.5 if mood != 'bad' else 4.5, hexc('ffd23a') if mood != 'bad' else hexc('b8b0a4'))
    if mood == 'bad':
        c.fill('ell', (40, 66, 2.2, 3.4), hexc('8ad0ff'), None, hexc('d8f2ff'), None)

def _pp(mood, level):
    def draw(c):
        _passport(c, mood, level)
    return draw

def sp_cry(c):  # 49x54 -> 119 x 132: power off, Embo waves goodbye with a tear
    place(c, 4, 8, 0.8)
    raccoon(c, 76, 0, look=(-0.2, 0.6), brow=2, mouth=0, arms='wave', ear=(-5, -5), headdy=4, notail=True, wavep=0.6)
    reset(c)
    c.fill('ell', (48, 72, 2.4, 3.8), hexc('8ad0ff'), None, hexc('d8f2ff'), None)

def sp_move(c):  # 26x39 -> 63 x 95: the T-Embed upright with motion arcs
    c.ox = 0; c.oy = 0; c.sc = 1
    # device drawn rotated: tembed() is landscape, so draw a portrait body by hand
    c.fill('blob', [[(18, 10), (45, 10), (45, 10), (45, 10)], [(45, 10), (52, 10), (52, 84), (45, 84)],
                    [(45, 84), (18, 84), (18, 84), (18, 84)], [(18, 84), (11, 84), (11, 10), (18, 10)]],
           hexc('24252b'), hexc('101014'), hexc('4a4c55'), OL, 1.0)
    c.fill('poly', [(16, 16), (47, 16), (47, 48), (16, 48)], ORANGE, ORANGE_S, ORANGE_L, hexc('0c0c0e'), 0.6)
    c.fill('ell', (31.5, 66, 9, 9), hexc('3a3c44'), hexc('1c1d22'), hexc('6a6d78'), OL, 1.0)
    c.fill('ell', (31.5, 66, 3, 3), hexc('15161b'), None, None, None)
    for k, r in enumerate((6, 11)):
        c.stroke([(3 - k * 2, 30 - r), (0 - k * 3, 32), (3 - k * 2, 34 + r)], 1.8, ORANGE_L, curve=True)
        c.stroke([(60 + k * 2, 30 - r), (63 + k * 3, 32), (60 + k * 2, 34 + r)], 1.8, ORANGE_L, curve=True)

EXTRA_SPRITES = {
    'dolph_cry_49x54': (sp_cry, 49, 54),
    'Move_flipper_26x39': (sp_move, 26, 39),
}
for _m in ('happy', 'okay', 'bad'):
    for _l in (1, 2, 3):
        EXTRA_SPRITES['passport_%s%d_46x49' % (_m, _l)] = (_pp(_m, _l), 46, 49)
SPRITES.update(EXTRA_SPRITES)

def render(name):
    fn, w, h = SPRITES[name]
    im = matte(fn, round(w * S), round(h * S))
    if getattr(fn, 'flip', False):
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    return im

def write_hds(im, path):
    """HDS1 for the firmware (components/gui/hd_canvas/hdc_sprites.c)."""
    a = np.asarray(im).astype(np.uint16)
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    with open(path, 'wb') as f:
        f.write(b'HDS1' + int(im.width).to_bytes(2, 'little') + int(im.height).to_bytes(2, 'little'))
        f.write(v.astype('>u2').tobytes())  # panel byte order
        f.write(al.astype(np.uint8).tobytes())

if __name__ == '__main__':
    # sprites.py OUTDIR [--hds]  (--hds: firmware files, e.g. sdcard/embo/ui)
    out = sys.argv[1] if len(sys.argv) > 1 else 'sprites'
    hds = '--hds' in sys.argv
    if '--pet-c' in sys.argv:
        write_pet_c(out, list(PET_SPRITES)); print('wrote', out); sys.exit(0)
    only = [a for a in sys.argv[2:] if not a.startswith('--')]
    os.makedirs(out, exist_ok=True)
    for name in SPRITES:
        if only and name not in only: continue
        im = render(name)
        if hds: write_hds(im, os.path.join(out, name + '.hds'))
        else: im.save(os.path.join(out, name + '.png'))
        print(name, im.size)
