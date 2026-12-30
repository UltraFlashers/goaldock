# GoalDock

Un petit écran de bureau pour Rocket League : score en direct, annonce des buts, rangs et statistiques, avec des LED aux vraies couleurs de ton équipe.

![Le site pendant un match](docs/images/site-match.png)

- **En match** : score, chrono, buteur et vitesse du tir, avec une animation sur les poteaux (avec l'endroit touché), tes arrêts et tes démolitions
- **Entre les matchs** : tes rangs, tes statistiques, ta frappe record et tes 5 derniers matchs
- **Sur ton téléphone** : tout le détail et les réglages, sur `http://rocket.local`
- **Sans mod** : les données viennent de la [Stats API officielle](https://www.rocketleague.com/en/developer/stats-api) du jeu

## Ce qu'il te faut

| Matériel | Obligatoire ? |
|---|---|
| Un écran **Waveshare ESP32-C6-LCD-1.47**, ou le [modèle rond](#lécran-rond) | Oui |
| Un câble USB-C **de données** (pas seulement de charge) | Oui |
| Un PC Windows 10 ou 11 avec Rocket League | Oui |
| Un Wi-Fi **2,4 GHz**, le même réseau que le PC | Oui |
| Une carte micro SD en FAT32, pour les [écussons](ecran/carte-sd/LISEZ-MOI.md) | Non |
| Un anneau de 16 LED WS2812B (15 LED pour le modèle rond) | Non |
| Une imprimante 3D, pour le [socle](socle-3d/) ou le [socle rond](socle-3d/rond/) | Non |

Aucune soudure sans l'anneau LED, et rien à programmer.

## Installation

### Étape 1 : installer l'écran

1. Sur un ordinateur, ouvre **[la page d'installation](https://ultraflashers.github.io/goaldock/)** avec Chrome ou Edge.
2. Branche l'écran en USB.
3. Clique sur **Installer sur l'écran** et suis les indications.

### Étape 2 : régler le Wi-Fi et ton pseudo

> Tu as l'écran **rond** ? Suis plutôt [son guide](ecran-rond/README.md#2-premier-démarrage--le-wi-fi), puis reviens à l'étape 3.

<img src="docs/images/reglage-wifi.png" width="150" align="right" alt="Écran de réglage Wi-Fi">

1. Sur ton téléphone, rejoins le réseau **GoalDock**, mot de passe **goaldock**.
2. La page de réglage s'ouvre seule. Sinon, ouvre `http://192.168.4.1`.
3. Choisis ton Wi-Fi, écris son mot de passe, puis **Connecter l'écran**.
4. Remets ton téléphone sur ton Wi-Fi habituel.

L'écran redémarre et affiche un rang. Son adresse est écrite tout en bas.

5. Toujours sur ton téléphone, ouvre `http://rocket.local`, page **Réglages**.
6. Écris ton **pseudo exactement comme en jeu**, puis **Enregistrer**. C'est le seul endroit où le régler : l'application du PC le reprendra toute seule.

### Étape 3 : installer l'application sur le PC

1. Télécharge **RLBridge.exe** dans la [dernière version](https://github.com/UltraFlashers/goaldock/releases/latest).
2. Mets-le dans un dossier qui ne bougera plus, par exemple `Documents\GoalDock`, puis ouvre-le.
3. Si Windows affiche un avertissement, clique sur **Informations complémentaires**, puis **Exécuter quand même**. L'application n'est pas signée, mais son [code est ici](app-pc/RLBridge.cs).
4. Attends que « Écran » affiche **connecté**. Ton pseudo se remplit tout seul, en 30 secondes au plus.
5. Rocket League fermé, clique sur **Activer** à côté de « Données du jeu ».
6. Coche **Démarrer avec Windows**.

![L'application PC](docs/images/app-pc.png)

### Étape 4 : vérifier

Clique sur **Tester l'écran** : un faux match doit s'afficher pendant environ 30 secondes. Ensuite, lance Rocket League et joue.

Le jeu ne communique pas tes rangs : règle-les sur `http://rocket.local`, page **Rangs**.

Bon à savoir : quitter un match compétitif avant la fin compte comme une défaite dans tes statistiques.

### En option : les écussons sur carte SD

Copie **le contenu** du dossier [`ecran/carte-sd`](ecran/carte-sd/) (le dossier `icons` et `boot.png`) à la racine d'une carte micro SD en FAT32, puis insère-la écran débranché. Le détail est [ici](ecran/carte-sd/LISEZ-MOI.md).

![Écussons GoalDock](docs/images/ecussons.png)

**Tu préfères les icônes du jeu ?** C'est possible avec tes propres images, en gardant les mêmes noms de fichiers. Elles ne sont pas fournies, car elles appartiennent à Psyonix. [Voici comment faire](ecran/carte-sd/LISEZ-MOI.md#je-préfère-les-icônes-du-jeu-cest-possible-).

## L'écran rond

![Les pages de l'écran rond](docs/images/ecran-rond.png)

GoalDock existe aussi en rond et tactile, sur le **Waveshare ESP32-S3-Touch-LCD-2.8C**. Cette version est **en test** : dis-nous si quelque chose cloche. La page d'installation la propose à partir de la version **1.1.0**.

**[Suis le guide de l'écran rond](ecran-rond/README.md)** : installation, premier démarrage et réglage du Wi-Fi en images.

Ce qui change par rapport au petit :

- **Wi-Fi** : deux QR codes à scanner, rien à taper pour rejoindre l'écran.
- **Tactile** : glisse à gauche ou à droite pour changer de page, vers le haut ou le bas pour la luminosité.
- **Écussons** : ils sont déjà dedans, la carte SD ne sert qu'à mettre les tiens, ou une image de démarrage.
- **Socle 3D** : il a [le sien](socle-3d/rond/), encore en prototype. Il demande un peu de soudure, pour le câble.
- **LED** : 15 LED WS2812B au lieu de 16, sur la broche **GPIO 43** ([branchement](ecran-rond/README.md#led-facultatif)).

Tu as les deux écrans ? L'application du PC les trouve et les met à jour ensemble. Le deuxième allumé prend le nom `rocket-2.local`. Chacun garde ses rangs : règle-les sur les deux.

## Ça ne marche pas ?

| Problème | Solution |
|---|---|
| Aucun port n'apparaît pendant l'installation | Change de câble USB. Sinon, garde **BOOT** appuyé en branchant l'écran |
| L'écran revient toujours à « Réglage Wi-Fi » | Le mot de passe est faux, ou le réseau est en 5 GHz uniquement |
| `rocket.local` ne s'ouvre pas | Utilise l'adresse écrite en bas de l'écran, par exemple `http://192.168.1.42` |
| L'application affiche « Écran : injoignable » | Remplace `rocket.local` par cette même adresse dans « Adresse de l'écran », puis **Enregistrer** |
| L'application reste « en attente du jeu » | Clique sur **Activer**, puis relance Rocket League |
| « Activer » est refusé par Windows | Relance l'application en administrateur, juste pour cette étape |
| Les écussons de la carte SD ne s'affichent pas | Vérifie que `icons` est à la racine de la carte, que les noms sont identiques, puis rebranche l'écran |
| Mon pseudo ne se remplit pas dans l'application | Vérifie que « Écran » affiche connecté et que le pseudo est réglé sur `rocket.local` (« Joueur » est ignoré, c'est le nom par défaut). Tu peux aussi l'écrire dans l'application : il sera envoyé à l'écran |
| Le score s'affiche, mais pas mes victoires | Vérifie sur `rocket.local` que ton pseudo est écrit exactement comme en jeu |

Toujours bloqué ? Ouvre une [issue](https://github.com/UltraFlashers/goaldock/issues) avec le texte du journal (bouton **Journal** dans RL Bridge).

## Pour aller plus loin

| Dossier | Contenu |
|---|---|
| [`ecran/`](ecran/) | Le programme du petit écran et le site web |
| [`ecran-rond/`](ecran-rond/) | Le programme de l'écran rond et ses images |
| [`app-pc/`](app-pc/) | RL Bridge, l'application Windows |
| [`socle-3d/`](socle-3d/) | Les socles à imprimer, pour le petit écran et pour le [rond](socle-3d/rond/) |
| [`docs/api.md`](docs/api.md) | L'API de l'écran, pour la domotique |

```
Rocket League  ->  RL Bridge (PC)  ->  Wi-Fi  ->  ESP32 + écran  ->  site web
```

**LED (facultatif)** : données sur la broche **GPIO 1** (petit écran) ou **GPIO 43** (écran rond), plus 5V et GND. Limite la luminosité si l'écran est alimenté par un port USB.

## Licence et mentions

Code sous licence [MIT](LICENSE). Police Saira sous licence [OFL](ecran/web/fonts/OFL-Saira.txt). Pilote de l'écran rond adapté de [MeteoPlaneRadar](https://github.com/petus/MeteoPlaneRadar) (chiptron.cz), licence [MIT](ecran-rond/GoalDockRond/LICENCE-pilote.txt).

Projet de fan, sans lien avec Psyonix ni Epic Games. Rocket League est une marque de Psyonix LLC. Aucune image du jeu n'est fournie dans ce dépôt.
