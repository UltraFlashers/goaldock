# API de l'écran

Toutes les adresses partent de `http://rocket.local` (avec deux écrans allumés, le deuxième devient `http://rocket-2.local`). L'API n'a pas de mot de passe : garde l'écran sur ton réseau local.

| Adresse | Effet |
|---|---|
| `GET /live` | Match en cours et dernier but |
| `GET /hist` | Totaux par mode et 100 derniers matchs |
| `GET /hist.csv` | Les mêmes matchs pour un tableur |
| `GET /all` | Rang de chaque mode |
| `GET /config` | Réglages |
| `GET /save?js=1&mode=1&rank=4&tier=2&div=1&mmr=936` | Change un rang (mode 0 = 1v1, 1 = 2v2, 2 = 3v3 ; rang 0 = Bronze à 7 = Supersonic Legend) |
| `GET /save?js=1&bright=80&ledb=60&rot=8` | Luminosité de l'écran, des LED, et rotation des pages |
| `GET /save?js=1&s1=1&p0=0` | Affiche ou cache un rang (`s0` à `s7`) ou une page de statistiques (`p0` à `p3`) |
| `POST /histdel?ts=…` | Supprime un match |
| `POST /histclear` | Efface tous les matchs |

Mise à jour de l'écran rond, avec l'en-tête `X-GoalDock` :

| Adresse | Effet |
|---|---|
| `POST /maj/demande?v=1.3.0` | Demande l'accord au doigt (en-tête : `1`) ; renvoie une clé, valable 60 secondes |
| `GET /maj/etat` | `attend`, `ok` ou `non` (en-tête : la clé) |
| `POST /maj` | Envoie `goaldock-rond.bin` en `application/octet-stream` (en-tête : la clé), dans les 30 secondes après l'accord |

Évènements envoyés par RL Bridge, pratiques pour tester :

```
/event?type=live&b=2&o=1&t=187&ot=0&me=0&c=1873FF-C26418
/event?type=goal&mine=1&team=0&name=Alex&speed=96
/event?type=post&name=Alex&speed=92&g=1&x=-60&z=108&bar=1
/event?type=save&n=2
/event?type=demo&n=1
/event?type=win
/event?type=end
```
