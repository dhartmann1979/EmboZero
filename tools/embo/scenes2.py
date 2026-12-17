"""Embo scenes for times of day, seasons and holidays (see docs/EMBO.md)."""
from scenes import *
import random, math

SNOW = hexc('f4f8ff')

# ---------- accessories, drawn in raccoon space (call before reset) ----------
def beanie(c, x, col=hexc('c8342c'), col2=hexc('f4f0e8')):
    c.fill('blob', [[(x - 44, 26), (x - 40, -2), (x - 10, -14), (x, -14)], [(x, -14), (x + 10, -14), (x + 40, -2), (x + 44, 26)],
                    [(x + 44, 26), (x + 20, 20), (x - 20, 20), (x - 44, 26)]], col, mix(col, (0, 0, 0), 0.35), mix(col, (255, 255, 255), 0.3), OL, 1.2)
    c.fill('poly', [(x - 47, 18), (x + 47, 18), (x + 46, 30), (x - 46, 30)], col2, mix(col2, (0, 0, 0), 0.2), None, OL, 1.1)
    c.fill('ell', (x, -16, 9, 9), col2, mix(col2, (0, 0, 0), 0.2), None, OL, 1.0)

def scarf(c, x, col=hexc('c8342c'), col2=hexc('f4f0e8'), t=0):
    c.fill('blob', [[(x - 34, 92), (x - 20, 84), (x + 20, 84), (x + 34, 92)], [(x + 34, 92), (x + 20, 104), (x - 20, 104), (x - 34, 92)]],
           col, mix(col, (0, 0, 0), 0.3), mix(col, (255, 255, 255), 0.25), OL, 1.1)
    sw = math.sin(t) * 3
    c.fill('poly', [(x + 14, 98), (x + 28, 98), (x + 30 + sw, 130), (x + 16 + sw, 130)], col, mix(col, (0, 0, 0), 0.3), None, OL, 1.0)
    for k in range(3):
        c.stroke([(x + 15 + sw * k / 3, 106 + k * 8), (x + 29 + sw * k / 3, 106 + k * 8)], 2.2, col2, curve=False)

def party_hat(c, x, t=0):
    c.fill('poly', [(x - 22, 22), (x + 4, -34), (x + 26, 22)], hexc('4a7cf0'), hexc('2c4fb0'), hexc('8ab0ff'), OL, 1.2)
    for k, (a, b) in enumerate(((-12, 4), (6, -10), (0, 14), (14, 10))):
        c.fill('ell', (x + a, b, 3, 3), [hexc('ffd23a'), hexc('ff5a8a'), hexc('3ad6a0'), hexc('ffffff')][k], None, None, None)
    c.fill('ell', (x + 4, -36, 6, 6), hexc('ffd23a'), hexc('d9a000'), None, OL, 0.9)

def witch_hat(c, x):
    c.fill('ell', (x, 22, 62, 10), hexc('2c1f3a'), hexc('160f20'), hexc('4a3860'), OL, 1.2)
    c.fill('poly', [(x - 30, 22), (x - 8, -40), (x + 14, -52), (x + 6, -30), (x + 30, 22)], hexc('2c1f3a'), hexc('160f20'), hexc('4a3860'), OL, 1.2)
    c.fill('poly', [(x - 30, 12), (x + 30, 12), (x + 31, 20), (x - 31, 20)], ORANGE, ORANGE_S, None, OL, 0.9)

def sunglasses(c, x):
    for sx in (-1, 1):
        c.fill('ell', (x + sx * 20, 58, 15, 10), hexc('15151c'), None, hexc('5a6080'), OL, 1.2)
    c.stroke([(x - 6, 56), (x + 6, 56)], 2.4, hexc('15151c'), curve=False)

