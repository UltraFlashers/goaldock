# Dessine le but et la balle de l'écran « POTEAU ! » et crée GoalDock/images_but.h
#   pip install numpy pillow      puis      python dessiner_but.py
# Dessins originaux, calculés ici. La couche « teinte » prend la couleur de l'équipe sur l'écran.
import os, numpy as np
from PIL import Image, ImageDraw, ImageFilter

ICI = os.path.dirname(os.path.abspath(__file__))
W, H, X0, Y0 = 164, 144, 4, 18            # zone dessinée et sa place sur l'écran
S = 6                                      # finesse du calcul
BG = np.array([10, 18, 45.])
GX0, GX1, GY0, GY1 = 30 - X0, 142 - X0, 74 - Y0, 154 - Y0   # axes des poteaux, barre, sol
BX0, BX1, BY0, BY1 = 50 - X0, 122 - X0, 90 - Y0, 141 - Y0   # fond du but


def calque(f, flou=0):
    im = Image.new("L", (W * S, H * S)); f(ImageDraw.Draw(im))
    if flou: im = im.filter(ImageFilter.GaussianBlur(flou * S))
    return np.asarray(im.resize((W, H), Image.LANCZOS), float) / 255


def p(*xy): return [(x * S, y * S) for x, y in xy]


def cadre(ep, dec=0):
    def f(d):
        r, e = 13, ep / 2
        d.rounded_rectangle([(GX0 - e) * S, (GY0 - e + dec) * S, (GX1 + e) * S, (GY1 + 40) * S], (r + e) * S, fill=255)
        d.rounded_rectangle([(GX0 + e) * S, (GY0 + e + dec) * S, (GX1 - e) * S, (GY1 + 50) * S], max(0, r - e) * S, fill=0)
        d.rectangle([0, GY1 * S, W * S, H * S], fill=0)
    return f


yy, xx = np.mgrid[0:H, 0:W].astype(float)
base = np.tile(BG, (H, W, 1)); teinte = np.zeros((H, W))

# sol : pelouse en perspective, qui s'efface vers les bords
sol = yy >= GY1
prof = np.clip((yy - GY1) / (H - GY1), 0, 1)
bande = (np.floor((xx - W / 2) / (14 + 22 * prof)) % 2) * .25 + .75
fade = np.clip(1 - np.abs(xx - W / 2) / (W / 2), 0, 1) ** .6 * (1 - prof) ** 1.1
for k, c in enumerate((24, 92, 58)):
    base[..., k] = np.where(sol, BG[k] + (c - BG[k]) * fade * bande, base[..., k])
teinte += np.where(sol, np.exp(-prof * 5) * fade * .35, 0)

# intérieur : parois sombres, fond éclairé
dedans = calque(lambda d: (d.rounded_rectangle([GX0 * S, GY0 * S, GX1 * S, (GY1 + 40) * S], 13 * S, fill=255), d.rectangle([0, GY1 * S, W * S, H * S], fill=0)))
fond = calque(lambda d: d.rectangle([BX0 * S, BY0 * S, BX1 * S, BY1 * S], fill=255), 1.2)
plancher = calque(lambda d: d.polygon(p((GX0, GY1), (GX1, GY1), (BX1, BY1), (BX0, BY1)), fill=255))
base *= (1 - dedans * .72)[..., None]
lum = np.exp(-(((xx - W / 2) / 44) ** 2 + ((yy - BY1) / 34) ** 2))
teinte += dedans * (.05 + .22 * lum * fond + .13 * plancher)

