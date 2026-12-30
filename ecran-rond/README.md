# L'écran rond

La version ronde et tactile de GoalDock, pour le **Waveshare ESP32-S3-Touch-LCD-2.8C**. Elle est **en test**.

![Les pages de l'écran rond](../docs/images/ecran-rond.png)

## 1. Installer le programme

1. Sur un ordinateur, ouvre **[la page d'installation](https://ultraflashers.github.io/goaldock/)** avec Chrome ou Edge.
2. Branche l'écran avec un câble USB-C **de données**.
3. Clique sur **Installer sur l'écran**. La page reconnaît le modèle rond toute seule, à partir de la version **1.1.0**.

Tu préfères l'IDE Arduino ? Voir [plus bas](#avec-lide-arduino).

## 2. Premier démarrage : le Wi-Fi

L'écran affiche d'abord « Connexion au Wi-Fi… ». Comme il ne connaît pas encore ton réseau, il passe en **Réglage du Wi-Fi**.

![Les étapes du premier démarrage](../docs/images/rond-wifi.png)

1. **Scanne le premier QR code** avec l'appareil photo de ton téléphone, puis accepte de rejoindre le réseau **GoalDock**.
   Sans QR code : choisis le réseau **GoalDock** dans les réglages Wi-Fi, mot de passe **goaldock**.
2. Le téléphone peut prévenir que ce réseau n'a pas d'accès à Internet. C'est normal : **reste connecté**.
3. La page de réglage s'ouvre souvent toute seule. Sinon, **scanne le deuxième QR code**, qui s'affiche dès que ton téléphone est connecté, ou ouvre `http://192.168.4.1`.
4. **Choisis ton Wi-Fi** dans la liste, écris son mot de passe, puis appuie sur **Connecter l'écran**.
   Il faut un réseau en **2,4 GHz**, le même que celui du PC de jeu.
5. L'écran redémarre. Il montre son adresse pendant quelques secondes, puis un rang : **c'est réglé**. Il se souviendra de ton Wi-Fi.
6. Remets ton téléphone sur ton Wi-Fi habituel.

## 3. Régler ton pseudo et tes rangs

1. Sur ton téléphone, ouvre `http://rocket.local`.
2. Page **Réglages** : écris ton **pseudo exactement comme en jeu**, puis **Enregistrer**.
3. Page **Rangs** : règle tes rangs, car le jeu ne les communique pas.

## 4. Relier le PC

Installe **RL Bridge** comme expliqué dans le [guide principal](../README.md#étape-3--installer-lapplication-sur-le-pc). L'application trouve l'écran toute seule.

**Tu as aussi le petit écran ?** Les deux s'appellent `rocket.local`. S'ils sont allumés en même temps, le deuxième prend tout seul le nom `rocket-2.local` : l'adresse exacte est écrite en bas de la page de rang. L'application les trouve et les met à jour tous les deux, sans réglage.

## Utiliser l'écran

![Luminosité réglée au doigt et points de page](../docs/images/rond-tactile.png)

- **Toucher, ou glisser vers la gauche** : page suivante.
- **Glisser vers la droite** : page précédente.
- **Glisser vers le haut ou le bas** : plus ou moins de lumière. Ça marche aussi pendant un match, et le réglage est gardé.
- Les **points** en bas montrent la page affichée parmi toutes les pages.
- Pendant un match, l'écran passe tout seul au score.

## Mettre à jour par Wi-Fi

À partir de la version **1.3.0**, plus besoin de câble. La première fois, installe cette version par USB : tes rangs, tes matchs et ton Wi-Fi sont gardés.

1. Télécharge **goaldock-rond.bin** dans la [dernière version](https://github.com/UltraFlashers/goaldock/releases/latest).
2. Ouvre `http://rocket.local`, page **Réglages**, puis **Choisir le fichier**.
3. **Touche l'écran** pour accepter. Glisse le doigt pour refuser.
4. Attends que l'écran redémarre, environ une minute. Pendant l'installation, il s'éteint une dizaine de secondes : c'est normal, ne le débranche pas. Les LED montrent l'avancement.

- Si l'envoi est coupé, l'écran garde sa version. Si la nouvelle version plante au démarrage, il reprend l'ancienne tout seul.
- Avec l'IDE Arduino : **Croquis > Exporter les binaires compilés**, puis choisis `GoalDockRond.ino.bin` (pas celui avec `merged` ou `bootloader`).

## Changer de Wi-Fi

- **L'écran est encore connecté** : `http://rocket.local`, page **Réglages**, puis **Changer de réseau**.
- **Le réseau n'existe plus** : après quelques secondes, l'écran affiche « Wi-Fi introuvable » et le premier QR code. Reprends l'étape 2.

## Ça ne marche pas ?

| Problème | Solution |
|---|---|
| « Wi-Fi introuvable » juste après le réglage | Mot de passe mal écrit, ou réseau en 5 GHz uniquement. Reprends l'étape 2 |
| « Wi-Fi introuvable » après une coupure de courant | Ta box démarre moins vite que l'écran. Il réessaie tout seul au bout de 5 minutes, ou débranche-le et rebranche-le |
| `rocket.local` ne s'ouvre pas | Débranche et rebranche l'écran : son adresse chiffrée s'affiche au démarrage, par exemple `192.168.1.42`. Ouvre-la dans le navigateur |
| RL Bridge affiche « Écran : injoignable » | Écris cette adresse chiffrée dans « Adresse de l'écran », puis **Enregistrer** |
| L'écran reste noir | Avec l'IDE Arduino, vérifie que PSRAM est sur **OPI PSRAM** |

## Avec l'IDE Arduino

1. Installe le core **esp32** d'Espressif en version **3.3.x**, et la bibliothèque **PNGdec**.
2. Ouvre `GoalDockRond/GoalDockRond.ino`.
3. Dans le menu **Outils** :

| Réglage | Valeur |
|---|---|
| Type de carte | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | OPI PSRAM |

4. Téléverse. Rien à écrire dans le code : le Wi-Fi se règle avec le téléphone, comme à l'étape 2.

## Carte SD : tes propres images (facultatif)

Tout est déjà dans le programme : la carte ne sert qu'à mettre tes images. Formate-la en FAT32, copie tes fichiers à la racine et insère-la écran débranché.

- **`boot.png`** : image de démarrage. Elle remplit tout le rond et le surplus est coupé. L'idéal est une image **carrée de 480 x 480**, avec le sujet au centre. Au plus 1024 x 1024.
- **`icons/`** : tes écussons, avec les [mêmes noms de fichiers](../ecran/carte-sd/LISEZ-MOI.md) que le petit écran. S'il en manque un, l'écusson GoalDock est affiché.

## LED (facultatif)

Le programme pilote **15 LED WS2812B**. Écran débranché, relie-les au connecteur 12 broches :

| LED | Connecteur de l'écran |
|---|---|
| DIN (données) | Broche marquée **TXD** (GPIO43), avec une résistance d'environ 330 Ω |
| 5V | Broche 2, **VBus** |
| GND | Broche 1 ou 5, **GND** |

- Au démarrage, une traînée bleue et une orange tournent. Au repos, elles prennent la couleur de ton rang ; en match, celle de ton équipe. Elles s'animent aux buts, poteaux, arrêts, démolitions, montées de rang et fins de match.
- La luminosité se règle sur `http://rocket.local`, page **Réglages**. Le programme limite leur courant à environ 400 mA.
- **Branche l'écran par le port USB-C marqué « USB », et seulement celui-là.** Quand le port « UART » est alimenté, la carte coupe la broche TXD du connecteur et les LED ne reçoivent rien.
- N'utilise pas la broche IO0 : la carte y a un condensateur de 1 µF, trop lent pour ces LED.
- Le signal est en 3,3 V. Si les LED restent éteintes ou clignotent mal, ajoute un adaptateur 3,3 V vers 5 V, de préférence un 74AHCT125.
- La broche TXD envoie aussi quelques messages à l'allumage : un court clignotement est normal.
- Pour tester les LED seules : `TestLedBiblio/TestLedBiblio.ino`.
- Un autre nombre de LED ? Change `LED_NB` dans `GoalDockRond/carte.h`, puis téléverse avec l'IDE Arduino. Avec plus de LED, prévois une alimentation 5 V séparée, GND reliés.

## Les fichiers

| Fichier | Rôle |
|---|---|
| `GoalDockRond/GoalDockRond.ino` | Le programme : pages, matchs, Wi-Fi, site |
| `GoalDockRond/carte.h` | Le pilote de la carte : écran, tactile, carte SD |
| `GoalDockRond/dessin.h` | Le moteur de dessin |
| `GoalDockRond/build_opt.h` | Réglage de PNGdec pour lire les grandes images |
| `images/` | Les dessins et les scripts qui créent `images.h` |
