# RL Bridge (PC Windows)

![RL Bridge](../docs/images/app-pc.png)

L'installation est expliquée dans le [guide principal](../README.md).

Le point sur l'icône est vert quand le jeu et l'écran sont connectés, gris en attente, rouge si l'écran est injoignable. Les réglages sont dans `%APPDATA%\RLBridge`, avec le journal quand le bouton **Journal** est enfoncé.

## La fenêtre

| Élément | Rôle |
|---|---|
| Données du jeu | « activées » quand le jeu envoie ses données. Sinon, un bouton **Activer** apparaît |
| Pseudo en jeu | Repris de l'écran. Si tu le changes ici, il est envoyé à l'écran |
| Adresse de l'écran | `rocket.local`, ou l'adresse IP de l'écran si ce nom ne marche pas |
| Démarrer avec Windows | Lance l'application à l'ouverture de ta session |
| Tester l'écran | Joue un faux match, sans rien enregistrer |
| Journal | Affiche et enregistre le détail, utile en cas de problème |

## Ce que fait le bouton « Activer »

Il modifie `TAGame\Config\TAStatsAPI.ini` dans le dossier du jeu (ou `DefaultStatsAPI.ini` s'il n'existe pas), après en avoir fait une copie `.sauvegarde`. À la main, cela donne :

```ini
[TAGame.MatchStatsExporter_TA]
PacketSendRate=2
Port=49123
```

## Compiler

Double-clique sur `compiler.bat`. Il utilise le compilateur C# livré avec Windows, sans rien installer.
