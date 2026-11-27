![DriverJBL-Q Custom](banner.png)

# DriverJBL-Q Custom

Petite application Windows qui active le **retour de la voix dans le casque** (sidetone, ou « écoute du micro ») du **JBL Quantum 600** sans fil 2,4 GHz, et le réactive chaque fois que le casque s'allume. Elle remplace JBL QuantumENGINE pour ce seul besoin.

- Moins de 200 Ko, aucune installation, aucun pilote. DriverJBL-Q Custom lui-même ne demande aucun droit administrateur.
- Démarre avec Windows, attend le dongle et le casque, puis envoie le niveau choisi : Éteint, Bas, Moyen ou Haut.
- Au repos : aucun minuteur, aucune boucle, 0 % de processeur.
- Le son du casque n'est ni modifié ni traité : DriverJBL-Q Custom ne touche pas au flux audio.

Page de présentation : [index.html](index.html) (publiable avec GitHub Pages).

> **État** : le protocole est celui de QuantumENGINE, mais DriverJBL-Q Custom n'a pas encore été vérifié sur un casque Quantum 600 réel. Les retours d'essai sont les bienvenus.

## Comment ça marche

### Le problème

Le Quantum 600 fonctionne avec les pilotes intégrés de Windows. Mais le retour de la voix est éteint par défaut, et le casque ne le garde pas en mémoire d'un allumage à l'autre. Seul JBL QuantumENGINE sait le rallumer : il renvoie le réglage 100 ms après chaque connexion du casque.

QuantumENGINE 2.9.4 occupe **612 Mo** une fois décompressé. Il installe un pilote noyau (`HarmanFilter.sys`) greffé sur le pilote audio USB, une chaîne de traitements injectés dans le moteur audio de Windows (DTS, spatialisation, détection de pas, limiteur, réduction de bruit du micro, égaliseur), un service .NET 8 avec serveur web local, une interface WinUI et WebView2, Firebase, un outil de mise à jour et un collecteur de plantages. Beaucoup pour un seul réglage.

### Le principe

```
Casque ──2,4 GHz──> dongle USB ──> pilotes Windows ──> son      (inchangé)
                        │
                        └── rapports HID ──> DriverJBL-Q Custom ──> niveau de retour de la voix
```

1. **Attendre.** DriverJBL-Q Custom s'abonne aux arrivées et départs de périphériques HID de Windows. Il ne lit rien en boucle.
2. **Détecter l'allumage.** Le dongle envoie une notification dès que le casque se connecte.
3. **Renvoyer le niveau.** Après 100 ms, DriverJBL-Q Custom envoie le niveau choisi, sans se fier à la valeur qu'annonce le dongle : celui-ci peut afficher le bon niveau alors que le casque ne l'applique pas. Même envoi au lancement, au branchement du dongle et au réveil du PC.

## Installation

1. Téléchargez `DriverJBL-Q-Custom.exe` depuis la page [Releases](../../releases/latest).
2. Placez-le dans un dossier définitif, par exemple `C:\Program Files\DriverJBL-Q Custom\`. Créer un dossier dans `C:\Program Files\` demande une confirmation de Windows, une seule fois : DriverJBL-Q Custom lui-même ne demande aucun droit administrateur.
3. Lancez-le. Windows peut afficher un écran SmartScreen bleu, car l'exécutable n'est pas signé : cliquez sur **Informations complémentaires > Exécuter quand même**.

Au premier lancement, le niveau est réglé sur **Moyen** et le lancement au démarrage de Windows est **activé** (décochable dans le menu). DriverJBL-Q Custom s'installe dans la zone de notification, sans fenêtre : si l'icône n'est pas visible, elle se trouve sous la flèche « Afficher les icônes cachées ».

Quand le dongle est branché, Windows peut afficher une petite fenêtre JBL (« JBL QuantumAI ») qui propose de télécharger QuantumENGINE. Elle est installée automatiquement avec le pilote du casque : avec DriverJBL-Q Custom, elle est inutile et peut être fermée.

## Utilisation

Un clic, gauche ou droit, sur l'icône ouvre le menu :

```
Casque connecté
─────────────
  Éteint
  Bas
• Moyen
  Haut