def mug(c, x, y, t=0):
    c.fill('poly', [(x - 10, y - 14), (x + 10, y - 14), (x + 9, y + 6), (x - 9, y + 6)], hexc('f0ece4'), hexc('c4beb2'), None, OL, 1.0)
    c.stroke([(x + 10, y - 9), (x + 16, y - 7), (x + 16, y), (x + 9, y + 1)], 2.2, hexc('c4beb2'))
    c.fill('poly', [(x - 10, y - 6), (x + 10, y - 6), (x + 9.6, y - 2), (x - 9.6, y - 2)], ORANGE, None, None, None)
    for k in range(2):
        ph = ((t / 8 + k / 2) % 1)
        c.stroke([(x - 4 + k * 8, y - 16 - ph * 20), (x - 1 + k * 8 + math.sin(ph * 6) * 3, y - 24 - ph * 20)], 1.6,
                 mix(hexc('ffffff'), hexc('3a2a3a'), ph), curve=True)

def snowfall(c, t, n=60, seed=3, speed=1.0):
    r = random.Random(seed)
    for _ in range(n):
        x0 = r.uniform(0, 320); y0 = r.uniform(0, 170); z = r.choice([0.8, 1.2, 1.7])
        y = (y0 + t * 3 * z * speed) % 176 - 4; x = x0 + math.sin(t / 3 + y0) * 4
        c.fill('ell', (x, y, z, z), SNOW, None, None, None)

def firework(c, x, y, ph, col):
    if ph <= 0 or ph >= 1: return
    r = 6 + ph * 30
    for k in range(14):
        a = k * 2 * math.pi / 14
        c.stroke([(x + math.cos(a) * r * 0.55, y + math.sin(a) * r * 0.55 + ph * 4), (x + math.cos(a) * r, y + math.sin(a) * r + ph * 6)], 1.6,
                 mix(col, hexc('0a0c24'), ph ** 1.6), curve=False)
    c.glow(x, y, r, col, 0.25 * (1 - ph))

def pumpkin(c, x, y, r=18, t=0):
    for k, dx in enumerate((-0.55, 0.55, 0)):
        c.fill('ell', (x + dx * r, y, r * 0.75, r * 0.82), hexc('f07a1a'), hexc('b04e08'), hexc('ffb050'), OL, 1.1)
    c.fill('poly', [(x - 2, y - r * 0.8), (x + 2, y - r * 0.8), (x + 4, y - r * 1.15), (x, y - r * 1.12)], hexc('4a6a2a'), None, None, OL, 0.8)
    glow = 0.7 + 0.3 * math.sin(t * 1.7)
    face = mix(hexc('ffe27a'), hexc('ff9a20'), 1 - glow)
    for sx in (-1, 1): c.fill('poly', [(x + sx * r * 0.45, y - r * 0.35), (x + sx * r * 0.15, y - r * 0.05), (x + sx * r * 0.6, y - r * 0.02)], face, None, None, None)
    c.fill('poly', [(x - r * 0.5, y + r * 0.25), (x + r * 0.5, y + r * 0.25), (x + r * 0.3, y + r * 0.5), (x - r * 0.3, y + r * 0.5)], face, None, None, None)
    c.glow(x, y, r * 1.6, hexc('ffb040'), 0.12 * glow)

def egg(c, x, y, col, stripe):
    c.fill('ell', (x, y, 7, 9), col, mix(col, (0, 0, 0), 0.3), mix(col, (255, 255, 255), 0.4), OL, 0.9)
    c.stroke([(x - 6.5, y), (x - 3, y - 2), (x, y), (x + 3, y - 2), (x + 6.5, y)], 1.6, stripe, curve=False)

def xmas_tree(c, x, y, t=0):
    c.fill('poly', [(x - 5, y), (x + 5, y), (x + 5, y + 12), (x - 5, y + 12)], hexc('6b4a33'), None, None, OL, 0.8)
    for k, (w, yy) in enumerate(((46, y), (36, y - 26), (26, y - 48))):
        c.fill('poly', [(x - w, yy), (x, yy - 40), (x + w, yy)], hexc('2f7a3a'), hexc('1c4e24'), hexc('4fa65a'), OL, 1.1)
    r = random.Random(7)
    cols = [hexc('ff4a4a'), hexc('ffd23a'), hexc('4ab0ff'), hexc('ff8ad0')]
    for k in range(18):
        yy = r.uniform(y - 80, y - 6); half = (yy - (y - 88)) / 88 * 44
        xx = x + r.uniform(-half * 0.8, half * 0.8)
        on = (t + k) % 4 < 2
        col = cols[k % 4]
        c.fill('ell', (xx, yy, 2.2, 2.2), col if on else mix(col, (0, 0, 0), 0.5), None, None, None)
        if on: c.glow(xx, yy, 6, col, 0.3)
    # star
    pts = [(x + 9 * math.cos(-math.pi / 2 + k * math.pi / 5) * (1 if k % 2 == 0 else 0.45), y - 90 + 9 * math.sin(-math.pi / 2 + k * math.pi / 5) * (1 if k % 2 == 0 else 0.45)) for k in range(10)]
    c.fill('poly', pts, hexc('ffd23a'), hexc('d9a000'), None, OL, 0.9)
    c.glow(x, y - 90, 14, hexc('ffe27a'), 0.35)

