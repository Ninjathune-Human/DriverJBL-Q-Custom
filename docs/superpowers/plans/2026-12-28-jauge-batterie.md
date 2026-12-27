# Jauge de batterie dans le menu : plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** remplacer la ligne grisée « Casque connecté, batterie 80 % » par une ligne dessinée : texte normal, barre de niveau, pourcentage, rouge à 15 % ou moins.

**Architecture :** deux règles pures (largeur remplie, seuil rouge) dans `proto.h`, testées sous Linux ; la ligne devient un élément de menu dessiné par l'appli (`MF_OWNERDRAW`) géré par `WM_MEASUREITEM` et `WM_DRAWITEM` dans `DriverJBL-Q-Custom.c`.

**Tech Stack :** C99, Win32 GDI, MSVC en CI, mingw-w64 en local.

**Spec :** `docs/superpowers/specs/2026-12-28-jauge-batterie-design.md`

## Global Constraints

- Aucun minuteur nouveau, aucune lecture en boucle ; exe < 307200 octets ; MSVC `/W4 /WX` (éviter C4996, C4244/C4267, C4706, C4127, C4701, C4189, fonctions dépréciées par strsafe.h) ; sources ASCII (accents en `\u`), commentaires en français.
- Couleurs : texte et remplissage `GetSysColor(COLOR_MENUTEXT)`, contour `GetSysColor(COLOR_GRAYTEXT)`, remplissage rouge `RGB(0xC4, 0x2B, 0x1C)` à 15 % ou moins (`RT_BATTERY_ALERT`).
- Ligne dessinée seulement si `g_state == ST_HEADSET_ON && g_battery >= 0` ; sinon la ligne grisée actuelle (`STATE_NAMES[g_state]`), inchangée.
- Ligne non cliquable, jamais en surbrillance ; commandes du menu, infobulle, alerte et lecture de la batterie inchangées.
- README bilingue et page : pas de tiret cadratin, pas de séparateur « · » ou « | » dans le texte.

## Review Focus

