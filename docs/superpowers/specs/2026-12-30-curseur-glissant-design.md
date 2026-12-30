# DriverJBL-Q Custom 1.1.7 : curseur qui garde le menu ouvert : conception

Date : 30/12/2026. Statut : validée par l'utilisateur (« Ok pour la proposition »).

## Intention

Retour sur la v1.1.6 : quand on clique sur Bas, Moyen ou Haut, le menu ne doit pas se fermer.

## Approches

- Rouvrir le menu juste après le clic (écartée : clignotement visible, pas de glissement possible).
- Intercepter les messages du menu pendant qu'il est ouvert (choisie) : un filtre de messages (`WH_MSGFILTER`, code `MSGF_MENU`) traite les clics sur la ligne du curseur avant Windows, qui ne ferme donc pas le menu. Cela permet aussi de faire glisser le curseur.

## Conception

- Clic sur la ligne du curseur : le cran le plus proche est choisi, le curseur se déplace aussitôt, le menu reste ouvert.
- Glisser, bouton maintenu : le curseur suit la souris de cran en cran, même si la souris sort de la ligne ; le niveau est enregistré et envoyé au casque à chaque changement.
- Clavier, ligne du curseur en surbrillance : flèches gauche et droite pour changer de niveau (bornées à Éteint et Haut) ; Entrée ferme le menu sans rien changer.
- Un clic sur une autre commande ou en dehors du menu le ferme comme avant.
- README et page mis à jour ; publication en v1.1.7.

## Contraintes

Celles de la 1.1 : pas de minuteur ni de lecture en boucle, exe sous 300 Ko, MSVC `/W4 /WX`, sources ASCII. Le filtre n'existe que pendant l'ouverture du menu.