def gift(c, x, y, w, h, col, rib):
    c.fill('poly', [(x, y), (x + w, y), (x + w, y + h), (x, y + h)], col, mix(col, (0, 0, 0), 0.3), mix(col, (255, 255, 255), 0.25), OL, 1.0)
    c.fill('poly', [(x + w / 2 - 2.5, y), (x + w / 2 + 2.5, y), (x + w / 2 + 2.5, y + h), (x + w / 2 - 2.5, y + h)], rib, None, None, None)
    c.fill('ell', (x + w / 2 - 5, y - 3, 5, 3.5, 0.4), rib, None, None, OL, 0.7)
    c.fill('ell', (x + w / 2 + 5, y - 3, 5, 3.5, -0.4), rib, None, None, OL, 0.7)

def candle(c, x, y, lit, t):
    c.fill('poly', [(x - 3, y), (x + 3, y), (x + 3, y + 16), (x - 3, y + 16)], hexc('f4f0e8'), hexc('c8c0b0'), None, OL, 0.7)
    if lit:
        fl = 1 + 0.15 * math.sin(t * 2.3 + x)
        c.glow(x, y - 4, 10, hexc('ffd27a'), 0.4)
        c.fill('ell', (x, y - 4, 2.2, 4 * fl), hexc('ffd27a'), hexc('ff8a1f'), None, None)

# ---------------------------------- scenes ----------------------------------
def s_morning(i, N=32):
    c = Canvas(); room_bg(c, i, hexc('3a2c3a'), hexc('5a4048'))
    # sunrise window
    x0, y0, x1, y1 = 196, 14, 300, 96
    c.fill('poly', [(x0 - 3, y0 - 3), (x1 + 3, y0 - 3), (x1 + 3, y1 + 3), (x0 - 3, y1 + 3)], hexc('4a3828'), None, hexc('6e5640'), OL, 0.8)
    c.vgrad((x0, y0, x1, y1), hexc('ffb46a'), hexc('ffe2a0'))
    sy = 92 - i * 0.6
    c.glow(250, sy, 34, hexc('fff2c0'), 0.5); c.fill('ell', (250, sy, 14, 14), hexc('fff0b0'), hexc('ffd27a'), None, None)
    c.fill('poly', [(x0, 84), (x0 + 30, 70), (x0 + 60, 80), (x1, 66), (x1, y1), (x0, y1)], hexc('7a5a6a'), None, None, None)
    mx = (x0 + x1) / 2; my = (y0 + y1) / 2
    c.fill('poly', [(x0, my - 1), (x1, my - 1), (x1, my + 1), (x0, my + 1)], hexc('4a3828'), None, None, None)
    c.fill('poly', [(mx - 1, y0), (mx + 1, y0), (mx + 1, y1), (mx - 1, y1)], hexc('4a3828'), None, None, None)
    c.glow(240, 150, 80, hexc('ffb46a'), 0.12)
    shelf(c); desk(c)
    yawn = 8 <= i <= 14
    coon_at(c, 110, blink=2 if yawn else (1 if i in (3, 22) else 0), look=(0.4, 0.2), tail=tail_of(i, N), arms='eat', mouth=1 if yawn else 0, sleepy=1, headdy=2)
    reset(c)
    mug(c, 112, 90, i)
    c.fill('poly', [(20, 112), (60, 112), (60, 146), (20, 146)], hexc('2a2c33'), None, hexc('454852'), OL, 1)
    c.text(24, 120, '07:12', ORANGE_L, 12)
    if 18 <= i <= 28: bubble(c, 150, 16, 96, 'Guten Morgen!', 160, 11)
    return c.out()

