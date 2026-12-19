# Dessine l'explosion de l'écran « BOUM ! » et crée GoalDock/images_boum.h
#   pip install numpy pillow      puis      python dessiner_boum.py
# Dessin original, calculé ici.
import os, numpy as np
from PIL import Image, ImageDraw, ImageFilter

ICI = os.path.dirname(os.path.abspath(__file__))
W, H, X0, Y0, Q = 164, 152, 4, 14, 3
BG = np.array([10, 18, 45.])
rng = np.random.default_rng(11)
w, h = W * Q, H * Q
yy, xx = np.mgrid[0:h, 0:w].astype(float)
cx, cy = w / 2, h * .53
x, y = (xx - cx) / Q, (yy - cy) / Q


def bruit(taille, octaves=4, graine=0):
    r = np.random.default_rng(graine); t = np.zeros((h, w)); a = 1; s = 0
    for k in range(octaves):
        c = taille * Q / 2 ** k
        g = Image.fromarray(r.random((int(h / c) + 3, int(w / c) + 3)).astype(np.float32))
        t += a * np.asarray(g.resize((int((int(w / c) + 3) * c), int((int(h / c) + 3) * c)), Image.BICUBIC))[:h, :w]; s += a; a *= .55
    return t / s


def rampe(t, pts):
    t = np.clip(t, 0, 1); k = [p[0] for p in pts]
    return np.stack([np.interp(t, k, [p[1][i] for p in pts]) for i in range(3)], -1)


# déformation : donne des volutes plutôt que des taches
dx, dy = (bruit(26, 3, 1) - .5) * 26, (bruit(26, 3, 2) - .5) * 26
X, Y = x + dx, y * 1.12 + dy; r = np.hypot(X, Y)
n = bruit(20, 5, 3); fin = bruit(8, 4, 4)
img = np.tile(BG, (h, w, 1))

# lueur dans le noir
img += np.exp(-(np.hypot(x, y) / 42) ** 2)[..., None] * np.array([120, 42, 8])
# fumée autour, éclairée par en dessous
f = np.clip((62 + (n - .5) * 60 - r) / 14, 0, 1); ombre = np.clip(.5 + (fin - .5) * 2.4 - y / 130, .15, 1)
fum = np.array([54, 42, 48]) * ombre[..., None] + np.exp(-(r / 46) ** 2)[..., None] * np.array([150, 46, 8])
img = img * (1 - f[..., None] * .88) + fum * f[..., None] * .88
# boule de feu
ch = 1.18 - r / 46 + (n - .5) * 1.25 + (fin - .5) * .75
feu = rampe(ch, [(0, (70, 12, 6)), (.22, (170, 30, 6)), (.45, (246, 98, 12)), (.68, (255, 178, 42)), (.88, (255, 236, 150)), (1, (255, 255, 240))])
a = np.clip(ch / .22, 0, 1)[..., None]; img = img * (1 - a) + feu * a

# étincelles : traits fins qui partent du centre
im = Image.new("L", (w, h)); d = ImageDraw.Draw(im)
for _ in range(40):
    an = rng.uniform(0, 2 * np.pi); r0 = rng.uniform(36, 60); l = rng.uniform(8, 20)
    p0 = (cx + np.cos(an) * r0 * Q, cy + np.sin(an) * r0 * Q); p1 = (cx + np.cos(an) * (r0 + l) * Q, cy + np.sin(an) * (r0 + l) * Q)
    ep, vif = rng.uniform(2.2, 4.2), rng.uniform(.6, 1)     # traînée : fine et sombre au départ, vive au bout
    for k in range(24):
        t = k / 23; q = [p0[j] + (p1[j] - p0[j]) * t for j in (0, 1)]; e = ep * (.25 + .75 * t)
        d.ellipse([q[0] - e, q[1] - e, q[0] + e, q[1] + e], fill=int(255 * vif * t ** 1.2))
net = np.asarray(im, float) / 255; halo = np.asarray(im.filter(ImageFilter.GaussianBlur(7)), float) / 255
img += net[..., None] * np.array([255, 205, 110]) + halo[..., None] * np.array([255, 96, 20]) * 1.1

# débris : morceaux de tôle et deux roues
im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
def pt(px, py): return (cx + px * Q, cy + py * Q)
for px, py, s, an in ((-58, -34, 6, .4), (46, -50, 7, 1.1), (63, 6, 5, 2.2), (-42, 44, 6, 2.9), (-66, 10, 4, .9), (30, 50, 4, .2), (-20, -62, 4, 1.9), (14, -64, 5, .7)):
    c = [(px + np.cos(an + k) * s * m, py + np.sin(an + k) * s * m) for k, m in ((0, 1.3), (1.3, .9), (2.7, 1.2), (4.4, 1))]
    d.polygon([pt(*q) for q in c], fill=(84, 92, 112)); v = min(c, key=lambda q: np.hypot(*q)); i = c.index(v)
    d.line([pt(*c[i - 1]), pt(*v), pt(*c[(i + 1) % 4])], fill=(255, 170, 70), width=3)      # arête éclairée par le feu
for px, py, s, k in ((-52, -8, 11, .72), (56, 32, 10, .8)):
    for rr, c in ((1, (14, 14, 20)), (.62, (150, 158, 176)), (.46, (46, 50, 64)), (.18, (196, 204, 220))):
        d.ellipse([*pt(px - s * rr * k, py - s * rr), *pt(px + s * rr * k, py + s * rr)], fill=c)
    for j in range(5):
        an = j * 1.2566; d.line([pt(px, py), pt(px + np.cos(an) * s * .55 * k, py + np.sin(an) * s * .55)], fill=(150, 158, 176), width=4)
    b = (0, 70) if px > 0 else (290, 360)
    d.arc([*pt(px - s * k, py - s), *pt(px + s * k, py + s)], *((120, 250) if px > 0 else (-70, 60)), fill=(255, 150, 50), width=4)
petit = np.asarray(im.resize((W, H), Image.LANCZOS), float)

# bords fondus, tramage léger, passage en 565
jy, jx = np.mgrid[0:H, 0:W]
m = np.clip(np.minimum(np.minimum(jx, W - 1 - jx) / 8, np.minimum(jy, H - 1 - jy) / 8), 0, 1)[..., None]
petit = BG + (petit - BG) * m
bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16
tr = np.tile(bayer, (H // 4 + 1, W // 4 + 1))[:H, :W, None] * np.array([7, 3, 7]) * (np.abs(petit - BG).max(-1) > 1.5)[..., None]
q = np.clip(petit + tr, 0, 255).astype(int); v = ((q[..., 0] >> 3) << 11 | (q[..., 1] >> 2) << 5 | q[..., 2] >> 3).ravel().astype(str)
with open(os.path.join(ICI, "..", "GoalDock", "images_boum.h"), "w", newline="\n") as fi:
    fi.write("// Créé par ecran/images/dessiner_boum.py : ne pas modifier à la main\n#pragma once\n#include <Arduino.h>\n"
             f"#define BOUM_X {X0}\n#define BOUM_Y {Y0}\n#define BOUM_W {W}\n#define BOUM_H {H}\nconst uint16_t boumImg[] PROGMEM = {{\n")
    fi.write("\n".join(",".join(v[i:i + 40]) + "," for i in range(0, len(v), 40)) + "\n};\n")
print("images_boum.h :", round(W * H * 2 / 1024), "Ko")
