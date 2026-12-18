# GoalDock

Un petit écran de bureau pour Rocket League : score en direct, annonce des buts, rangs et statistiques, avec des LED à la couleur de ton équipe.

![Le site pendant un match](docs/images/site-match.png)

## Ce qu'il fait

- **En match** : score, chrono, prolongation, puis buteur et vitesse du tir à chaque but
- **Entre les matchs** : tes rangs, tes statistiques 1v1, 2v2 et 3v3, et tes 5 derniers matchs
- **Sur `http://rocket.local`** : match en direct, statistiques détaillées, rangs et réglages, depuis un téléphone ou un ordinateur
- **Sans mod** : les données viennent de la [Stats API officielle](https://www.rocketleague.com/en/developer/stats-api) du jeu

## Comment ça marche

```
Rocket League  ->  RL Bridge (PC Windows)  ->  Wi-Fi  ->  ESP32 + écran  ->  site web
```

Le jeu ne diffuse ses données que sur le PC. RL Bridge les lit et les envoie à l'écran.

## Le dépôt

| Dossier | Contenu |
|---|---|
| [`ecran/`](ecran/) | Le programme de l'ESP32 et le site web |
| [`app-pc/`](app-pc/) | RL Bridge, l'application Windows |
| [`socle-3d/`](socle-3d/) | Le socle à imprimer |
| [`docs/`](docs/) | L'API de l'écran et les images |

## Installation

1. **Écran** : suis [`ecran/README.md`](ecran/README.md).
2. **PC** : suis [`app-pc/README.md`](app-pc/README.md).
3. **Socle** (facultatif) : suis [`socle-3d/README.md`](socle-3d/README.md).

## Matériel

- Waveshare ESP32-C6-LCD-1.47
- Anneau ou ruban WS2812B, 16 LED (facultatif)
- Carte micro SD en FAT32 (facultative, pour tes propres icônes)

## À venir

- Prise en charge d'un autre écran

## Licence et mentions

Code sous licence [MIT](LICENSE). Police Saira sous licence [OFL](ecran/web/fonts/OFL-Saira.txt).

Projet de fan, sans lien avec Psyonix ni Epic Games. Rocket League est une marque de Psyonix LLC. Aucune image du jeu n'est fournie dans ce dépôt.
