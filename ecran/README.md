# L'écran (ESP32)

![Pages de l'écran](../docs/images/ecran.png)

Pour une installation simple, suis le [guide principal](../README.md). Cette page est pour ceux qui veulent modifier le programme.

## Compiler avec l'IDE Arduino

1. Installe le core **esp32 d'Espressif en version 3.3.x**. Avec la 4.0.0, la bibliothèque d'écran ne compile pas sur l'ESP32-C6.
2. Installe ces bibliothèques : `GFX Library for Arduino`, `Adafruit GFX Library`, `Adafruit NeoPixel`, `PNGdec`.
3. Ouvre `GoalDock/GoalDock.ino` et choisis **ESP32C6 Dev Module**, **USB CDC On Boot : Enabled** et **Partition Scheme : Huge APP**.
4. Téléverse. Le Wi-Fi se règle ensuite depuis le téléphone.

Pour écrire le Wi-Fi dans le programme, copie `secret.example.h` sous le nom `secret.h` dans le même dossier. Git l'ignore.

## Icônes (facultatif)

Sans carte SD, l'écran dessine ses propres écussons. Pour utiliser tes images, mets des PNG dans `/icons` : `Bronze1.png` à `Bronze3.png`, puis `Silver`, `Gold`, `Platinum`, `Diamond`, `Champion`, `Grand_champion`, et `Supersonic_legend.png`. Une image `/boot.png` s'affiche au démarrage.

## Modifier le site

Les sources sont dans `web/`.

```
python3 ecran/web/apercu.py            # site avec des données fictives sur http://localhost:8080
python3 ecran/web/apercu.py --direct   # la même chose, avec un match en cours
python3 ecran/web/build.py             # met à jour GoalDock/web_assets.h, à faire avant de flasher
```

## Utiliser une autre carte

Le brochage est dans `GoalDock/board.h`. La mise en page est prévue pour 172 × 320 pixels : une autre taille demande d'adapter les fonctions `draw…` du programme.