─────────────
✓ Lancer au démarrage de Windows
Quitter
```

- **Première ligne** (grisée) : l'état, parmi « Casque connecté », « Casque éteint » et « Dongle absent ». L'infobulle de l'icône reprend le niveau et l'état.
- **Éteint, Bas, Moyen, Haut** : choisit le niveau de retour de la voix. Il est enregistré et envoyé aussitôt si le casque est connecté.
- **Lancer au démarrage de Windows** : coche ou décoche le démarrage automatique.
- **Quitter** : ferme DriverJBL-Q Custom.

## Réglages enregistrés

| Réglage | Emplacement |
|---|---|
| Niveau | `HKCU\Software\DriverJBL-Q Custom`, valeur DWORD `Level` (0 à 3) |
| Démarrage automatique | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, valeur `DriverJBL-Q Custom` |

Tout se trouve dans la ruche de l'utilisateur : aucun droit administrateur n'est nécessaire.

## Désinstallation

1. Clic sur l'icône, puis décochez **Lancer au démarrage de Windows**.
2. Clic à nouveau sur l'icône, puis **Quitter**.
3. Supprimez le dossier de `DriverJBL-Q-Custom.exe`.

La clé `HKCU\Software\DriverJBL-Q Custom` peut rester : elle ne contient qu'un nombre.

## Dépannage

| Symptôme | Cause probable | Solution |
|---|---|---|
| L'état reste « Dongle absent » | Dongle débranché, ou autre modèle que le Quantum 600 | Rebrancher le dongle ; DriverJBL-Q Custom reconnaît les identifiants USB `0ECB:203C` et `0ECB:1F46` |
| L'état reste « Casque éteint » | Casque éteint ou hors de portée du dongle | Allumer le casque et le rapprocher du dongle |
| Le niveau est « Éteint » dans le menu | Réglage choisi : DriverJBL-Q Custom n'active rien | Choisir Bas, Moyen ou Haut |
| La voix ne revient pas après l'allumage | DriverJBL-Q Custom n'est pas lancé | Vérifier la présence de l'icône, relancer `DriverJBL-Q-Custom.exe` |
| Rien ne se lance au démarrage de Windows | Case décochée, ou fichier déplacé depuis la coche | Décocher puis recocher **Lancer au démarrage de Windows** |
| Une fenêtre JBL propose QuantumENGINE | « JBL QuantumAI » (`C:\Program Files\JBL\QuantumAI\QuantumAIApp.exe`), installée avec le pilote | Sans objet avec DriverJBL-Q Custom : la fermer |

## Protocole et sources

Le protocole a été établi en analysant JBL QuantumENGINE 2.9.4 à des fins d'interopérabilité. DriverJBL-Q Custom ne reproduit aucun code de JBL : il ne contient que les identifiants de messages nécessaires pour dialoguer avec le dongle.

- **Matériel** : dongle JBL Quantum 600, identifiant fournisseur `0x0ECB`, identifiant produit `0x203C` ou `0x1F46`.
- **Transport** : rapports HID de type *feature* sur le dongle. Le premier octet est l'identifiant du message, suivi d'une valeur d'un octet.
- **Bonne collection HID** : celle où la lecture `0x50` (informations matérielles) réussit.
- **Niveau de retour de la voix** : lecture `0x5C`, écriture `0x5D`. Valeurs : `0` Éteint, `1` Bas, `2` Moyen, `3` Haut.
- **Casque connecté** : lecture `0x68`, notification `0x09` (valeur non nulle = connecté).

Ces identifiants sont les mêmes que ceux du Quantum 810, vérifiés sur matériel par le projet open source [umarabdullah23/jbl-quantum-engine-linux](https://github.com/umarabdullah23/jbl-quantum-engine-linux).

## Compilation

Avec Visual Studio (outils C++) : `build.cmd` compile et lance les tests de `proto.h`, puis produit `DriverJBL-Q-Custom.exe` à la racine. Sur GitHub, le workflow [release.yml](.github/workflows/release.yml) fait la même chose, refuse un exécutable de 200 Ko ou plus, puis publie une version.

## Crédits

- [umarabdullah23/jbl-quantum-engine-linux](https://github.com/umarabdullah23/jbl-quantum-engine-linux), pour la vérification du protocole sur matériel.
- Police de la bannière et de la page : [Instrument Sans](https://fonts.google.com/specimen/Instrument+Sans), licence SIL Open Font License.

JBL et Quantum sont des marques de HARMAN. DriverJBL-Q Custom est un projet indépendant, non affilié à HARMAN.

## Licence

[MIT](LICENSE)
