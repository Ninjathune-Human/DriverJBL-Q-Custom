# DriverJBL-Q Custom 1.1 : batterie, son spatial, mise à jour : conception

Date : 27/12/2026. Statut : validée par l'utilisateur, réalisée en version 1.1.
Base : version publiée v1.0.3 (commit 8b52dd0), conception initiale `2026-11-27-retour-design.md`.

## Intention

Ajouter à DriverJBL-Q Custom ce qui manque encore par rapport à QuantumENGINE pour l'usage quotidien du JBL Quantum 600, sans perdre la légèreté : voir la batterie du casque, atteindre vite le réglage de son spatial de Windows (DTS, Dolby, Windows Sonic), et se mettre à jour sans tout refaire à la main.

## Décisions de l'utilisateur

1. **Batterie** : une ligne dans le menu, le niveau dans l'infobulle, une alerte à 15 %.
2. **Son spatial** : un simple raccourci vers la page son de Windows. Windows ne laisse changer le format qu'à l'appli qui le possède (`SpatialAudioDeviceConfiguration.SetDefaultSpatialAudioFormatAsync` répond `AccessDenied` aux autres) ; pas d'affichage du format actif, pas de voie non documentée.
3. **Mise à jour** : uniquement sur demande, depuis le menu. Aucune vérification automatique.
4. **Installation** : dans le dossier de l'utilisateur, pour que la mise à jour se fasse sans confirmation Windows.
5. **Égaliseur** : aucun.

## Non-objectifs et anti-objectifs

- Pas d'égaliseur, pas de traitement audio, pas de pilote, pas de service : inchangé.
- Pas de vérification réseau en arrière-plan : le réseau n'est utilisé que quand l'utilisateur clique sur « Rechercher une mise à jour ».
- Pas de polling de la batterie : lecture à l'ouverture du dongle, sur notification du casque et à l'ouverture du menu.
- Toujours aucun droit administrateur.

## Approches écartées (rappel de la discussion)

- Égaliseur maison ou piloté via Equalizer APO : refusés par l'utilisateur.
- Choisir le son spatial depuis le menu : impossible par les API publiques ; forcer par une voie non documentée : écarté (fragile).
- Afficher le format spatial actif : écarté par l'utilisateur au profit du raccourci seul.
- Vérification automatique des mises à jour : écartée par l'utilisateur.

## Protocole batterie (décompilation de QuantumENGINE 2.9.4)

Classes `QEService.Q600Series/ProductQ600` (crée `PowerFeature/Battery/HIDV1`) et `QECommon.BatteryLevelProp` (`HIDV1OperatorRNUnmanaged`, `GetID = 0x49`, `InputID = 0x08`).
- Lecture : `GET_FEATURE` `0x49`, réponse `[0x49, niveau]`, niveau sur 1 octet.
- Notification : rapport d'entrée dont l'octet 0 vaut `0x08`.
- Interprétation retenue : niveau en pourcentage 0 à 100 ; toute valeur au-delà de 100 est traitée comme inconnue (ligne masquée). À confirmer sur le casque. L'état de charge n'est pas exposé pour le 600.
- Même identifiant `0x49` que le Quantum 810 documenté par la communauté.

## Conception

### Menu

```
Casque connecté                (grisé)
Batterie 80 %                  (grisé, seulement casque connecté et niveau connu)
─────────────
  Éteint / Bas / • Moyen / Haut
─────────────
Son spatial…
Rechercher une mise à jour
─────────────
✓ Lancer au démarrage de Windows
Quitter
```

Infobulle : `DriverJBL-Q Custom · Moyen · Casque connecté · 80 %` (le dernier segment seulement si le niveau est connu). Les commandes existantes gardent leur place relative.

### Batterie