def s_winter(i, N=32):
    c = Canvas(); c.vgrad((0, 0, 320, 170), hexc('6a86b8'), hexc('c8d8ee'))
    c.fill('poly', [(-2, 120)] + [(x, 112 - 8 * math.sin(x / 50) - 4 * math.sin(x / 13)) for x in range(0, 323, 8)] + [(322, 172), (-2, 172)], hexc('e6eef8'), None, hexc('ffffff'), None)
    for (tx, ts) in ((30, 1.0), (290, 0.8), (262, 0.6)):
        c.fill('poly', [(tx - 16 * ts, 124), (tx, 70 * ts + 40), (tx + 16 * ts, 124)], hexc('3a6a5a'), None, hexc('ffffff'), OL, 0.8)
    # snowman
    c.fill('ell', (238, 140, 20, 16), SNOW, hexc('c8d4e6'), None, OL, 1.1)
    c.fill('ell', (238, 112, 14, 13), SNOW, hexc('c8d4e6'), None, OL, 1.1)
    c.fill('ell', (238, 90, 10, 10), SNOW, hexc('c8d4e6'), None, OL, 1.1)
    for sx in (-1, 1): c.fill('ell', (238 + sx * 3.5, 88, 1.3, 1.3), OL, None, None, None)
    c.fill('poly', [(238, 91), (250, 93), (238, 94)], ORANGE, None, None, None)
    c.fill('poly', [(229, 81), (247, 81), (245, 66), (231, 66)], hexc('2a2c33'), None, hexc('454852'), OL, 0.8)
    coon_at(c, 110, blink=1 if i in (5, 20) else 0, look=(0.8, -0.2), tail=tail_of(i, N), arms='wave' if (i // 2) % 2 else 'wave2', mouth=1, cheeks=1)
    beanie(c, 110); scarf(c, 110, t=i / 3)
    reset(c)
    snowfall(c, i)
    return c.out()

def s_xmas(i, N=32):
    c = Canvas(); room_bg(c, i, hexc('2a1a22'), hexc('3c2430'))
    window(c, i, 20, 16, 100, 84, moon_at=None)
    snowfall(c, i, 14, 5, 0.6)  # (drawn over everything, kept light)
    c.glow(240, 90, 90, hexc('ff9a40'), 0.10)
    xmas_tree(c, 248, 132, i)
    gift(c, 196, 128, 26, 20, hexc('c8342c'), hexc('ffd23a'))
    gift(c, 276, 132, 22, 16, hexc('2c6ad8'), hexc('f4f0e8'))
    desk(c, 148, hexc('5a3a2a'))
    coon_at(c, 120, blink=1 if i in (7, 25) else 0, look=(0.6, -0.4), tail=tail_of(i, N), arms='hold', mouth=1, cheeks=1)
    party = False
    beanie(c, 120, hexc('c8342c'), hexc('f4f0e8'))
    reset(c)
    gift(c, 104, 112, 32, 22, hexc('2fa04a'), hexc('c8342c'))
    if 12 <= i <= 26: bubble(c, 146, 14, 108, 'Frohe Weihnachten!', 160, 10)
    return c.out()

def s_advent(i, N=32, n=3):
    c = Canvas(); room_bg(c, i, hexc('1e1620'), hexc('2c2030'))
    window(c, i, 200, 14, 300, 92, moon_at=(276, 34))
    desk(c, 146, hexc('5a3a2a'))
    # wreath with n lit candles
    c.fill('ell', (220, 146, 52, 10), hexc('2f7a3a'), hexc('1c4e24'), hexc('4fa65a'), OL, 1.0)
    for k in range(4): candle(c, 186 + k * 22, 124, k < n, i)
    for k in range(10): c.fill('ell', (174 + k * 10, 146 + math.sin(k) * 3, 2.4, 2.4), hexc('c8342c'), None, None, None)
    coon_at(c, 90, blink=2 if 10 <= i <= 14 else 0, look=(1, 0.3), tail=tail_of(i, N), arms='hold', mouth=0, cheeks=1)
    reset(c)
    mug(c, 92, 120, i)
    bubble(c, 26, 14, 108, '%d. Advent' % n, 70, 12)
    return c.out()

def s_newyear(i, N=32, year='2027'):
    c = Canvas(); night_sky(c, i, hexc('05071a'), hexc('1a1a48'), 50, 2, (0, 0, 320, 120))
    # skyline
    r = random.Random(8); x = 0
    while x < 320:
        w = r.uniform(18, 34); h = r.uniform(24, 58)
        c.fill('poly', [(x, 150), (x, 150 - h), (x + w, 150 - h), (x + w, 150)], hexc('161a30'), None, None, None)
        for wy in range(int(150 - h + 6), 146, 9):
            for wx in range(int(x + 4), int(x + w - 4), 7):
                if r.random() < 0.3: c.fill('poly', [(wx, wy), (wx + 3, wy), (wx + 3, wy + 4), (wx, wy + 4)], hexc('ffd27a'), None, None, None)
        x += w + 2
    roof(c)
    for k, (fx, fy, col, off) in enumerate(((70, 40, hexc('ff5a8a'), 0), (240, 30, hexc('5ad0ff'), 10), (170, 56, hexc('ffd23a'), 20), (280, 70, hexc('7aff8a'), 5))):
        firework(c, fx, fy, ((i + off) % 16) / 14, col)
    coon_at(c, 120, blink=0, look=(0.4, -1), tail=tail_of(i, N), arms='wave' if (i // 2) % 2 else 'wave2', mouth=1, cheeks=1)
    party_hat(c, 120)
    reset(c)
    # sparkler in the raised paw
    for k in range(10):
        a = (i * 1.3 + k * 0.63); rr = 6 + (k % 3) * 3
        c.stroke([(170, 22), (170 + math.cos(a) * rr, 22 + math.sin(a) * rr)], 1, hexc('fff0b0'), curve=False)
    c.glow(170, 22, 12, hexc('fff0b0'), 0.5)
    c.text(206, 118, year, hexc('ffd23a'), 26)
    return c.out()

def s_halloween(i, N=32):
    c = Canvas(); night_sky(c, i, hexc('120a20'), hexc('3a1a3a'), 30, 6, (0, 0, 320, 110))
    moon(c, 260, 34, 18)
    c.fill('poly', [(-2, 140)] + [(x, 134 - 5 * math.sin(x / 26)) for x in range(0, 323, 8)] + [(322, 172), (-2, 172)], hexc('2a1a2a'), None, hexc('4a2a3a'), None)
    # bats
    for k in range(3):
        bx = (k * 110 + i * 6) % 360 - 20; by = 30 + k * 14 + math.sin(i / 2 + k) * 5; fl = (i + k) % 2
        c.fill('poly', [(bx - 9, by - (4 if fl else -2)), (bx - 3, by), (bx, by - 2), (bx + 3, by), (bx + 9, by - (4 if fl else -2)), (bx, by + 3)], hexc('120a14'), None, None, None)
    pumpkin(c, 236, 140, 20, i); pumpkin(c, 286, 146, 12, i + 3)
    coon_at(c, 110, blink=1 if i in (9, 24) else 0, look=(0.8, 0.2), tail=tail_of(i, N), arms='hold', mouth=1, brow=1)
    witch_hat(c, 110)
    reset(c)
    c.fill('ell', (110, 122, 14, 10), hexc('f07a1a'), hexc('b04e08'), hexc('ffb050'), OL, 1.0)
    if 14 <= i <= 26: bubble(c, 150, 14, 110, 'Süßes oder Saures!', 164, 10)
    return c.out()

def s_easter(i, N=32):
    c = Canvas(); c.vgrad((0, 0, 320, 170), hexc('8ac8f0'), hexc('e0f4ff'))
    c.fill('poly', [(-2, 116)] + [(x, 110 - 8 * math.sin(x / 40 + 1)) for x in range(0, 323, 8)] + [(322, 172), (-2, 172)], hexc('7ac05a'), None, hexc('a0dc7a'), None)
    r = random.Random(2)
    for _ in range(26):
        fx, fy = r.uniform(0, 320), r.uniform(124, 168); col = r.choice([hexc('ffffff'), hexc('ffd23a'), hexc('ff8ad0')])
        for k in range(5): c.fill('ell', (fx + 2.4 * math.cos(k * 1.256), fy + 2.4 * math.sin(k * 1.256), 1.6, 1.6), col, None, None, None)
        c.fill('ell', (fx, fy, 1.2, 1.2), hexc('ff9a20'), None, None, None)
    for (ex, ey, col, st) in ((230, 150, hexc('ff7aa8'), hexc('ffffff')), (262, 158, hexc('5ab0ff'), hexc('ffd23a')), (292, 146, hexc('ffd23a'), hexc('ff5a5a')), (40, 156, hexc('9a7aff'), hexc('ffffff'))):
        egg(c, ex, ey, col, st)
    coon_at(c, 120, blink=1 if i in (6, 21) else 0, look=(1, 0.5), tail=tail_of(i, N), arms='hold', mouth=1, cheeks=1)
    reset(c)
    # basket
    c.fill('poly', [(96, 112), (144, 112), (138, 136), (102, 136)], hexc('c89a5a'), hexc('8a6430'), None, OL, 1.0)
    c.stroke([(98, 114), (120, 88), (142, 114)], 2.2, hexc('8a6430'))
    for (ex, col) in ((108, hexc('ff7aa8')), (120, hexc('7aff8a')), (132, hexc('5ab0ff'))): egg(c, ex, 108, col, hexc('ffffff'))
    if 12 <= i <= 26: bubble(c, 160, 14, 96, 'Frohe Ostern!', 170, 11)
    return c.out()

def s_summer(i, N=32):
    c = Canvas(); c.vgrad((0, 0, 320, 120), hexc('3aa0e8'), hexc('a8e0ff'))
    c.glow(270, 30, 40, hexc('fff2a0'), 0.5); c.fill('ell', (270, 30, 16, 16), hexc('fff0a0'), hexc('ffd23a'), None, None)
    c.vgrad((0, 104, 320, 126), hexc('1a7ac8'), hexc('5ac0f0'))
    for k in range(6):
        wx = (k * 60 + i * 3) % 340 - 10
        c.stroke([(wx, 112 + k % 2 * 6), (wx + 8, 110 + k % 2 * 6), (wx + 16, 112 + k % 2 * 6)], 1.2, hexc('e0f6ff'))
    c.fill('poly', [(-2, 124), (322, 120), (322, 172), (-2, 172)], hexc('f0d49a'), hexc('d8b070'), hexc('fff0c8'), None)
    # parasol
    c.stroke([(250, 150), (240, 60)], 2.2, hexc('6b4a33'), curve=False)
    c.fill('poly', [(196, 70), (240, 46), (290, 62), (240, 62)], hexc('ff5a5a'), hexc('c83a3a'), hexc('ff9a9a'), OL, 1.1)
    coon_at(c, 120, blink=0, look=(0.2, 0.2), tail=tail_of(i, N), arms='eat', mouth=1, cheeks=1)
    sunglasses(c, 120)
    reset(c)
    # ice cream
    c.fill('poly', [(114, 92), (126, 92), (120, 112)], hexc('d8a060'), hexc('a87030'), None, OL, 0.9)
    c.fill('ell', (120, 88, 8, 7), hexc('ffb0c8'), hexc('e07a9a'), hexc('ffffff'), OL, 0.9)
    c.fill('ell', (120, 80, 6.5, 6), hexc('fff4d8'), hexc('e0d0a0'), None, OL, 0.9)
    return c.out()

def s_autumn(i, N=32):
    c = Canvas(); c.vgrad((0, 0, 320, 170), hexc('f0a860'), hexc('ffe0a8'))
    c.fill('poly', [(-2, 128)] + [(x, 122 - 6 * math.sin(x / 36)) for x in range(0, 323, 8)] + [(322, 172), (-2, 172)], hexc('b8763a'), None, hexc('d89a5a'), None)
    # kite
    kx, ky = 250 + math.sin(i / 4) * 10, 36 + math.cos(i / 5) * 6
    c.fill('poly', [(kx, ky - 18), (kx + 13, ky), (kx, ky + 22), (kx - 13, ky)], hexc('ff5a5a'), hexc('c83a3a'), hexc('ffd23a'), OL, 1.0)
    c.stroke([(kx, ky + 22), (kx - 6, ky + 34), (kx + 2, ky + 44), (kx - 4, ky + 56)], 1, hexc('3a2a2a'))
    c.stroke([(kx, ky + 4), (190, 60), (150, 74)], 0.9, hexc('3a2a2a'))
    r = random.Random(12)
    for k in range(18):
        x0, y0 = r.uniform(0, 320), r.uniform(0, 170)
        y = (y0 + i * 2.5) % 176 - 4; x = x0 + math.sin(i / 3 + k) * 8; col = r.choice([hexc('d8401a'), hexc('f08a1a'), hexc('c8a020'), hexc('8a3a1a')])
        a = i / 2 + k
        c.fill('ell', (x, y, 4, 2, a), col, None, None, OL, 0.5)
    coon_at(c, 110, blink=1 if i in (4, 19) else 0, look=(1, -0.8), tail=tail_of(i, N), arms='hold', mouth=1, cheeks=1)
    scarf(c, 110, hexc('d87a1a'), hexc('5a3a2a'), t=i / 3)
    reset(c)
    return c.out()

def s_birthday(i, N=32, name=''):
    c = Canvas(); room_bg(c, i, hexc('2a1f3a'), hexc('3c2a4a'))
    # garland
    for k in range(12):
        x = 10 + k * 26; y = 14 + 6 * math.sin(k * 0.9)
        c.fill('poly', [(x, y), (x + 14, y), (x + 7, y + 14)], [hexc('ff5a8a'), hexc('ffd23a'), hexc('5ad0ff'), hexc('7aff8a')][k % 4], None, None, OL, 0.6)
    desk(c, 146, hexc('6b4a33'))
    # cake
    c.fill('poly', [(196, 116), (284, 116), (284, 146), (196, 146)], hexc('fff0e0'), hexc('e0c8b0'), None, OL, 1.1)
    c.fill('poly', [(196, 116), (284, 116), (284, 124), (196, 124)], hexc('ff8ad0'), None, None, None)
    for k in range(5): candle(c, 206 + k * 17, 98, True, i + k)
    r = random.Random(1)
    for k in range(40):
        x0, y0 = r.uniform(0, 320), r.uniform(0, 170); y = (y0 + i * 3) % 176 - 4
        c.fill('poly', [(x0, y), (x0 + 3, y + 1), (x0 + 2, y + 4), (x0 - 1, y + 3)], r.choice([hexc('ff5a8a'), hexc('ffd23a'), hexc('5ad0ff'), hexc('7aff8a')]), None, None, None)
    coon_at(c, 100, blink=2 if 8 <= i <= 12 else 0, look=(0.8, 0.3), tail=tail_of(i, N), arms='wave' if (i // 2) % 2 else 'wave2', mouth=1, cheeks=1)
    party_hat(c, 100)
    reset(c)
    bubble(c, 150, 30, 116, 'Alles Gute!' if not name else 'Alles Gute, %s!' % name, 160, 11)
    return c.out()

def s_holiday(i, N=32, title='Feiertag!'):
    c = Canvas(); c.vgrad((0, 0, 320, 170), hexc('7ac0f0'), hexc('d8f0ff'))
    c.fill('poly', [(-2, 130)] + [(x, 124 - 6 * math.sin(x / 40)) for x in range(0, 323, 8)] + [(322, 172), (-2, 172)], hexc('6aac4a'), None, hexc('8ac86a'), None)
    for tx in (40, 280):
        c.stroke([(tx, 150), (tx, 60)], 6, hexc('6b4a33'), curve=False)
        c.fill('ell', (tx, 52, 30, 26), hexc('4a9a4a'), hexc('2f6a2e'), hexc('7ccc6a'), OL, 1.0)
    sw = math.sin(i / N * 2 * math.pi) * 4
    c.stroke([(40, 90), (100, 128 + sw), (160, 134 + sw), (220, 128 + sw), (280, 90)], 2, hexc('d8c8a0'))
    c.fill('blob', [[(80, 118 + sw), (120, 140 + sw), (200, 140 + sw), (240, 118 + sw)], [(240, 118 + sw), (200, 132 + sw), (120, 132 + sw), (80, 118 + sw)]], hexc('ff8a1f'), hexc('c25a0c'), hexc('ffb35c'), OL, 1.0)
    c.sc = 0.62; c.ox = 160 - 160 * 0.62; c.oy = 40 + sw
    raccoon(c, 160, 0, blink=1, look=(0, 0), tail=0, arms='hold', mouth=1, headdy=4, cheeks=1)
    reset(c)
    bubble(c, 104, 10, 112, title, 150, 12)
    return c.out()

# ---------- Embo's needs (embo_pet.c: tags hungry, tired, sad) ----------
def bowl(c, x, y, food=0.0):
    c.fill('ell', (x, y, 24, 8), hexc('3a7ad8'), hexc('1e4a9a'), hexc('8ab8ff'), OL, 1.0)
    c.fill('ell', (x, y - 3, 20, 4), hexc('1e3a6a'), None, None, None)
    if food > 0:
        c.fill('ell', (x, y - 4, 16 * food, 3 * food), hexc('c89a5a'), None, None, None)

def s_hungry(i, N=32):
    c = Canvas(); room_bg(c, i, hexc('241c2a'), hexc('342838')); window(c, i); desk(c)
    look = (0.9, 0.9) if (i % 16) < 9 else (0.5, -0.6)
    coon_at(c, 110, blink=0, look=look, tail=tail_of(i, N) * 0.4, arms='hold', mouth=0, brow=1, ear=(-3, -3), headdy=3)
    reset(c)
    bowl(c, 196, 140)
    # tummy rumble
    ph = (i % 8) / 8
    if ph < 0.5:
        for k in range(3):
            a = -0.5 + k * 0.5; r = 30 + ph * 10
            c.stroke([(110 + math.cos(a) * r * 0.9, 124 + math.sin(a) * r * 0.25), (110 + math.cos(a) * (r + 6), 124 + math.sin(a) * (r + 6) * 0.25)], 1.4, hexc('ffd27a'))
    if 10 <= i <= 26:
        bubble(c, 150, 18, 70, 'Hunger ...', 160, 11)
        apple(c, 252, 30, r=6)
    return c.out()

def s_tired(i, N=32):
    c = Canvas(); room_bg(c, i, hexc('1a1626'), hexc('282036')); window(c, i, moon_at=(276, 34)); desk(c)
    # pillow
    c.fill('ell', (206, 138, 34, 12), hexc('e8e2f4'), hexc('b8b0cc'), hexc('ffffff'), OL, 1.0)
    yawn = 8 <= i <= 14
    lid = 0.9 + 0.3 * math.sin(i / N * 2 * math.pi * 2)
    coon_at(c, 110, blink=2 if 20 <= i <= 26 else 0, look=(0, 0.4), tail=tail_of(i, N) * 0.3, arms='hold',
            mouth=1 if yawn else 0, sleepy=0 if 20 <= i <= 26 else lid, ear=(-2, -2), headdy=3 + (2 if 20 <= i <= 26 else 0))
    reset(c)
    if 18 <= i <= 30: zzz(c, i / 3, 150, 52)
    return c.out()

def s_sulk(i, N=32):
    c = Canvas(); room_bg(c, i, hexc('1e1c26'), hexc('2a2834')); window(c, i); desk(c)
    coon_at(c, 110, blink=0, look=(-0.6, 0.8), tail=tail_of(i, N) * 0.2, arms='hold', mouth=0, brow=2, ear=(-6, -6), headdy=5)
    reset(c)
    # small rain cloud above Embo
    cx = 110 + math.sin(i / N * 2 * math.pi) * 4
    for (dx, dy, r) in ((-12, 0, 10), (0, -6, 12), (13, 0, 10)):
        c.fill('ell', (cx + dx, 12 + dy, r, r * 0.8), hexc('7a8094'), hexc('545a6c'), hexc('a0a6b8'), None)
    for k in range(5):
        y = 22 + ((i * 3 + k * 7) % 22)
        c.stroke([(cx - 12 + k * 6, y), (cx - 13 + k * 6, y + 4)], 1.2, hexc('8ad0ff'), curve=False)
    if 14 <= i <= 26: bubble(c, 170, 24, 60, 'Hmpf.', 178, 11)
    return c.out()
