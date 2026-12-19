#!/usr/bin/env python3
"""Assemble index.html + style.css + app.js + polices en un seul fichier compressé
dans web_assets.h, pour les deux écrans. À relancer après chaque modification du site :
    python3 ecran/web/build.py
"""
import base64, gzip, pathlib
W = pathlib.Path(__file__).resolve().parent
OUT = [W.parent / "GoalDock" / "web_assets.h", W.parent.parent / "ecran-rond" / "GoalDockRond" / "web_assets.h"]   # les deux écrans

def font(name, weight, f):
    b = base64.b64encode((W / "fonts" / f).read_bytes()).decode()
    return f'@font-face{{font-family:"{name}";font-weight:{weight};font-display:swap;src:url(data:font/woff2;base64,{b})format("woff2")}}'

def page():
    css = font("Saira Condensed", 600, "sc600.woff2") + font("Saira Condensed", 800, "sc800.woff2") + font("Saira", 500, "s500.woff2")
    css += "".join(l.strip() for l in (W / "style.css").read_text("utf-8").splitlines())
    js = "\n".join(l.strip() for l in (W / "app.js").read_text("utf-8").splitlines())
    return (W / "index.html").read_text("utf-8").replace("/*CSS*/", css).replace("/*JS*/", js)

if __name__ == "__main__":
    gz = gzip.compress(page().encode("utf-8"), 9, mtime=0)
    rows = "\n".join("  " + ",".join(str(b) for b in gz[i:i + 32]) + "," for i in range(0, len(gz), 32))
    for o in OUT: o.write_text("// Généré par ecran/web/build.py : ne pas modifier à la main\n#pragma once\n#include <Arduino.h>\n"
                   f"const size_t WEB_GZ_LEN = {len(gz)};\nconst uint8_t WEB_GZ[] PROGMEM = {{\n{rows}\n}};\n", encoding="utf-8")
    print(f"web_assets.h : {len(gz) / 1024:.1f} Ko compressés")
