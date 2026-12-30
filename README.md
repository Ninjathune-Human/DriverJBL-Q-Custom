![DriverJBL-Q Custom](banner.png)

# DriverJBL-Q Custom

## Français

Petite application Windows qui remplace JBL QuantumENGINE pour le casque **JBL Quantum 600** sans fil 2,4 GHz : elle rallume le retour de la voix (sidetone) à chaque allumage du casque et affiche sa batterie. Moins de 300 Ko au lieu de 612 Mo, sans pilote ni droits administrateur, 0 % de processeur au repos.

[Télécharger DriverJBL-Q-Custom.exe](https://github.com/ninjathune-human/DriverJBL-Q-Custom/releases/latest/download/DriverJBL-Q-Custom.exe), ou voir la [page de présentation](https://ninjathune-human.github.io/DriverJBL-Q-Custom/).

### Fonctionnement

- **Installation** : au premier lancement, l'application se copie dans `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom`, remplace une version déjà lancée et démarre ensuite avec Windows. L'exécutable n'est pas signé : si SmartScreen s'affiche, choisissez Informations complémentaires, puis Exécuter quand même.
- **Retour de la voix** : l'application attend le dongle et le casque sans rien lire en boucle. À chaque connexion, elle envoie le niveau choisi sur le curseur du menu de l'icône (Éteint, Bas, Moyen ou Haut), d'un clic, en le faisant glisser ou aux flèches, sans que le menu se ferme.
- **Batterie** : la première ligne du menu montre une jauge et le pourcentage. La jauge est verte, orange de 16 à 30 %, rouge à 15 % ou moins, et une bulle prévient à ce seuil.
- **Paramètres son de Windows…** ouvre la page Son des paramètres de Windows. **Rechercher une mise à jour** interroge GitHub, seulement quand vous le demandez, puis installe la nouvelle version et relance l'application.
- **Protocole** : rapports HID du dongle `0x0ECB:0x203C` ou `0x1F46`. `0x5D` règle le retour de la voix, `0x68` et `0x09` signalent la connexion, `0x49` et `0x08` donnent la batterie. Établi en analysant QuantumENGINE 2.9.4 pour l'interopérabilité, sans reprendre son code ; identifiants communs avec le Quantum 810, vérifiés sur matériel par [jbl-quantum-engine-linux](https://github.com/umarabdullah23/jbl-quantum-engine-linux).
- **Désinstallation** : décochez Lancer au démarrage de Windows, choisissez Quitter, puis supprimez le dossier d'installation.
- **Compilation** : `build.cmd` avec Visual Studio.

### Licences

Code sous licence [MIT](LICENSE). Polices de la bannière : Fraunces et Inter, SIL Open Font License. JBL et Quantum sont des marques de HARMAN ; DriverJBL-Q Custom est un projet indépendant, non affilié à HARMAN.

## English

A small Windows app that replaces JBL QuantumENGINE for the **JBL Quantum 600** 2.4 GHz wireless headset: it turns the voice return (sidetone) back on each time the headset powers up and shows its battery. Under 300 KB instead of 612 MB, no driver, no administrator rights, 0 % CPU when idle.

[Download DriverJBL-Q-Custom.exe](https://github.com/ninjathune-human/DriverJBL-Q-Custom/releases/latest/download/DriverJBL-Q-Custom.exe), or see the [project page](https://ninjathune-human.github.io/DriverJBL-Q-Custom/) (in French).

### How it works

- **Installation**: on first launch the app copies itself to `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom`, replaces a version that is already running, and then starts with Windows. The executable is not signed: if SmartScreen appears, choose More info, then Run anyway.
- **Voice return**: the app waits for the dongle and the headset without polling. On each connection it sends the level set on the tray menu's slider (Éteint off, Bas low, Moyen medium, Haut high), by clicking, dragging or using the arrow keys, without closing the menu.
- **Battery**: the first line of the menu shows a gauge and the percentage. The gauge is green, orange from 16 to 30 %, red at 15 % or less, and a balloon warns at that level.
- **Paramètres son de Windows…** opens the Sound page of the Windows settings. **Rechercher une mise à jour** checks GitHub only when you ask, then installs the new version and restarts the app.
- **Protocol**: HID reports of the dongle `0x0ECB:0x203C` or `0x1F46`. `0x5D` sets the voice return, `0x68` and `0x09` report the connection, `0x49` and `0x08` give the battery. Worked out by analysing QuantumENGINE 2.9.4 for interoperability, without reusing its code; IDs shared with the Quantum 810, verified on hardware by [jbl-quantum-engine-linux](https://github.com/umarabdullah23/jbl-quantum-engine-linux).
- **Uninstall**: untick Lancer au démarrage de Windows, choose Quitter, then delete the installation folder.
- **Build**: `build.cmd` with Visual Studio.

### Licenses

Code under the [MIT](LICENSE) license. Banner fonts: Fraunces and Inter, SIL Open Font License. JBL and Quantum are trademarks of HARMAN; DriverJBL-Q Custom is an independent project, not affiliated with HARMAN.