# filet à mailles hexagonales sur chaque paroi
def maille(nx, ny, coin):
    def f(d):
        (ax, ay), (bx, by), (cx, cy), (ex, ey) = coin          # haut gauche, haut droit, bas droit, bas gauche
        def q(u, v):
            return (((1 - u) * (1 - v) * ax + u * (1 - v) * bx + u * v * cx + (1 - u) * v * ex) * S,
                    ((1 - u) * (1 - v) * ay + u * (1 - v) * by + u * v * cy + (1 - u) * v * ey) * S)
        for j in range(-1, ny + 2):
            for i in range(-1, nx + 2):
                cu, cv = (i + .5 * (j % 2)) / nx, j / ny
                pts = [(cu + a / nx, cv + b / ny) for a, b in ((0, -2 / 3), (.5, -1 / 3), (.5, 1 / 3), (0, 2 / 3))]
                for a, b in zip(pts, pts[1:]):
                    if all(-.001 <= t <= 1.001 for t in a + b): d.line([q(*a), q(*b)], fill=255, width=int(.85 * S))
    return f
g0, g1, h0 = GX0 + 3, GX1 - 3, GY0 + 3
filet = calque(maille(10, 8, ((BX0, BY0), (BX1, BY0), (BX1, BY1), (BX0, BY1)))) * .62
filet += calque(maille(10, 3, ((g0, h0), (g1, h0), (BX1, BY0), (BX0, BY0)))) * .5
filet += calque(maille(4, 8, ((g0, h0), (BX0, BY0), (BX0, BY1), (g0, GY1)))) * .5
filet += calque(maille(4, 8, ((BX1, BY0), (g1, h0), (g1, GY1), (BX1, BY1)))) * .5
aretes = calque(lambda d: [d.line(p(*l), fill=255, width=S) for l in (((BX0, BY0), (BX1, BY0)), ((BX0, BY0), (BX0, BY1)), ((BX1, BY0), (BX1, BY1)), ((BX0, BY1), (BX1, BY1)),
        ((GX0, GY1), (BX0, BY1)), ((GX1, GY1), (BX1, BY1)), ((g0 + 3, h0 + 3), (BX0, BY0)), ((g1 - 3, h0 + 3), (BX1, BY0)))]) * .45
filet = np.clip(filet + aretes, 0, 1) * dedans
base += filet[..., None] * np.array([105, 115, 140.]); teinte += filet * .22

# cadre lumineux : halo, tube coloré, reflet blanc
teinte += (calque(cadre(8), 7) * .75 + calque(cadre(8), 2.5) * .35) * np.where(sol, .35, 1)
tube = calque(cadre(8)); base *= (1 - tube)[..., None]; teinte *= 1 - tube
teinte += tube * .5 + calque(cadre(5), .6) * tube * .5
base += (calque(cadre(2, -1), .5) * tube)[..., None] * 150

# bords adoucis : le dessin se fond dans l'écran
m = np.clip(np.minimum(np.minimum(xx, W - 1 - xx) / 10, np.minimum(yy, H - 1 - yy) / 10), 0, 1)
m = np.maximum(m, tube); base = BG + (base - BG) * m[..., None]; teinte *= m

# ---- balle : sphère de métal, douze plaques biseautées, joints et voyants à la couleur de l'équipe ----
N, R, Q = 42, 19.3, 8
v, u = np.mgrid[0:N * Q, 0:N * Q]; u = ((u + .5) / Q - N / 2) / R; v = ((v + .5) / Q - N / 2) / R
r2 = u * u + v * v; ok = r2 < 1; z = np.sqrt(np.clip(1 - r2, 0, 1)); n = np.stack([u, v, z], -1)
g = (1 + 5 ** .5) / 2
ico = np.array([q for a in (-1, 1) for b in (-g, g) for q in ((0, a, b), (a, b, 0), (b, 0, a))]); ico /= np.linalg.norm(ico[0])
def rot(a, b):
    ca, sa, cb, sb = np.cos(a), np.sin(a), np.cos(b), np.sin(b)
    return np.array([[ca, 0, sa], [0, 1, 0], [-sa, 0, ca]]) @ np.array([[1, 0, 0], [0, cb, -sb], [0, sb, cb]])
