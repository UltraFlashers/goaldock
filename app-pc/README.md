# RL Bridge (PC Windows)

![RL Bridge](../docs/images/app-pc.png)

L'installation est expliquée dans le [guide principal](../README.md).

Le point sur l'icône est vert quand le jeu et l'écran sont connectés, gris en attente, rouge si l'écran est injoignable. Les réglages sont dans `%APPDATA%\RLBridge`, avec le journal quand le bouton **Journal** est enfoncé.

## Ce que fait le bouton « Activer »

Il modifie `TAGame\Config\TAStatsAPI.ini` dans le dossier du jeu (ou `DefaultStatsAPI.ini` s'il n'existe pas), après en avoir fait une copie `.sauvegarde`. À la main, cela donne :

```ini
[TAGame.MatchStatsExporter_TA]
PacketSendRate=2
Port=49123
```

## Compiler

Double-clique sur `compiler.bat`. Il utilise le compilateur C# livré avec Windows, sans rien installer.
