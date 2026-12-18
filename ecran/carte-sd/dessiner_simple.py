#!/usr/bin/env python3
"""Redessine les écussons GoalDock simples : python3 ecran/carte-sd/dessiner_simple.py (demande Pillow).
Une plaque inclinée, un anneau qui se remplit avec le rang, et 1 à 3 barres pour le niveau."""
import pathlib
from PIL import Image, ImageDraw
D = pathlib.Path(__file__).resolve().parent / "icons-simple"
RANGS = [("Bronze", (205, 127, 50)), ("Silver", (190, 195, 210)), ("Gold", (255, 200, 40)), ("Platinum", (70, 220, 220)),
         ("Diamond", (60, 140, 255)), ("Champion", (170, 80, 255)), ("Grand_champion", (255, 50, 80)), ("Supersonic_legend", (255, 255, 255))]
K, N = 4, 240                                   # suréchantillonnage, taille finale

def ecusson(i, c, niveau):
    im = Image.new("RGBA", (N * K, N * K)); d = ImageDraw.Draw(im)
    p = lambda *v: [(x * K, y * K) for x, y in v]
    nuit = tuple(int(v * .16 + b) for v, b in zip(c, (8, 14, 34)))
    d.polygon(p((62, 8), (236, 8), (178, 232), (4, 232)), fill=c)
    d.polygon(p((72, 20), (220, 20), (168, 220), (20, 220)), fill=nuit)
    cx, cy, r = 124, 96, 54
    b = lambda q: [(cx - q) * K, (cy - q) * K, (cx + q) * K, (cy + q) * K]
    d.arc(b(r), 0, 360, fill=tuple(v // 3 + 12 for v in c), width=15 * K)
    d.arc(b(r), -90, -90 + 360 * (i + 1) / 8, fill=c, width=15 * K)
    d.ellipse(b(17), fill=c)
    for k in range(niveau):                     # barres inclinées comme la plaque
        x = 100 - (niveau * 34 - 10) / 2 + k * 34
        d.polygon(p((x + 8, 170), (x + 32, 170), (x + 24, 202), (x, 202)), fill=c)
    return im.resize((N, N), Image.LANCZOS)

if __name__ == "__main__":
    D.mkdir(exist_ok=True)
    for i, (nom, c) in enumerate(RANGS):
        for n in ([3] if i == 7 else [1, 2, 3]):
            ecusson(i, c, n).save(D / (f"{nom}.png" if i == 7 else f"{nom}{n}.png"))
    print(len(list(D.glob("*.png"))), "écussons")
