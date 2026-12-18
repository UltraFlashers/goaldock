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

## Mettre tes propres images

Remplace les fichiers de `icons` en gardant **exactement les mêmes noms**, majuscules comprises :

- `Bronze`, `Silver`, `Gold`, `Platinum`, `Diamond`, `Champion` et `Grand_champion`, suivis de `1`, `2` ou `3`
- `Supersonic_legend.png`, sans chiffre
- `boot.png`, idéalement en 172 × 320 pixels

Utilise des PNG de 300 pixels de large au maximum. Si tu publies ta version du projet, n'y mets pas les images officielles du jeu : elles appartiennent à Psyonix.
