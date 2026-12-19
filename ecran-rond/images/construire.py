#!/usr/bin/env python3
"""Range les images, les écussons et les lettres de l'écran rond dans GoalDockRond/images.h (en PNG compressé).
   pip install numpy pillow fonttools brotli segno      puis      python construire.py"""
import io, pathlib
import segno
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
I = pathlib.Path(__file__).resolve().parent
SORTIE = I.parent / "GoalDockRond" / "images.h"
ICONES = I.parent.parent / "ecran" / "carte-sd" / "icons"
CH = "0123456789"
MAJ = " !ABCDEFGHIJKLMNOPQRSTUVWXYZÉÊÈÀÇ0123456789%:+-.'"
TOUT = "".join(chr(c) for c in range(32, 127)) + "ÀÂÄÇÈÉÊËÎÏÔÖÙÛÜàâäçèéêëîïôöùûüñßœ’°…–"
# nom, graisse, taille, lettres
POLICES = [("F220", 800, 220, CH), ("F150", 800, 150, CH), ("F124", 800, 124, CH + "BUT!% "), ("F74", 800, 74, MAJ), ("F56", 800, 56, CH + ":+. km/h-"),
           ("F46", 800, 46, TOUT), ("F34", 600, 34, TOUT), ("F26", 600, 26, TOUT)]
out = ["// Créé par ecran-rond/images/construire.py : ne pas modifier à la main", "#pragma once", "#include <Arduino.h>",
       "struct Lettre { uint16_t c, x, y; uint8_t w, h; int8_t dx; int16_t dy; uint8_t av; };   // place dans la planche, décalage, avance",
       "struct Police { const uint8_t* png; uint32_t taille; const Lettre* l; uint8_t n; uint16_t W, H; uint8_t* pix; };"]
total = 0


def octets(nom, b):
    global total
    total += len(b)
    out.append(f"const uint8_t {nom}[] PROGMEM = {{")
    out.extend(",".join(map(str, b[i:i + 64])) + "," for i in range(0, len(b), 64))
    out.append("};")


def png(im):
    f = io.BytesIO(); im.save(f, "PNG", optimize=True); return f.getvalue()


ttf = {}
for p in (600, 800):
    f = TTFont(I / "polices" / f"sc{p}.woff2"); f.flavor = None; b = io.BytesIO(); f.save(b); ttf[p] = (b.getvalue(), f.getBestCmap())
for nom, graisse, taille, lettres in POLICES:
    ft = ImageFont.truetype(io.BytesIO(ttf[graisse][0]), taille); W = 600; x = y = hl = 0; L = []; pl = Image.new("L", (W, 2400))
    for c in sorted(set(lettres)):
        if ord(c) not in ttf[graisse][1]: print("absent de la police :", nom, c); continue
        x0, y0, x1, y1 = ft.getbbox(c, anchor="ls"); w, h = max(0, x1 - x0), max(0, y1 - y0)
        if c == " ": w = h = 0
        if x + w + 1 > W: x, y, hl = 0, y + hl + 1, 0
        if w: ImageDraw.Draw(pl).text((x - x0, y - y0), c, fill=255, font=ft, anchor="ls")
        L.append(f"{{{ord(c)},{x},{y},{w},{h},{x0},{y0},{round(ft.getlength(c))}}}"); x += w + 1; hl = max(hl, h)
    H = y + hl; octets(nom + "_PNG", png(pl.crop((0, 0, W, H))))
    out.append(f"const Lettre {nom}_L[] = {{" + ",".join(L) + "};")
    out.append(f"Police {nom} = {{{nom}_PNG, sizeof({nom}_PNG), {nom}_L, {len(L)}, {W}, {H}, nullptr}};")
for n in ("but", "balle124", "balle84", "boum"):
    octets("IMG_" + n, (I / f"{n}.png").read_bytes())
noms = []
for r in ("Bronze", "Silver", "Gold", "Platinum", "Diamond", "Champion", "Grand_champion"): noms += [f"{r}{t}" for t in (1, 2, 3)]
for i, n in enumerate(noms + ["Supersonic_legend"]):
    im = Image.open(ICONES / f"{n}.png").convert("RGBA").resize((204, 204), Image.LANCZOS)
    octets(f"ICO_{i}", png(im.quantize(192, Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)))
out.append("struct Fichier { const uint8_t* d; uint32_t n; };")
out.append("const Fichier ICONES[] = {" + ",".join(f"{{ICO_{i},sizeof(ICO_{i})}}" for i in range(22)) + "};   // rang * 3 + niveau")
# QR codes du réglage Wi-Fi
for nom, t in (("QR_WIFI", "WIFI:T:WPA;S:GoalDock;P:goaldock;;"), ("QR_PAGE", "http://192.168.4.1/wifi")):
    q = [list(r) for r in segno.make(t, error="m", micro=False).matrix]
    out.append(f"#define {nom}_N {len(q)}\nconst uint8_t {nom}[] = {{" + ",".join(str(int(bool(v))) for r in q for v in r) + "};")
SORTIE.write_text("\n".join(out) + "\n", encoding="utf-8")
print(f"images.h : {total / 1024:.0f} Ko")
