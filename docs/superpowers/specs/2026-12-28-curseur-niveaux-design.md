# DriverJBL-Q Custom 1.1.6 : jauge en couleur, curseur des niveaux, libellé : conception

Date : 28/12/2026. Statut : validée par l'utilisateur (choix A, couleurs, libellé et alignement acceptés).

## Intention

Retour sur la v1.1.5, capture à l'appui : la jauge doit être en couleur, les niveaux de retour de la voix doivent avoir une légende, idéalement un curseur sur une ligne, et « Son spatial… » doit dire ce qu'il ouvre. La capture montre aussi « Casque connecté » décalé de 13 px vers la droite par rapport à « Éteint ».

## Approches

- A. Curseur cliquable dans le menu (choisie) : une ligne dessinée avec quatre crans et leur légende ; un clic sur un cran choisit le niveau et ferme le menu.
- B. Panneau à la place du menu, curseur vraiment déplaçable (écartée : nettement plus de code, autre type de fenêtre).
Un menu Windows se ferme au premier clic : on ne peut pas y faire glisser un curseur.

## Conception

```
Casque connecté   [███░░░░░░░]  33 %
──────────────────────
Retour de la voix                (grisé)
○──────○──────○──────●
Éteint   Bas   Moyen   Haut
──────────────────────
Paramètres son de Windows…
Rechercher une mise à jour
──────────────────────
✓ Lancer au démarrage de Windows
Quitter
```

- Jauge : remplissage vert au-dessus de 30 %, orange de 16 à 30 %, rouge à 15 % ou moins (`#107C10`, `#F7630C`, `#C42B1C`).
- Première ligne alignée sur le texte des autres lignes (mesure de la capture : 13 px de trop à 100 %).
- Les quatre lignes Éteint, Bas, Moyen, Haut sont remplacées par une légende grisée « Retour de la voix » et une ligne dessinée : trait horizontal, un cran par niveau, curseur plein sur le niveau actif, libellés centrés sous les crans.
- Clic sur la ligne : le niveau du cran le plus proche du clic est choisi, enregistré et envoyé, comme avant. Validation au clavier (Entrée) : passage au niveau suivant, en boucle.
- « Son spatial… » devient « Paramètres son de Windows… » (même action : page Son des paramètres).
- Les autres commandes, l'infobulle, l'alerte et la lecture de la batterie ne changent pas. Les lignes du menu gardent leur place quel que soit l'état du casque.
- README et page mis à jour ; publication en v1.1.6.

## Contraintes

Celles de la 1.1 : pas de minuteur ni de lecture en boucle, exe sous 300 Ko, MSVC `/W4 /WX`, sources ASCII.

## Laissé au réalisateur

Tailles du trait, des crans et du curseur ; ajustement final sur une capture de l'utilisateur.
