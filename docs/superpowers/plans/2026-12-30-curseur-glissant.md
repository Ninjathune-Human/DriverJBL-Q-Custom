# Curseur qui garde le menu ouvert : plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** choisir le niveau d'un clic, d'un glissement ou des flèches sans fermer le menu.

**Architecture :** une règle pure de pas au clavier dans `proto.h` ; un filtre `WH_MSGFILTER` installé autour de `TrackPopupMenu` dans `DriverJBL-Q-Custom.c`, qui consomme les messages de souris et de flèches visant la ligne du curseur, met à jour le niveau et redessine la ligne.

**Tech Stack :** C99, Win32, MSVC en CI, mingw-w64 en local.

**Spec :** `docs/superpowers/specs/2026-12-30-curseur-glissant-design.md`

## Global Constraints

- Pas de minuteur ni de lecture en boucle ; exe < 307200 octets ; MSVC `/W4 /WX` ; sources ASCII ; commentaires en français.
- Filtre installé juste avant `TrackPopupMenu` et retiré juste après ; codes négatifs et autres messages transmis à `CallNextHookEx`.
- README et page : pas de tiret cadratin ni de séparateur « · » ou « | ».

## Review Focus

1. Glissement qui sort de la ligne ou du menu puis relâché dehors : le menu reste ouvert, le niveau suit la position horizontale, bornée à 0..3.
2. Flèche gauche sur Éteint, droite sur Haut : rien ne change (`test_slider_step`).
3. Flèches quand une autre ligne est en surbrillance : comportement normal du menu.
4. Entrée sur la ligne du curseur : menu fermé, niveau inchangé.
5. Redessin : seule la ligne du curseur est redessinée, avec le nouveau niveau, sans scintillement des autres lignes.

---

### Task 1 : règle du pas au clavier

**Files :** Modify `proto.h` ; Test `tests/test_proto.c`

**Interfaces :** Produces `static inline int rt_slider_step(int level, int delta, int count)` : `level + delta` borné à `0..count-1`.

- [ ] **Step 1 : tests** `test_slider_step` : (2, +1, 4) → 3 ; (3, +1, 4) → 3 ; (0, -1, 4) → 0 ; (1, -1, 4) → 0 ; (1, +1, 4) → 2.
- [ ] **Step 2 : échec**, **Step 3 : implémenter**, **Step 4 : succès** (`gcc -std=c99 -Wall -Wextra -Werror -Wconversion -Wshadow -Wsign-compare -I. tests/test_proto.c -o /tmp/t && /tmp/t` → `0 echec(s)`).
- [ ] **Step 5 : commit** « Ajouter le pas du curseur au clavier ».

### Task 2 : filtre du menu, README et page

**Files :** Modify `DriverJBL-Q-Custom.c`, `README.md`, `index.html`

**Interfaces :** Consumes `rt_slider_pick`, `rt_slider_step`, `level_set`, `slider_locate`.

- [ ] **Step 1 : filtre** `static LRESULT CALLBACK menu_filter(int code, WPARAM wp, LPARAM lp)` installé par `SetWindowsHookExW(WH_MSGFILTER, menu_filter, NULL, GetCurrentThreadId())` autour de `TrackPopupMenu`, menu suivi dans `g_menu` :
  - `WM_LBUTTONDOWN` ou `WM_LBUTTONDBLCLK` dans la ligne du curseur : début de glissement, niveau du cran le plus proche, message consommé ;
  - `WM_MOUSEMOVE` pendant un glissement : niveau du cran le plus proche de `pt.x`, message consommé ; glissement terminé si le bouton n'est plus enfoncé ;
  - `WM_LBUTTONUP` pendant un glissement ou dans la ligne : fin du glissement, message consommé ;
  - `WM_KEYDOWN` `VK_LEFT` / `VK_RIGHT` quand la ligne du curseur est en surbrillance (`WM_MENUSELECT`) : `rt_slider_step`, message consommé.
- [ ] **Step 2 : redessin** : nouveau niveau dans l'élément (`SetMenuItemInfoW`, `MIIM_DATA`), puis `InvalidateRect` + `UpdateWindow` sur la seule ligne, dans la fenêtre du menu trouvée sous la ligne (`WindowFromPoint`, classe `#32768`, même fil).
- [ ] **Step 3 : nettoyage** : `IDM_SLIDER` renvoyé par `TrackPopupMenu` (Entrée) ne change rien ; l'ancien traitement du clic après fermeture disparaît ; `WM_MENUSELECT` ne fait plus que suivre la surbrillance de la ligne.
- [ ] **Step 4 : README et page** : le curseur se règle d'un clic, en glissant ou aux flèches, sans fermer le menu.
- [ ] **Step 5 : vérifier** : tests `0 echec(s)` ; build mingw strict sans avertissement ; `grep -n '—' README.md index.html` vide.
- [ ] **Step 6 : commit** « Garder le menu ouvert pendant le réglage du curseur ».

### Task 3 : publication (après relecture)

- [ ] Fusion dans main, poussée : la CI publie v1.1.7 ; l'utilisateur installe par « Rechercher une mise à jour ».
