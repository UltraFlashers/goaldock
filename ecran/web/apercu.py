#!/usr/bin/env python3
"""Sert le site avec des données fictives, pour le modifier sans ESP32 :
    python3 ecran/web/apercu.py      puis http://localhost:8080   (--direct : simule un match)
"""
import http.server, json, random, sys, time, urllib.parse
import build
random.seed(7)
DIRECT, T0 = "--direct" in sys.argv, time.time()
cfg = dict(pseudo="Joueur", show=[1, 1, 1, 0, 0, 0, 0, 0], page=[1, 1, 1, 1], rot=8, bright=80, ledb=60, ip="192.168.1.42", sd=False, wifi="Maison", setup=False, maj=True, ver="1.0.0", rssi=-54, up=8040)
MODES = ["1v1 Duel", "2v2 Doubles", "3v3 Standard", "Hoops", "Rumble", "Dropshot", "Snow Day", "Heatseeker"]
ranks = [dict(m=i, mode=MODES[i], r=r, tier=t, div=d, mmr=m) for i, (r, t, d, m) in enumerate([(3, 2, 3, 724), (4, 2, 2, 936), (3, 2, 3, 749), (2, 3, 4, 629), (0, 1, 1, 0), (2, 2, 4, 543), (0, 1, 1, 0), (0, 1, 1, 0)])]
hist, rev, now = [], 1, int(time.time())
for i in range(46):
    u, t = random.randint(0, 7), random.randint(0, 5)
    u += u == t
    ts = now - i * 5400
    hist.append(dict(ts=ts, d=time.strftime("%d/%m %H:%M", time.localtime(ts)), m=random.choice([0, 1, 1, 1, 2, 2, 3]), u=u, t=t, w=int(u > t), ot=int(abs(u - t) == 1 and random.random() < .3), rk=int(random.random() < .8), g=min(u, random.randint(0, 3)), a=random.randint(0, 2), sv=random.randint(0, 4), org=random.randint(0, 1)))

class H(http.server.BaseHTTPRequestHandler):
    maj = 0
    def out(s, b, t="application/json"):
        s.send_response(200); s.send_header("Content-Type", t); s.end_headers(); s.wfile.write(b if isinstance(b, bytes) else json.dumps(b).encode())
    def log_message(s, *a): pass
    def do_GET(s):
        global rev
        u = urllib.parse.urlsplit(s.path); q = dict(urllib.parse.parse_qsl(u.query)); p = u.path
        if p in ("/", "/stats", "/rangs", "/reglages", "/wifi"): return s.out(build.page().encode(), "text/html; charset=utf-8")
        if p == "/scan": return s.out([dict(s="Maison", r=-48, l=1), dict(s="Voisin_5", r=-79, l=1), dict(s="Maison", r=-70, l=1), dict(s="Atelier <1>", r=-66, l=0)])
        if p == "/config": return s.out(cfg)
        if p == "/all": return s.out([dict(r, show=bool(cfg["show"][r["m"]])) for r in ranks])
        if p == "/live":
            e = int(time.time() - T0); n = e // 12
            return s.out(dict(on=DIRECT, b=2 + n // 2, o=1 + (n + 1) // 2, t=max(0, 187 - e), ot=0, me=0, rev=rev, cfg=1, goal=dict(id=n, name="Joueur" if n % 2 == 0 else "Adversaire", assist="", speed=96, team=n % 2, mine=n % 2 == 0)))
        if p == "/hist":
            tot = [[0] * 8 for _ in range(9)]
            for m in hist:
                for k, v in enumerate((1, m["w"], m["u"], m["t"], m["g"], m["a"], m["sv"], m["g"] + 3)): tot[m["m"]][k] += v
            return s.out(dict(tot=tot, rec=dict(hit=142, hitd="18/12 21:04", goal=118, goald="17/12 20:15"), m=hist))
        if p == "/step":
            r = ranks[int(q["m"])]
            if q["what"] == "mmr": r["mmr"] = max(0, r["mmr"] + int(q["v"]))
            else: r["div"] = min(4, max(1, r["div"] + int(q["v"])))
            return s.out(r)
        if p == "/maj/etat": return s.out(b"ok" if time.time() - H.maj > 3 else b"attend", "text/plain")   # accepté après 3 s
        if p == "/save":
            for k, v in q.items():
                if k in ("pseudo",): cfg[k] = v
                elif k in ("rot", "bright", "ledb"): cfg[k] = int(v)
                elif k[0] == "s" and k[1:].isdigit(): cfg["show"][int(k[1:])] = int(v)
                elif k[0] == "p" and k[1:].isdigit(): cfg["page"][int(k[1:])] = int(v)
            if "rank" in q: ranks[int(q["mode"])].update(r=int(q["rank"]), tier=int(q["tier"]), div=int(q["div"]), mmr=int(q["mmr"]))
            return s.out(b"ok", "text/plain")
        s.send_error(404)
    def do_POST(s):
        global hist, rev
        u = urllib.parse.urlsplit(s.path); q = dict(urllib.parse.parse_qsl(u.query)); rev += 1
        if u.path == "/maj/demande": H.maj = time.time(); return s.out(b"cle", "text/plain")
        if u.path == "/maj":
            b = s.rfile.read(int(s.headers["Content-Length"])); i = b.find(b"GoalDockRond-version:") + 21
            cfg["ver"] = b[i:b.index(b";", i)].decode()
            return s.out(b"ok", "text/plain")
        hist = [] if u.path == "/histclear" else [m for m in hist if str(m["ts"]) != q.get("ts")]
        s.out(b"ok", "text/plain")

if __name__ == "__main__":
    print("http://localhost:8080")
    http.server.ThreadingHTTPServer(("127.0.0.1", 8080), H).serve_forever()