F = ico @ rot(.42, .30).T
d = n @ F.T; o = np.argsort(-d, -1)
d1 = np.take_along_axis(d, o[..., :1], -1)[..., 0]; d2 = np.take_along_axis(d, o[..., 1:2], -1)[..., 0]
e = d1 - d2                                # écart au joint le plus proche
fc = F[o[..., 0]]; ang = np.arccos(np.clip(d1, -1, 1))
def pas(x, a, b): return np.clip((x - a) / (b - a), 0, 1)
joint = 1 - pas(e, .045, .085)             # rainure lumineuse
biseau = (1 - pas(e, .10, .24)) * (1 - joint)
bague = pas(ang, .17, .20) * (1 - pas(ang, .25, .28)); voyant = 1 - pas(ang, .09, .13)
nb = n + biseau[..., None] * (n - fc) * .9; nb /= np.linalg.norm(nb, axis=-1, keepdims=True)
lum = np.array([-.45, -.65, .62]); lum /= np.linalg.norm(lum)
dif = np.clip(nb @ lum, 0, 1); ref = 2 * (nb @ lum)[..., None] * nb - lum; spec = np.clip(ref[..., 2], 0, 1)
ton = .82 + .18 * np.sin(np.arange(12) * 2.4)[o[..., 0]]   # plaques légèrement différentes
alb = np.array([196, 204, 220.]) * ton[..., None]
alb = alb * (1 - .62 * bague)[..., None] * (1 - joint * .9)[..., None] * (1 - voyant * .7)[..., None]
col = alb * (.17 + .88 * dif)[..., None] + ((spec ** 30 * 170 + spec ** 5 * 26) * (1 - joint))[..., None]
feu = np.maximum(joint * np.clip(.45 + z * .7, 0, 1), voyant * .95)
col += (np.clip(feu - .55, 0, 1) * 110)[..., None]          # coeur presque blanc
bord = np.clip((1 - z) ** 2.2 * np.clip(.35 + v * .9 + u * .3, 0, 1) * .95 + feu * .95, 0, 1)
def red(a): return a.reshape(N, Q, N, Q, *a.shape[2:]).mean((1, 3))
al = red(ok.astype(float)); bc = red(np.clip(col, 0, 255) * ok[..., None]) / np.maximum(al, .001)[..., None]; bt = red(bord * ok) / np.maximum(al, .001)


def c565(a):
    a = np.clip(a, 0, 255).astype(int); return ((a[..., 0] >> 3) << 11 | (a[..., 1] >> 2) << 5 | a[..., 2] >> 3).ravel()
def l8(a): return (np.clip(a, 0, 1) * 255).astype(int).ravel()
def tab(t, nom, v):
    L = ["const %s %s[] PROGMEM = {" % (t, nom)]; v = list(map(str, v))
    return "\n".join(L + [",".join(v[i:i + 40]) + "," for i in range(0, len(v), 40)] + ["};\n"])

# tramage léger avant le passage en 565, pour éviter les paliers dans les dégradés
bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16
tr = np.tile(bayer, (H // 4 + 1, W // 4 + 1))[:H, :W, None] * np.array([7, 3, 7])
tr = tr * (np.abs(base - BG).max(-1) > 1.5)[..., None]   # le fond uni reste uni
with open(os.path.join(ICI, "..", "GoalDock", "images_but.h"), "w", newline="\n") as f:
    f.write("// Créé par ecran/images/dessiner_but.py : ne pas modifier à la main\n#pragma once\n#include <Arduino.h>\n"
            f"#define BUT_X {X0}\n#define BUT_Y {Y0}\n#define BUT_W {W}\n#define BUT_H {H}\n#define BALLE_N {N}\n")
    f.write(tab("uint16_t", "butBase", c565(base + tr)) + tab("uint8_t", "butTeinte", l8(teinte)))
    f.write(tab("uint16_t", "balleBase", c565(bc)) + tab("uint8_t", "balleTeinte", l8(bt)) + tab("uint8_t", "balleAlpha", l8(al)))
print("images_but.h :", round((W * H * 3 + N * N * 4) / 1024), "Ko")