- Lecture `0x49` quand le casque est annoncé connecté (au même moment que l'envoi du retour de voix), à chaque notification `0x08`, et juste avant d'afficher le menu si le casque est connecté.
- Le fil d'écoute du dongle poste un nouvel événement « batterie » (wParam 3) sur un rapport `0x08` ; la fenêtre relit alors `0x49`.
- Niveau inconnu tant qu'aucune lecture valide ; remis à inconnu quand le casque s'éteint ou que le dongle disparaît.
- Alerte : bulle de notification Windows « Batterie faible : 15 % » quand le niveau passe à 15 % ou moins ; réarmée seulement quand il remonte au-dessus de 20 % (pas de répétition à chaque lecture).

### Son spatial

`Son spatial…` ouvre `ms-settings:sound` (page Son des Paramètres Windows) avec `ShellExecuteW`. Rien d'autre.

### Mise à jour sur demande

- Version compilée dans l'exe : `v1.<mineur>.<n° de run CI>`, transmise par le workflow à `build.cmd` puis au compilateur ; une compilation locale porte `v0.0.0`.
- Le clic lance un fil secondaire (l'icône reste réactive) qui interroge en HTTPS `https://api.github.com/repos/ninjathune-human/DriverJBL-Q-Custom/releases/latest` (WinHTTP, en-tête `User-Agent` obligatoire chez GitHub), extrait `tag_name` et l'URL de l'élément `DriverJBL-Q-Custom.exe`.
- Résultat posté à la fenêtre :
  - à jour : boîte « Vous avez la dernière version (vX). » ;
  - plus récent : boîte « La version vY est disponible. L'installer maintenant ? » ; Oui lance le téléchargement dans le même fil ;
  - échec réseau : boîte « Impossible de vérifier les mises à jour. » avec le détail court.
- Installation : téléchargement en `DriverJBL-Q-Custom.new` à côté de l'exe ; contrôle minimal (taille > 0, commence par `MZ`) ; l'exe courant est renommé en `.old`, le `.new` prend sa place ; le nouvel exe est lancé, l'ancien quitte après avoir libéré le mutex. Au démarrage, un `.old` présent est supprimé. En cas d'échec à une étape, tout est remis en place et un message l'explique.

### Installation dans le dossier utilisateur

- Dossier cible : `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom\DriverJBL-Q-Custom.exe`.
- Au lancement, si l'exe ne tourne pas depuis ce dossier : création du dossier, copie de l'exe, valeur `Run` réécrite vers la copie si le démarrage automatique est actif (ou au premier lancement, comme aujourd'hui), lancement de la copie, sortie.
- Si la copie échoue, l'appli continue depuis son emplacement actuel (pas de boucle).
- La copie lancée affiche une fois une bulle indiquant qu'elle est installée dans le dossier utilisateur et que l'ancien dossier (par exemple `C:\Program Files\DriverJBL-Q Custom`) peut être supprimé.
- Les réglages (registre `HKCU`) ne changent pas.

### Fichiers touchés

- `proto.h` + `tests/test_proto.c` : constantes batterie, analyse du rapport `0x08`, validité du niveau, comparaison de versions, extraction d'une chaîne JSON (fonctions pures, testées).
- `dongle.c` / `dongle.h` : événement batterie (wParam 3).
- `update.c` / `update.h` (nouveaux) : requête GitHub, téléchargement, remplacement de l'exe.
- `DriverJBL-Q-Custom.c` : menu, infobulle, alerte, raccourci, auto-installation, branchement de la mise à jour.
- `build.cmd` : `update.c`, `winhttp.lib`, version.
- `.github/workflows/release.yml` : version transmise au build, barrière de taille relevée à **300 Ko** (l'exe v1.0.3 fait déjà 190 Ko).
- `README.md` : réécrit **bilingue français / anglais et très concis** (nom, intérêt, principes de fonctionnement, licences), conformément à la règle de l'utilisateur pour tous ses README.
- `index.html` : mention des nouvelles fonctions et de l'installation simplifiée.

## Critères de réussite

- Tests de `proto.h` verts ; compilation sans avertissement (mingw en local, MSVC `/W4 /WX` en CI) ; exe < 300 Ko.
- Sur le PC de l'utilisateur :
  1. Lancer le nouvel exe depuis Téléchargements : il s'installe dans le dossier utilisateur et démarre avec Windows depuis là.
  2. Casque allumé : « Batterie NN % » dans le menu et l'infobulle, cohérent avec l'autonomie restante.
  3. `Son spatial…` ouvre la page Son de Windows.
  4. `Rechercher une mise à jour` : « dernière version » quand c'est le cas ; avec une version plus récente publiée, l'installation se fait sans confirmation Windows et l'appli redémarre seule.
  5. Toujours 0 % de processeur au repos.

## Choix faits par Claude (à vérifier en lisant)

- Seuil d'alerte réarmé au-dessus de 20 %.
- Lecture de la batterie à l'ouverture du menu, pour un chiffre frais sans polling.
- Contrôle du fichier téléchargé limité à la taille et à l'en-tête `MZ` (le téléchargement passe en HTTPS depuis GitHub ; pas de signature).
- Format de version `v1.1.<n° de run>` à partir de cette version.
- Barrière de taille portée à 300 Ko.
- Bulle d'information unique après l'auto-installation.

## Écarts décidés pendant la réalisation

Validés lors des relectures du code, ils priment sur les sections ci-dessus.

- Menu : pas de ligne « Batterie » à part. La ligne d'état devient « Casque connecté, batterie 80 % » quand le niveau est connu, pour que les commandes gardent leur place quel que soit l'état du casque.
- Notification `0x08` : le niveau est lu dans son octet 1 (événement wParam 3, lParam = niveau) ; `0x49` n'est relu que si le rapport est trop court. Pas d'aller-retour lecture-notification possible.
- Échec de vérification : « Impossible de vérifier les mises à jour (HTTP 403). » ou « (erreur N). », selon la cause.
- Mise à jour : téléchargement refusé s'il est tronqué (taille annoncée), trop gros (4 Mo) ou sans en-tête `MZ` ; un ancien `.old` encore verrouillé fait annuler proprement ; l'appli attend jusqu'à 15 s la fin d'une installation avant de se fermer ; si la relance échoue, elle continue et prévient que la mise à jour prendra effet au prochain démarrage.
- Installation : la bulle désigne l'exe de l'instance fermée (par exemple celui de la v1.0.3 dans `C:\Program Files`) comme « ancien fichier » à supprimer, sinon le fichier téléchargé. La copie perd la marque « téléchargé d'Internet » et l'attribut lecture seule. Si la copie échoue, une bulle le dit et indique d'où l'appli fonctionne.
- Son spatial : le README ne mentionne pas DTS Headphone:X ni DTS Sound Unbound pour le Quantum 600, faute d'avoir pu confirmer la licence ; il renvoie seulement aux réglages de son de Windows.
