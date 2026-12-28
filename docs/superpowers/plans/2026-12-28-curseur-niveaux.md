# Curseur des niveaux et jauge en couleur : plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** jauge colorée selon le niveau, curseur cliquable des niveaux de retour de la voix avec légende, libellé « Paramètres son de Windows… », première ligne alignée.

**Architecture :** règles pures (teinte de la jauge, cran le plus proche) dans `proto.h`, testées ; deux éléments de menu dessinés par l'appli (`IDM_GAUGE` existant, `IDM_SLIDER` nouveau) dans `DriverJBL-Q-Custom.c`.

**Tech Stack :** C99, Win32 GDI, MSVC en CI, mingw-w64 en local.

**Spec :** `docs/superpowers/specs/2026-12-28-curseur-niveaux-design.md`

## Global Constraints

- Pas de minuteur ni de lecture en boucle ; exe < 307200 octets ; MSVC `/W4 /WX` ; sources ASCII (accents en `\u`) ; commentaires en français.
- Couleurs de jauge : `RGB(0x10, 0x7C, 0x10)` au-dessus de 30 %, `RGB(0xF7, 0x63, 0x0C)` de 16 à 30 %, `RGB(0xC4, 0x2B, 0x1C)` à 15 % ou moins.
- Libellés : « Retour de la voix », « Param\u00e8tres son de Windows\u2026 », niveaux `LEVEL_NAMES` existants.
- Le menu garde le même nombre de lignes et leur ordre quel que soit l'état du casque.
- README et page : pas de tiret cadratin ni de séparateur « · » ou « | » dans le texte.

## Review Focus

1. Clic juste entre deux crans, avant le premier ou après le dernier : niveau voisin le plus proche, jamais hors de 0 à 3 (`test_slider_pick`).
2. Validation au clavier de la ligne du curseur (curseur de la souris ailleurs) : niveau suivant en boucle, pas un niveau tiré de la position de la souris.
3. Niveaux 15, 16, 30, 31 % : rouge, orange, orange, vert (`test_gauge_tone`).
4. Échelle 125 à 200 % : légendes non coupées, crans alignés sous les libellés.
5. Casque éteint ou dongle absent : le curseur reste utilisable (le niveau est enregistré et sera envoyé à la connexion), comme les anciennes lignes.

---

### Task 1 : règles pures

**Files :** Modify `proto.h` ; Test `tests/test_proto.c`

**Interfaces :**
- Produces : `RT_BATTERY_WARN 30` ; `enum { RT_TONE_NONE = -1, RT_TONE_OK, RT_TONE_WARN, RT_TONE_LOW }` ; `static inline int rt_gauge_tone(int level)` (NONE si invalide, LOW si `<= RT_BATTERY_ALERT`, WARN si `<= RT_BATTERY_WARN`, sinon OK) remplace `rt_gauge_low` (supprimée) ; `static inline int rt_slider_pick(int x, int first, int step, int count)` : indice du cran le plus proche, crans en `first + i * step`, borné à `0..count-1`, 0 si `step <= 0` ou `count <= 0`.

- [ ] **Step 1 : tests** : `test_gauge_tone` : -1 → NONE ; 101 → NONE ; 0 → LOW ; 15 → LOW ; 16 → WARN ; 30 → WARN ; 31 → OK ; 100 → OK. `test_slider_pick` (first 100, step 60, count 4) : 100 → 0 ; 129 → 0 ; 131 → 1 ; 160 → 1 ; 280 → 3 ; 400 → 3 ; 10 → 0 ; step 0 → 0. Retirer `test_gauge_low`.
- [ ] **Step 2 : échec**, **Step 3 : implémenter**, **Step 4 : succès** avec `gcc -std=c99 -Wall -Wextra -Werror -Wconversion -Wshadow -Wsign-compare -I. tests/test_proto.c -o /tmp/t && /tmp/t` → `0 echec(s)`.
- [ ] **Step 5 : commit** « Ajouter la teinte de la jauge et le choix du cran ».

### Task 2 : menu, README et page

**Files :** Modify `DriverJBL-Q-Custom.c`, `README.md`, `index.html`

**Interfaces :**
- Consumes : `rt_gauge_tone`, `rt_slider_pick`, `rt_gauge_fill`.
- Produces : `IDM_SLIDER` en fin d'énumération ; mesure et dessin du curseur dans les mêmes gestionnaires `WM_MEASUREITEM` / `WM_DRAWITEM` que la jauge.

- [ ] **Step 1 : jauge** : couleur de remplissage selon `rt_gauge_tone` ; marge gauche du texte `2 * SM_CXMENUCHECK - MulDiv(11, dpi, 96)` (recalage mesuré : 13 px de trop avec `2 * cx + 2`).
- [ ] **Step 2 : menu** : à la place des quatre lignes de niveaux, une ligne grisée « Retour de la voix » puis `AppendMenuW(menu, MF_OWNERDRAW, IDM_SLIDER, (LPCWSTR)(ULONG_PTR)(UINT)g_level)` ; « Son spatial\u2026 » renommé « Param\u00e8tres son de Windows\u2026 ».
- [ ] **Step 3 : dessin du curseur** : hauteur deux lignes de texte plus marges ; libellés centrés sous les crans ; pas entre crans = plus large libellé + hauteur du texte ; premier cran centré sous le premier libellé, lui-même aligné sur la marge gauche du texte ; trait de 2 px gris (`COLOR_GRAYTEXT`), petits crans gris, curseur plein couleur du texte sur le niveau figé dans l'élément ; fond repeint avec le thème `MENU` ; surbrillance ignorée. Positions des crans à l'écran retenues au dessin (`WindowFromDC` + `MapWindowPoints`).
- [ ] **Step 4 : clic** : si `TrackPopupMenu` renvoie `IDM_SLIDER`, `GetCursorPos` ; si le point est dans la ligne retenue, niveau = `rt_slider_pick(x, premier cran, pas, 4)`, sinon (clavier) niveau suivant modulo 4 ; puis même traitement que l'ancien choix de niveau (enregistrer, infobulle, envoi si casque connecté).
- [ ] **Step 5 : README et page** : menu décrit avec la jauge colorée, le curseur et « Paramètres son de Windows… » ; dessin SVG de la page mis à jour (jauge verte à 80 %, légende, curseur sur Haut ou Moyen, libellé renommé) ; retirer la règle CSS `.drawing .state` si elle reste inutilisée.
- [ ] **Step 6 : vérifier** : tests `0 echec(s)` ; build mingw strict sans avertissement ; captures de la page regardées ; `grep -n '—' README.md index.html` vide.
- [ ] **Step 7 : commit** « Curseur des niveaux, jauge en couleur et paramètres son ».

### Task 3 : publication (après relecture)

- [ ] Fusion dans main, poussée : la CI publie v1.1.6 ; l'utilisateur installe par « Rechercher une mise à jour » et envoie une capture.
