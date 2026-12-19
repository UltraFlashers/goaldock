# Carte SD (facultatif)

![Écussons GoalDock](../../docs/images/ecussons.png)

Avec une carte SD, l'écran affiche ces écussons et une image au démarrage. Sans carte, il dessine des écussons plus simples : tout le reste marche pareil.

## Copier les fichiers

1. Prends une carte **micro SD**, formatée en **FAT32** (32 Go ou moins, c'est le plus simple).
2. Copie **le dossier `icons`** et **le fichier `boot.png`** directement à la racine de la carte, pas dans un sous-dossier.
3. Éjecte la carte, **débranche l'écran**, insère la carte, puis rebranche.

La carte doit ressembler à ça :

```
Carte SD
├── boot.png
└── icons
    ├── Bronze1.png
    ├── Bronze2.png
    ├── ...
    └── Supersonic_legend.png
```

Pour vérifier, ouvre `http://rocket.local`, page **Réglages** : « Carte SD » doit indiquer **détectée**.

## Choisir le style

| Dossier | Style |
|---|---|
| `icons` | Métal, utilisé par défaut |
| `icons-simple` | Plat et coloré |

Pour le style simple, copie `icons-simple` sur la carte et renomme-le `icons`. L'écran ne lit que ce nom-là.

## Je préfère les icônes du jeu, c'est possible ?

Oui, l'écran affiche n'importe quelle image PNG. Mais **elles ne sont pas fournies ici** : les icônes de rang de Rocket League appartiennent à Psyonix, et ce projet n'a pas le droit de les distribuer. Merci de ne pas en demander ni en partager dans les issues.

Si tu as tes propres images, pour un usage personnel et dans le respect des règles de leur propriétaire :

1. Enregistre-les en **PNG**, de préférence avec un fond transparent, en **300 pixels de large au maximum**.
2. Donne-leur **exactement** ces noms, majuscules comprises :

   | Rang | Fichiers |
   |---|---|
   | Bronze I, II, III | `Bronze1.png`, `Bronze2.png`, `Bronze3.png` |
   | Argent | `Silver1.png` à `Silver3.png` |
   | Or | `Gold1.png` à `Gold3.png` |
   | Platine | `Platinum1.png` à `Platinum3.png` |
   | Diamant | `Diamond1.png` à `Diamond3.png` |
   | Champion | `Champion1.png` à `Champion3.png` |
   | Grand champion | `Grand_champion1.png` à `Grand_champion3.png` |
   | Supersonic Legend | `Supersonic_legend.png`, sans chiffre |

3. Copie-les dans le dossier `icons` **de ta carte SD**, à la place des écussons GoalDock.
4. Débranche l'écran, remets la carte, rebranche. Si le site montre encore les anciennes images, recharge la page avec Ctrl+Maj+R ou Cmd+Maj+R.

Pas besoin de toutes les avoir : si un fichier manque, l'écran dessine un écusson simple à la place.

L'image de démarrage se change de la même façon : remplace `boot.png`, idéalement en 172 × 320 pixels.

**Si tu publies ta propre version du projet, ne mets pas d'images du jeu dans ton dépôt.**