1. Niveau 0, 1, 15, 16, 100 % : remplissage nul, minimal, rouge, normal, plein sans déborder du contour (tests `test_gauge_fill`, `test_gauge_low`).
2. Échelle d'affichage 125 à 200 % : tailles calculées depuis la police des menus à la résolution de l'écran, rien de coupé (vérification sur le PC de l'utilisateur).
3. Survol ou navigation au clavier sur la ligne : aucune surbrillance (`ODS_SELECTED` ignoré, élément désactivé).
4. Batterie inconnue à l'ouverture du menu : ligne grisée habituelle, pas de jauge vide (choix fait dans `menu_show` après la lecture).
5. Casque qui s'éteint pendant que le menu est ouvert : la ligne déjà dessinée reste valide, elle n'est pas redessinée avec des données fausses (le dessin ne lit que les valeurs figées à l'ouverture).

---

### Task 1 : règles pures de la jauge

**Files :** Modify `proto.h` ; Test `tests/test_proto.c`

**Interfaces :**
- Produces : `static inline int rt_gauge_fill(int level, int width)` : pixels remplis, `(width * level + 50) / 100`, 0 si `width <= 0` ou niveau invalide ; `static inline int rt_gauge_low(int level)` : 1 si niveau valide et `<= RT_BATTERY_ALERT`.

- [ ] **Step 1 : tests** : `test_gauge_fill` : (0, 80) → 0 ; (1, 80) → 1 ; (15, 80) → 12 ; (50, 80) → 40 ; (100, 80) → 80 ; (101, 80) → 0 ; (-1, 80) → 0 ; (50, 0) → 0. `test_gauge_low` : 0 → 1 ; 15 → 1 ; 16 → 0 ; 100 → 0 ; -1 → 0 ; 101 → 0.
- [ ] **Step 2 : échec** : `gcc -std=c99 -Wall -Wextra -Werror -Wconversion -Wshadow -Wsign-compare -I. tests/test_proto.c -o /tmp/t` échoue (fonctions absentes).
- [ ] **Step 3 : implémenter** les deux fonctions après `rt_battery_alert`.
- [ ] **Step 4 : succès** : même commande puis `/tmp/t` → `0 echec(s)`.
- [ ] **Step 5 : commit** « Ajouter les règles de la jauge de batterie ».

### Task 2 : ligne dessinée dans le menu, README et page

**Files :** Modify `DriverJBL-Q-Custom.c`, `README.md`, `index.html`

**Interfaces :**
- Consumes : `rt_gauge_fill`, `rt_gauge_low`, `g_state`, `g_battery`, `STATE_NAMES`.
- Produces : `IDM_GAUGE` (ajouté en fin d'énumération des commandes) ; `static void gauge_measure(MEASUREITEMSTRUCT *mi)` ; `static void gauge_draw(const DRAWITEMSTRUCT *di)`.

- [ ] **Step 1 : menu** : dans `menu_show`, si casque connecté et niveau connu, `AppendMenuW(menu, MF_OWNERDRAW | MF_DISABLED, IDM_GAUGE, NULL)` ; sinon la ligne grisée actuelle avec `STATE_NAMES[g_state]` seul (l'ancien texte « , batterie %d %% » disparaît).
- [ ] **Step 2 : mesures** (`gauge_measure`, appelé sur `WM_MEASUREITEM` quand `CtlType == ODT_MENU && itemID == IDM_GAUGE`, retour TRUE) :
  - `dpi = GetDpiForWindow(g_hwnd)` ; police : `lfMenuFont` de `SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, ...)` ;
  - `h` = hauteur du texte (`GetTextMetricsW`, `tmHeight`) ;
  - marge gauche = `2 * GetSystemMetricsForDpi(SM_CXMENUCHECK, dpi) + 2` ; écart texte-barre = `h` ; barre `5 * h` sur `max(h / 2, 4)` ; écart barre-pourcentage = `h / 2` ; marge droite = `h` ;
  - largeur = marge gauche + largeur de « Casque connect\u00e9 » + écarts + barre + largeur de « 100 % » + marge droite ; hauteur = `h + MulDiv(8, dpi, 96)`.
  - Un seul calcul de disposition partagé par la mesure et le dessin (fonction ou structure à ton choix), police créée puis détruite à chaque appel.
- [ ] **Step 3 : dessin** (`gauge_draw`, sur `WM_DRAWITEM` mêmes conditions, retour TRUE) : fond non peint (`SetBkMode(TRANSPARENT)`), `ODS_SELECTED` ignoré ; texte « Casque connect\u00e9 » puis « %d %% » centrés verticalement en `COLOR_MENUTEXT` ; contour 1 px `COLOR_GRAYTEXT` (`FrameRect`) ; remplissage intérieur retrait 2 px, largeur `rt_gauge_fill(g_battery, largeur intérieure)`, rouge si `rt_gauge_low(g_battery)`. Objets GDI restaurés et détruits.
- [ ] **Step 4 : README** : ligne Batterie FR et EN : la première ligne du menu montre une jauge et le pourcentage, en rouge à 15 % ou moins ; retirer « Lecture encore à confirmer sur un casque réel » et « Not yet verified on a real headset » (l'utilisateur a confirmé la lecture le 28/12). **Page** : la ligne d'état du dessin SVG montre « Casque connecté », une barre (contour gris, remplissage 80 %) et « 80 % » ; retirer la note « La lecture de la batterie ne l'a pas encore été » et dire que le retour de la voix et la batterie ont été vérifiés sur un casque Quantum 600.
- [ ] **Step 5 : vérifier** : tests `0 echec(s)` ; build mingw strict (`-municode -mwindows -O1 -s`, avec `update.c`, `-lwinhttp`) sans avertissement ; `grep -n '—' README.md index.html` vide ; captures de la page à 1440 et 390 px regardées.
- [ ] **Step 6 : commit** « Afficher la batterie en jauge dans le menu ».

### Task 3 : publication (après relecture)

- [ ] Fusion dans main, poussée : la CI publie v1.1.5 et déplace `deploye`. L'utilisateur installe par « Rechercher une mise à jour » et envoie une capture du menu pour l'alignement.
