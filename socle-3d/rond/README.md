# Le socle de l'écran rond

![Le socle rond, de face et de dos](../../docs/images/socle-rond.png)

Socle pour le **Waveshare ESP32-S3-Touch-LCD-2.8C** : pied de 140 mm, colonne en spirale, écran incliné de 15°, bande lumineuse dans le pied et berceau aimanté pour une voiture miniature. Hauteur : 163 mm, sans la voiture.

**État : prototype, pas encore validé à l'impression.** Imprime d'abord `coupelle_ecran`, pour vérifier que la vitre et les quatre vis de l'écran tombent bien en place.

> **LED** : facultatives. Le programme de l'écran rond en pilote 15, sur la broche GPIO 43 : voir le [branchement](../../ecran-rond/README.md#led-facultatif).

## Pièces à imprimer

Les fichiers de [`stl/`](stl/) sont déjà posés dans le bon sens, et aucun ne demande de support. Ceux de [`step/`](step/) servent à modifier les pièces. `assemblage.step` montre le tout monté.

| Pièce | Matière | Parois | Remplissage |
|---|---|---|---|
| `pied_dessous` | PETG | 3 | 25 % |
| `pied_et_colonne` | PETG | 4 | 25 % |
| `coupelle_ecran` | PETG | 4 | 25 % |
| `berceau` | PETG | 4 | 100 % |
| `diffuseur` | PETG translucide ou blanc | 3 | 100 % |

## Lest

Deux disques d'acier de 5 mm (`lest_acier`), empilés dans le pied, évitent que le socle bascule. À découper avec le [gabarit à l'échelle 1](lest_acier_gabarit.pdf), imprimé à 100 %, ou avec le fichier STEP. Ébavure bien les bords : les fils passent dans la fente.

## Visserie et fournitures

| Quantité | Quoi | Où |
|---|---|---|
| 4 | Vis M2×6, tête cylindrique | L'écran, par l'arrière de la coupelle |
| 3 | Vis M3×10, tête fraisée | La coupelle sur la colonne |
| 2 | Vis M3×12, tête fraisée | Le berceau sur la colonne |
| 4 | Vis M3×20, tête fraisée | Le dessous du pied |
| 2 | Aimants néodyme Ø12 × 3 mm | Sous le berceau |
| 6 | Patins silicone Ø10 × 2 mm | Sous le pied |
| 1 | Plaque d'acier fine d'environ 65 × 20 mm, adhésive | Sous la voiture, si l'aimant ne l'attire pas |
| 1 | Câble MX1.25 à 12 fils | Le connecteur 12 broches de l'écran |
| 1 | Câble USB de données de 5 mm de diamètre, à couper | L'alimentation, par l'arrière du pied |
| 1 | Collier de serrage de 2,5 mm | Retient le câble dans le pied |
| 1 | Ruban de 15 LED WS2812B, 60 LED/m, 10 mm (facultatif) | Autour du tambour, dans le pied |

La voiture n'est pas fournie.

## Montage

Installe et teste le programme sur la table d'abord : une fois l'écran dans la coupelle, ses prises USB-C ne sont plus accessibles.

1. Glisse les aimants sous le berceau, puis visse le berceau en haut de la colonne.
2. Visse la coupelle sur la colonne, la découpe de la nappe vers le bas.
3. Passe les fils de l'écran dans la colonne, jusque sous le pied.
4. Dans le dessous du pied, pose le diffuseur (encoche à l'arrière), puis les deux lests.
5. Passe le câble d'alimentation par le trou arrière et bloque-le avec un collier.
6. Soude les fils du câble USB à ceux de l'écran : 5 V sur VBus, GND sur GND, D- sur D-, D+ sur D+. Isole chaque soudure, et séparément chaque fil inutilisé.
   - Repère les fils au multimètre, pas à la couleur.
   - Vérifie que VBus rejoint bien le 5 V d'une prise USB-C de la carte. Waveshare ne précise pas si c'est une entrée : sans cette liaison, n'alimente pas l'écran par là.
   - Vérifie qu'il n'y a aucun court-circuit entre 5 V et GND **avant** de brancher.
7. Ferme le pied avec les 4 vis M3×20 et colle les patins.
8. Branche l'écran, pose-le dans la coupelle et serre à peine les 4 vis M2 : la vitre ne doit pas plier.

Les vis M3 taraudent directement le plastique : visse doucement et arrête dès que ça serre.
