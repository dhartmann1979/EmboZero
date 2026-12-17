#!/usr/bin/env python3
"""Stellt Embo frei: rendert die Figur aus tools/embo zweimal (auf Schwarz und auf Weiß) und berechnet daraus
Farbe + Alphakanal. Schreibt docs/brand/embo/embo-freigestellt.png, embo-kopf.png und embo-kopf-rund.png
(ohne Halstuch, für kleine Symbole). Dauert einige Minuten (Supersampling)."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image
R = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(R / 'tools/embo'))
import lib3  # noqa: E402
from coon import raccoon  # noqa: E402

def render(fn, w, h, sc, ox, oy):
    ims = []
    for bg in ((0, 0, 0), (255, 255, 255)):
        c = lib3.Canvas(w, h, bg=bg, ox=ox * sc, oy=oy * sc, sc=sc)
        fn(c)
        ims.append(np.asarray(c.im.resize((w, h), Image.LANCZOS)).astype(np.float32))
    b, wh = ims
    a = np.clip(1 - (wh - b).mean(axis=2) / 255.0, 0, 1)
    col = np.where(a[..., None] > 0.003, b / np.maximum(a[..., None], 1e-3), 0)
    return Image.fromarray(np.dstack([np.clip(col, 0, 255), a * 255]).astype(np.uint8), 'RGBA')

if __name__ == '__main__':
    out = R / 'docs/brand/embo'
    full = render(lambda c: raccoon(c, 0, 0, look=(0.3, 0.2)), 1024, 1024, 5.6, 75, 18)
    full.save(out / 'embo-freigestellt.png')
    head = full.crop((128, 150, 714, 628))
    head.save(out / 'embo-kopf.png')
    rund = head.copy(); px = rund.load()
    for y in range(rund.height - 45, rund.height):  # Halstuch-Spitze unten entfernen
        for x in range(rund.width):
            r, g, b_, _ = px[x, y]
            if r > 150 and g < 170 and b_ < 90:
                px[x, y] = (0, 0, 0, 0)
    rund.save(out / 'embo-kopf-rund.png')
