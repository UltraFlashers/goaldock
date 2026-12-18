# RL Bridge (PC Windows)

![RL Bridge](../docs/images/app-pc.png)

## Installer

1. Télécharge `RLBridge.exe` dans les *Releases* du dépôt et mets-le dans un dossier fixe.
2. Rocket League fermé, ouvre `TAGame\Config\TAStatsAPI.ini` dans le dossier du jeu (ou `DefaultStatsAPI.ini` s'il n'existe pas) et mets :

   ```ini
   [TAGame.MatchStatsExporter_TA]
   PacketSendRate=2
   Port=49123
   ```

3. Lance `RLBridge.exe`, indique ton pseudo, puis clique sur **Tester l'écran**.

L'application n'est pas signée : Windows peut afficher un avertissement au premier lancement.

Le point sur l'icône est vert quand le jeu et l'écran sont connectés, gris en attente, rouge si l'écran est injoignable. Les réglages et le journal sont dans `%APPDATA%\RLBridge`.

## Compiler

Double-clique sur `compiler.bat`. Il utilise le compilateur C# livré avec Windows, sans rien installer.
