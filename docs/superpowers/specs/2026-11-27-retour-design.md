# Retour : conception

Date : 27/11/2026. Statut : validée par l'utilisateur.

Renommée « DriverJBL-Q Custom » le 27/11/2026 à la demande de l'utilisateur (dépôt `ninjathune-human/DriverJBL-Q-Custom`, exe `DriverJBL-Q-Custom.exe`, registre `HKCU\Software\DriverJBL-Q Custom`). Le texte ci-dessous garde l'ancien nom de travail, Retour.

Version 1.1 : la barrière de taille passe à 300 Ko et l'appli s'installe d'elle-même dans `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom` ; voir `2026-12-27-batterie-maj-design.md`.

## Intention

Le casque JBL Quantum 600 (sans fil 2,4 GHz) fonctionne avec les pilotes intégrés de Windows, mais le retour de la voix dans le casque (sidetone) est éteint par défaut et seul JBL QuantumENGINE sait l'allumer. QuantumENGINE est jugé trop lourd : 612 Mo une fois décompressé, un pilote noyau (`HarmanFilter.sys`) greffé au-dessus du pilote audio USB, une chaîne de traitements injectés dans le moteur audio de Windows, un service .NET 8 avec serveur web local, une interface WinUI et WebView2, Firebase, une mise à jour automatique et un collecteur de plantages.

Retour remplace QuantumENGINE pour ce seul besoin, avec l'empreinte la plus faible possible : il démarre avec Windows, attend le dongle et renvoie le niveau de sidetone choisi chaque fois que le casque s'allume.

## Objectifs

- Lancement automatique à l'ouverture de session, sans droits administrateur.
- Attente passive du dongle et de l'allumage du casque, sans polling.
- Envoi du niveau choisi (Éteint, Bas, Moyen, Haut) à chaque connexion du casque.
- Réglage depuis une icône de la zone de notification.
- Installation identique à PaletteMap : un exe téléchargé depuis les Releases GitHub, rangé dans un dossier définitif, lancé une fois.

## Non-objectifs

Égaliseur, surround, RGB, réduction de bruit du micro, batterie, mise à jour du micrologiciel, autres modèles JBL.

## Anti-objectifs (échec même si ça marche)

- Un pilote, un service Windows, ou un traitement du flux audio.
- Une boucle de polling ou un minuteur périodique : au repos, 0 % de processeur.
- Un runtime embarqué (.NET, Electron) : exe visé sous 200 Ko, mémoire de travail sous 3 Mo.
- Une écriture d'une valeur hors 0 à 3 vers le dongle.

## Contraintes

- Windows 10 et 11, 64 bits.
- Dongle JBL Quantum 600 : VID `0x0ECB`, PID `0x203C` ou `0x1F46` (deux révisions, même produit dans QuantumENGINE).
- Pas d'accès au matériel depuis l'environnement de développement : le test réel est fait par l'utilisateur.

## Protocole (issu de la décompilation de QuantumENGINE 2.9.4)

Sources : `QuantumServer.dll`, classes `QEService.Q600Series/ProductQ600`, `MicrophoneFeature/SideTone/HIDV1`, `QECommon.HIDV1SidetoneLevelProp`, `QECommon.HIDV1WirelessConnectionStateProp`, `QECommon.HIDV1Device`.

- Famille de protocole « HIDV1 » : chaque message est un rapport HID dont le premier octet est l'identifiant (`HID_MSG_HEADER.MsgID`), suivi de la valeur (`HID_UNMANAGED_MSG<T>`, `pack 1`).
- Lecture : `GET_FEATURE` avec l'identifiant de lecture. Écriture : `SET_FEATURE` avec l'identifiant d'écriture. Notifications : rapports d'entrée dont le premier octet est l'identifiant de notification.
- Repérage de la bonne collection : QuantumENGINE valide une collection HID du dongle si `GET_FEATURE 0x50` (informations matérielles) réussit (`HIDV1Device.Verify`).
- Sidetone : lecture `0x5C`, écriture `0x5D`, notification `0x5C`. Valeur sur 1 octet : `0` éteint, `1` bas, `2` moyen, `3` haut (`QECommon.SidetoneLevel`).
- Connexion sans fil du casque : lecture `0x68`, notification `0x09`. Valeur sur 1 octet, non nulle = casque connecté.
- À la connexion du casque, QuantumENGINE attend 100 ms puis renvoie tous ses réglages HID (`OnWirelessConnectionChanged` puis `RefreshHIDCommand`). Le casque ne conserve donc pas le sidetone d'une session à l'autre.
- Mêmes identifiants que le Quantum 810, vérifiés sur matériel par le projet `umarabdullah23/jbl-quantum-engine-linux` (`docs/PROTOCOL.md`).

## Approches envisagées

1. **Page HTML WebHID** : rien d'installé, mais à rouvrir à chaque allumage du casque puisque le réglage ne persiste pas. Écartée par l'utilisateur, qui veut une appli qui attend seule.
2. **Appli résidente en C#/.NET, comme PaletteMap** : même pile que l'existant, mais exe autonome d'environ 70 Mo et plusieurs dizaines de Mo en mémoire. Écartée : contraire à l'objectif de légèreté.
3. **Appli résidente en C, API Windows seule** : exe d'environ 100 Ko, 1 à 2 Mo en mémoire, aucun runtime. **Retenue.**
4. « Écouter ce périphérique » de Windows : retour logiciel avec décalage audible. Écartée.

