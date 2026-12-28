# DriverJBL-Q Custom 1.1.5 : jauge de batterie dans le menu : conception

Date : 28/12/2026. Statut : validée par l'utilisateur, réalisée en version 1.1.5.

## Intention

La batterie s'affiche bien, mais en texte gris sur la première ligne du menu (« Casque connecté, batterie 80 % ») : peu lisible. L'utilisateur veut une jauge qu'on comprend d'un coup d'œil.

## Approches

- A. Jauge dans le menu (choisie par l'utilisateur).
- B. Jauge sur l'icône de la zone de notification : visible sans clic, mais imprécise à 16 pixels. Écartée.
- C. Les deux. Écartée.

Dans le menu, deux façons de la faire :
- ligne dessinée par l'appli (choisie) : vraie barre, couleur normale, rouge au seuil, aucune police particulière requise ;
- caractères Unicode en texte (écartée) : rendu dépendant de la police, pas de rouge, et une ligne non grisée paraîtrait cliquable.

## Conception

Première ligne du menu, seulement quand le casque est connecté et le niveau connu :

```
Casque connecté   [████████░░]  80 %
```

- « Casque connecté » dans la couleur normale du texte des menus, plus en gris.
- Barre horizontale : contour fin gris, remplissage proportionnel au niveau dans la couleur du texte ; remplissage rouge à 15 % ou moins (seule couleur porteuse de sens).
- Pourcentage à droite.
- Ligne non cliquable, sans surbrillance au survol, de la même hauteur que les autres ; tailles calculées depuis la police des menus de Windows, donc nettes à toutes les échelles d'affichage.
- Dans les autres cas (« Dongle absent », « Casque éteint », niveau inconnu) : ligne grisée actuelle, inchangée.
- Les commandes du menu ne bougent pas. Infobulle, alerte à 15 % et lecture de la batterie inchangées.
- Mise à jour : la page et le README montrent la nouvelle ligne ; publication en v1.1.5.

## Contraintes

Mêmes que la 1.1 : aucun minuteur nouveau, aucune lecture en boucle, exe sous 300 Ko, MSVC `/W4 /WX`, sources ASCII.

## Laissé au réalisateur

Dimensions exactes de la barre et marges. L'alignement avec les autres lignes du menu sous Windows 11 ne peut se juger que sur l'écran de l'utilisateur : une capture servira à l'ajuster.
