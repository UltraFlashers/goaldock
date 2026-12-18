# L'écran (ESP32)

![Pages de l'écran](../docs/images/ecran.png)

## Flasher

1. Dans l'IDE Arduino, installe le core **esp32 d'Espressif en version 3.3.x**. Avec la 4.0.0, la bibliothèque d'écran ne compile pas sur l'ESP32-C6.
2. Installe ces bibliothèques : `GFX Library for Arduino`, `Adafruit GFX Library`, `Adafruit NeoPixel`, `PNGdec`.
3. Dans `GoalDock/`, copie `secret.example.h` sous le nom `secret.h` et mets-y ton Wi-Fi.
4. Ouvre `GoalDock/GoalDock.ino`, choisis **ESP32C6 Dev Module** et **USB CDC On Boot : Enabled**, puis téléverse.
5. Ouvre `http://rocket.local`, ou l'adresse affichée en bas de l'écran.

Si le Wi-Fi est introuvable, l'écran crée son propre réseau, nommé `Rocket` : ouvre alors `http://192.168.4.1`.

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