## Ce que l'utilisateur a décidé

- Une appli installée qui démarre avec Windows et attend le dongle, livrée comme PaletteMap.
- Le nom : Retour.
- Le périmètre : sidetone uniquement, avec la détection de connexion du casque.

## Conception

### Fichiers du dépôt

- `Retour.c` : l'application (fenêtre cachée, icône, HID, registre).
- `proto.h` : construction et lecture des messages HIDV1, sans dépendance à Windows, testable partout.
- `tests/test_proto.c` : tests de `proto.h`.
- `Retour.rc`, `Retour.ico`, `app.manifest` : ressources (icône, manifeste `asInvoker`, DPI PerMonitorV2).
- `build.cmd` : compilation locale avec MSVC.
- `.github/workflows/release.yml` : compilation sur `windows-latest`, tests, publication de `Retour.exe` en Release, puis déplacement du tag `deploye` sur le commit publié.
- `README.md`, `banner.png`, `index.html`, `LICENSE` (MIT) : comme PaletteMap.

### Fonctionnement

1. **Démarrage** : mutex nommé `Retour.Instance` (une seule instance), lecture des réglages, création d'une fenêtre cachée et de l'icône, abonnement aux arrivées et départs de périphériques HID (`RegisterDeviceNotification`, `GUID_DEVINTERFACE_HID`) et au réveil du PC (`WM_POWERBROADCAST`).
2. **Recherche du dongle** : énumération des interfaces HID présentes (`SetupDiGetClassDevs`), filtre sur le VID et les deux PID. Pour chaque collection ouverte en lecture et écriture partagées : `HidP_GetCaps`. On garde les collections de page d'usage `0xFF00` ou plus.
   - La collection de commande est celle où `GET_FEATURE 0x50` réussit.
   - Les tampons ont la taille annoncée par `FeatureReportByteLength` ou `InputReportByteLength`, l'identifiant étant à l'octet 0.
3. **Écoute** : un seul fil secondaire lit en asynchrone (`ReadFile` en mode overlapped) les rapports d'entrée de toutes les collections retenues, et attend sur leurs événements plus un événement d'arrêt (`WaitForMultipleObjects`). Un rapport `0x09` avec une valeur non nulle est transmis à la fenêtre (`PostMessage`).
4. **Envoi** : à chaque connexion du casque, minuteur unique de 100 ms, puis :
   - écriture `0x5D` + niveau, sans condition (corrigé le 28/11/2026 : la lecture `0x5C` préalable empêchait l'envoi, le dongle annonçant le bon niveau alors que le casque ne l'appliquait pas ; QuantumENGINE renvoie lui aussi sans comparer).
   - Même séquence au démarrage, au branchement du dongle et au réveil, si `GET 0x68` indique un casque connecté.
5. **Débranchement** : fermeture des handles, arrêt du fil d'écoute, état « Dongle absent ». Les rafales de `WM_DEVICECHANGE` sont regroupées par un minuteur unique de 500 ms avant une nouvelle recherche.
6. **Redémarrage de l'Explorateur** : sur le message `TaskbarCreated`, l'icône est recréée.

### Icône et menu

Un clic gauche ou droit sur l'icône ouvre le même menu :

```
Casque connecté            (grisé : état)
─────────────
  Éteint
  Bas
• Moyen
  Haut
─────────────
✓ Lancer au démarrage de Windows
Quitter
```

L'état affiche « Casque connecté », « Casque éteint » ou « Dongle absent ». L'infobulle reprend le nom, le niveau et l'état. Choisir un niveau l'enregistre et l'envoie aussitôt si le casque est connecté.

### Réglages

- Niveau : `HKCU\Software\Retour`, valeur DWORD `Level` (0 à 3).
- Démarrage automatique : `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, valeur `Retour` = chemin complet de l'exe entre guillemets. La coche reflète la présence de cette valeur.

### Compilation

MSVC : `cl /nologo /O1 /MT /W4 Retour.c Retour.res /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib gdi32.lib advapi32.lib hid.lib setupapi.lib`. Le runtime C est lié en statique, donc aucune dépendance à installer.

## Critères de réussite

- Compilation sans avertissement en CI, tests de `proto.h` verts.
- `Retour.exe` de moins de 200 Ko.
- Chez l'utilisateur :
  1. Choisir un niveau : la voix s'entend dans le casque.
  2. Éteindre puis rallumer le casque : la voix revient sans action.
  3. Débrancher puis rebrancher le dongle : la voix revient.
  4. Après une mise en veille du PC : la voix revient.
  5. Gestionnaire des tâches : moins de 3 Mo de mémoire et 0 % de processeur au repos.

## Choix laissés au constructeur, et choix faits par Claude

- **(Choix de Claude)** Niveau par défaut au premier lancement : Moyen.
- **(Choix de Claude)** Démarrage automatique activé dès le premier lancement, décochable dans le menu.
- **(Choix de Claude)** Démarrage automatique par la clé Run plutôt que par une tâche planifiée : aucun droit administrateur n'est nécessaire, contrairement à PaletteMap.
- **(Choix de Claude)** Tests de `proto.h` compilés avec gcc dans l'environnement de développement et avec MSVC en CI.
- Dessin de l'icône, mise en page de `index.html` et de la bannière : dans le style sobre de PaletteMap.
