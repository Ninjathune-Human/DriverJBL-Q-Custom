# DriverJBL-Q Custom 1.1 : plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** ajouter la batterie du casque, un raccourci vers le son spatial de Windows, une mise à jour sur demande et l'auto-installation dans le dossier utilisateur, sans alourdir l'appli.

**Architecture :** les règles pures (batterie, versions, JSON, validation d'exe) vont dans `proto.h`, testées avec gcc. Le réseau et le remplacement de l'exe vont dans un nouveau module `update.c`. `dongle.c` gagne un événement batterie. `DriverJBL-Q-Custom.c` porte le menu, l'infobulle, les bulles, l'auto-installation et la reprise d'une instance déjà lancée.

**Tech Stack :** C99, API Win32 (`user32`, `shell32`, `advapi32`, `hid`, `setupapi`, `winhttp`), MSVC `cl` en CI, mingw-w64 en local, GitHub Actions.

**Spec :** `docs/superpowers/specs/2026-12-27-batterie-maj-design.md` (et la conception initiale `docs/superpowers/specs/2026-11-27-retour-design.md` pour tout ce qui ne change pas).

## Global Constraints

- Windows 10 et 11, 64 bits ; aucun droit administrateur ; aucun pilote, service ni traitement audio ; aucun égaliseur.
- Aucun polling, aucun minuteur périodique ; le réseau n'est utilisé que sur clic « Rechercher une mise à jour ».
- `DriverJBL-Q-Custom.exe` < 300 Ko (307200 octets).
- Batterie : lecture `GET_FEATURE 0x49` (réponse `[0x49, niveau]`), notification = rapport d'entrée d'octet 0 `0x08` ; niveau valide 0 à 100 ; alerte à 15 % ou moins, réarmée au-dessus de 20 %.
- Son spatial : `ShellExecuteW(NULL, L"open", L"ms-settings:sound", NULL, NULL, SW_SHOWNORMAL)`, rien d'autre.
- Mise à jour : `https://api.github.com/repos/ninjathune-human/DriverJBL-Q-Custom/releases/latest`, élément `DriverJBL-Q-Custom.exe`, en-tête `User-Agent` obligatoire.
- Version : `v1.1.<n° de run CI>` transmise par la variable `APP_VERSION` ; `v0.0.0` en compilation locale.
- Installation : `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom\DriverJBL-Q-Custom.exe`.
- Inchangés : registre `HKCU\Software\DriverJBL-Q Custom` (DWORD `Level`), valeur `Run` « DriverJBL-Q Custom », mutex `DriverJBL-Q-Custom.Instance`, classe de fenêtre `DriverJBLQCustomWnd`, niveaux 0 à 3.
- Libellés exacts : « Batterie %d %% », « Son spatial\u2026 », « Rechercher une mise \u00e0 jour », bulle « Batterie faible : %d %% ».
- Sources ASCII seulement (accents en `\u`), commentaires en français ; zéro avertissement mingw `-std=c99 -Wall -Wextra -Werror -Wconversion -Wshadow -Wsign-compare` ; code prévu pour MSVC `/W4 /WX` (éviter C4996, C4100, C4244/C4267, C4706, C4127, C4701).
- README bilingue français / anglais et très concis : nom, intérêt, principes de fonctionnement, licences.
- Commits terminés par les deux lignes d'attribution de la session.

## Review Focus

1. **Ancienne version déjà lancée** (v1.0.3 depuis `Program Files`) quand on lance la nouvelle : la nouvelle doit fermer l'ancienne (`WM_CLOSE` à la fenêtre `DriverJBLQCustomWnd`, attente de la fin de son processus) et prendre la main, pas sortir en silence. Tâche 4, vérification matérielle n°1.
2. **GitHub injoignable ou réponse non 200** (hors ligne, 403 de limite d'appels, 404) : message « Impossible de vérifier les mises à jour. », menu de nouveau utilisable. Tâche 3, test manuel hors ligne.
3. **Téléchargement tronqué ou page HTML à la place de l'exe** : refus, exe en place intact, `.new` supprimé. Tâche 1 `test_looks_like_exe`, tâche 3.
4. **Niveau de batterie hors 0 à 100** (par exemple 0xFF) : ligne masquée, aucune alerte. Tâche 1 `test_battery_valid`, `test_battery_alert_invalid`.
5. **Clics répétés sur « Rechercher une mise à jour »** pendant une vérification : ignorés tant que la précédente n'est pas finie. Tâche 3.

---

### Task 1 : règles pures et tests

**Files :**
- Modify : `proto.h`
- Test : `tests/test_proto.c`

**Interfaces :**
- Produces (dans `proto.h`, `static inline`, C99, aucun en-tête Windows) :
  - `RT_MSG_BATTERY_GET 0x49`, `RT_MSG_BATTERY_NOTIFY 0x08`, `RT_BATTERY_ALERT 15`, `RT_BATTERY_REARM 20` ;
  - `int rt_battery_event(const unsigned char *buf, size_t len)` : 1 si `len >= 1` et `buf[0] == 0x08`, sinon 0 ;
  - `int rt_battery_valid(int level)` : 1 si 0 ≤ level ≤ 100 ;
  - `int rt_battery_alert(int level, int *armed)` : niveau invalide → 0 sans rien changer ; `level > 20` → `*armed = 1`, retourne 0 ; `*armed` et `level <= 15` → `*armed = 0`, retourne 1 ; sinon 0 ;
  - `int rt_version_cmp(const char *a, const char *b)` : compare `vX.Y.Z` (préfixe `v` facultatif, composants absents = 0, texte illisible = 0.0.0) ; -1, 0 ou 1 ;
  - `int rt_json_string(const char *json, const char *key, char *out, size_t cap)` : copie la valeur de la première paire `"key":"valeur"` (espaces tolérés autour de `:`) ; 0, ou -1 si absente ou si `cap` trop petit (`out` vidé) ;
  - `int rt_json_asset_url(const char *json, const char *asset, char *out, size_t cap)` : parmi les valeurs de `"browser_download_url"`, la première qui se termine par `"/" + asset` ; 0 ou -1 ;
  - `int rt_looks_like_exe(const unsigned char *buf, size_t len)` : 1 si `len >= 64` et `buf[0] == 'M'` et `buf[1] == 'Z'`.

- [ ] **Step 1 : écrire les tests qui échouent** (même macro `CHECK` que l'existant) :
  - `test_battery_event` : `{0x08, 0x50}` → 1 ; `{0x08}` longueur 1 → 1 ; `{0x09, 1}` → 0 ; longueur 0 → 0.
  - `test_battery_valid` : 0, 50, 100 → 1 ; -1, 101, 255 → 0.
  - `test_battery_alert` : `armed = 1` ; 30 → 0 ; 15 → 1 et `armed == 0` ; 14 → 0 ; 18 → 0 ; 21 → 0 et `armed == 1` ; 10 → 1.
  - `test_battery_alert_invalid` : `armed = 1` ; 255 → 0 et `armed == 1` ; -1 → 0 et `armed == 1`.
  - `test_version_cmp` : (`"v1.1.10"`, `"v1.1.9"`) → 1 ; (`"v1.0.3"`, `"v1.1.1"`) → -1 ; (`"1.1.4"`, `"v1.1.4"`) → 0 ; (`"v1.1"`, `"v1.1.0"`) → 0 ; (`"v0.0.0"`, `"v1.0.3"`) → -1 ; (`"abc"`, `"v0.0.0"`) → 0.
  - `test_json_string` : `{"tag_name": "v1.1.7","x":"y"}` clé `tag_name` → 0 et `"v1.1.7"` ; clé `absent` → -1 ; `cap` de 4 → -1 et `out[0] == 0`.
  - `test_json_asset_url` : JSON avec deux URL, `.../download/v1.1.7/notes.txt` puis `.../download/v1.1.7/DriverJBL-Q-Custom.exe` ; asset `DriverJBL-Q-Custom.exe` → la seconde ; asset `autre.exe` → -1.
  - `test_looks_like_exe` : 64 octets commençant par `MZ` → 1 ; 63 octets `MZ` → 0 ; 64 octets commençant par `<!` → 0.

- [ ] **Step 2 : vérifier l'échec** : `gcc -std=c99 -Wall -Wextra -Werror -Wconversion -I. tests/test_proto.c -o /tmp/t && /tmp/t` → échec de compilation (fonctions absentes).

- [ ] **Step 3 : implémenter** les fonctions dans `proto.h` (sans fonction CRT dépréciée par MSVC ; boucles explicites, `strstr`, `memcpy`, `strlen` permis).

- [ ] **Step 4 : vérifier le succès** : même commande → `0 echec(s)` ; puis compilation `x86_64-w64-mingw32-gcc` des mêmes tests (compilation seule).

- [ ] **Step 5 : commit** « Ajouter les règles de batterie, de version et de mise à jour ».

### Task 2 : batterie et son spatial dans le menu

**Files :**
- Modify : `dongle.c`, `dongle.h`, `DriverJBL-Q-Custom.c`

**Interfaces :**
- Consumes : `rt_battery_event`, `rt_battery_valid`, `rt_battery_alert`, `RT_MSG_BATTERY_GET` ; existants `dongle_get`, `apply_level`, `tray_fill`, `menu_show`, `rescan`, `g_state`.
- Produces :
  - `dongle.h` : le fil d'écoute poste aussi wParam **3** sur un rapport `rt_battery_event` (commentaire du contrat mis à jour) ;
  - `DriverJBL-Q-Custom.c` : `static int g_battery = -1` (inconnu), `static int g_battery_armed = 1`, `static void battery_refresh(void)` (lit `0x49`, met `g_battery` à la valeur si `rt_battery_valid`, sinon -1 ; déclenche la bulle si `rt_battery_alert` ; appelle `tray_update`), `static void tray_balloon(const wchar_t *title, const wchar_t *text)` (`NIF_INFO`, `NIIF_WARNING` pour la batterie) ; identifiant de menu `IDM_SPATIAL`.

- [ ] **Step 1 : `dongle.c`** : dans le fil d'écoute, après le traitement de `rt_connected_event`, poster wParam 3 si `rt_battery_event`. Rien d'autre ne change dans le fil.
- [ ] **Step 2 : batterie dans l'appli** :
  - `battery_refresh()` appelée dans la branche `TIMER_APPLY` (après `apply_level`), sur `WM_DONGLE` wParam 3, et en tête de `menu_show` si `g_state == ST_HEADSET_ON` ;
  - `g_battery = -1` chaque fois que l'état passe à `ST_HEADSET_OFF` ou `ST_NO_DONGLE` ;
  - infobulle : ` \u00b7 %d %%` ajouté seulement si `g_battery >= 0` (garder la taille de `szTip`) ;
  - menu : ligne grisée « Batterie %d %% » juste sous la ligne d'état, seulement si connecté et `g_battery >= 0` ;
  - bulle : titre « DriverJBL-Q Custom », texte « Batterie faible : %d %% ».
- [ ] **Step 3 : son spatial** : entrée « Son spatial\u2026 » (`IDM_SPATIAL`) dans un nouveau groupe sous les niveaux, avant le séparateur de « Lancer au démarrage de Windows » ; action = l'appel `ShellExecuteW` des contraintes globales. Les commandes existantes gardent leur ordre.
- [ ] **Step 4 : vérifier** : commande mingw complète (windres + gcc avec `-Wshadow -Wsign-compare`, voir README de compilation) sans avertissement ; tests `proto.h` toujours verts.
- [ ] **Step 5 : commit** « Afficher la batterie et ajouter le raccourci Son spatial ».

### Task 3 : mise à jour sur demande

**Files :**
- Create : `update.h`, `update.c`
- Modify : `DriverJBL-Q-Custom.c`, `build.cmd`, `.github/workflows/release.yml`

**Interfaces :**
- Consumes : `rt_version_cmp`, `rt_json_string`, `rt_json_asset_url`, `rt_looks_like_exe`.
- Produces :
  - `update.h` :
    - `typedef struct { int newer; char tag[32]; char url[512]; } UpdateInfo;`
    - `enum { UPD_OK = 0, UPD_ERR_NET = -1, UPD_ERR_FORMAT = -2, UPD_ERR_FILE = -3 };`
    - `int update_check(const char *current, UpdateInfo *info)` : requête GitHub, statut HTTP 200 exigé, corps lu jusqu'à 256 Ko ; `newer = rt_version_cmp(tag, current) > 0` ;
    - `int update_install(const char *url, const wchar_t *exe)` : télécharge (redirections suivies, 4 Mo au plus) vers `<exe>.new`, valide avec `rt_looks_like_exe`, renomme `<exe>` en `<exe>.old` puis `<exe>.new` en `<exe>` ; à tout échec, remet l'exe d'origine et supprime `.new` ;
    - `void update_cleanup(const wchar_t *exe)` : supprime `<exe>.old` s'il existe (sans erreur si impossible).
  - `DriverJBL-Q-Custom.c` : `APP_VERSION` (défini par le compilateur, `"v0.0.0"` par défaut dans le source), messages `WM_UPDATE_CHECKED (WM_APP + 3)` et `WM_UPDATE_DONE (WM_APP + 4)`, identifiant `IDM_UPDATE`, `static HANDLE g_mutex` (le mutex passe en global pour pouvoir le libérer avant de lancer la nouvelle version).
- [ ] **Step 1 : `update.c`** avec WinHTTP (`WinHttpOpen` avec agent `DriverJBL-Q-Custom/<version>`, `WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`, délais de 10 s, `WINHTTP_FLAG_SECURE`, en-tête `Accept: application/vnd.github+json`, `WinHttpCrackUrl` pour l'URL de téléchargement).
- [ ] **Step 2 : branchement dans l'appli** :
  - entrée « Rechercher une mise \u00e0 jour » (`IDM_UPDATE`) juste sous « Son spatial\u2026 » ;
  - au clic : si une vérification ou une installation est en cours, ne rien faire ; sinon fil secondaire `update_check(APP_VERSION, …)` qui poste `WM_UPDATE_CHECKED` (résultat en wParam, `UpdateInfo*` alloué sur le tas en lParam, libéré par la fenêtre) ;
  - `WM_UPDATE_CHECKED` : erreur → « Impossible de v\u00e9rifier les mises \u00e0 jour. » ; à jour → « Vous avez la derni\u00e8re version (%hs). » ; plus récent → « La version %hs est disponible. L'installer maintenant ? » (Oui/Non) ; Oui → fil secondaire `update_install` qui poste `WM_UPDATE_DONE` ;
  - `WM_UPDATE_DONE` : échec → « La mise \u00e0 jour a \u00e9chou\u00e9. L'ancienne version reste en place. » ; succès → libérer `g_mutex`, lancer `<exe>` (`ShellExecuteW`), `DestroyWindow` ;
  - boîtes : `MessageBoxW(g_hwnd, …, L"DriverJBL-Q Custom", MB_SETFOREGROUND | …)` ;
  - au démarrage : `update_cleanup(<exe courant>)`.
- [ ] **Step 3 : `build.cmd`** : `if not defined APP_VERSION set "APP_VERSION=v0.0.0"` ; ajouter `update.c`, `winhttp.lib` et `/DAPP_VERSION=\"%APP_VERSION%\"` à la compilation de l'exe ; garder le CRLF.
- [ ] **Step 4 : workflow** : `APP_VERSION: v1.1.${{ github.run_number }}` en variable d'environnement du pas de compilation ; même valeur pour `TAG` ; barrière à `307200` octets avec le message « dépasse 300 Ko » ; notes de version : « moins de 300 Ko ».
- [ ] **Step 5 : vérifier** : compilation mingw (ajouter `update.c` et `-lwinhttp`) sans avertissement ; YAML valide (`python3 -c "import yaml; yaml.safe_load(open('.github/workflows/release.yml'))"`) ; `file build.cmd` → CRLF.
- [ ] **Step 6 : commit** « Ajouter la mise à jour sur demande ».

### Task 4 : auto-installation et reprise de l'instance lancée

**Files :**
- Modify : `DriverJBL-Q-Custom.c`

**Interfaces :**
- Consumes : `g_mutex` (tâche 3), `autostart_enabled`, `autostart_write`, `settings_first_run`, `tray_balloon` (tâche 2).
- Produces :
  - `static BOOL install_target(wchar_t *path, DWORD cap)` : `ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe", …)` ;
  - `static void close_running_instance(void)` : `FindWindowW(L"DriverJBLQCustomWnd", NULL)` (fenêtre ordinaire, pas `HWND_MESSAGE`), `GetWindowThreadProcessId`, `OpenProcess(SYNCHRONIZE)`, `PostMessageW(…, WM_CLOSE, 0, 0)`, puis `WaitForSingleObject` sur le processus, 5 s au plus (le mutex est créé sans propriétaire : on ne peut pas l'attendre) ;
  - `static BOOL self_install(void)` : TRUE si une copie a été lancée (l'appelant quitte).
- [ ] **Step 1 : ordre de démarrage de `wWinMain`** :
  1. chemin de l'exe courant ; `update_cleanup` ;
  2. si l'exe n'est pas déjà `install_target` (comparaison `lstrcmpiW`) : `close_running_instance()`, création du dossier (`CreateDirectoryW` sur `…\Programs` puis `…\Programs\DriverJBL-Q Custom`), `CopyFileW(courant, cible, FALSE)`, lancement de la cible avec l'argument `/installed "<dossier d'origine>"`, sortie ; si une étape échoue, continuer depuis l'emplacement courant ;
  3. mutex : si `CreateMutexW` signale `ERROR_ALREADY_EXISTS`, fermer la poignée, `close_running_instance()`, recréer le mutex ; s'il existe encore, sortir en silence ;
  4. suite existante (`settings_first_run`, réécriture `Run`, fenêtre, icône, notifications, `rescan`) ;
  5. si la ligne de commande contient `/installed "<dossier>"` : bulle d'information « Install\u00e9 dans votre dossier utilisateur. Vous pouvez supprimer l'ancien dossier : <dossier> » (titre « DriverJBL-Q Custom », `NIIF_INFO`).
- [ ] **Step 2 : vérifier** : compilation mingw sans avertissement ; relecture du chemin « dossier d'origine = dossier cible » (aucune boucle de relance).
- [ ] **Step 3 : commit** « S'installer dans le dossier utilisateur et reprendre la main sur une instance lancée ».

### Task 5 : README bilingue, page et conception initiale

**Files :**
- Modify : `README.md`, `index.html`, `docs/superpowers/specs/2026-11-27-retour-design.md`

- [ ] **Step 1 : `README.md`** réécrit, bilingue et très concis : bannière ; **Français** puis **English** ; pour chaque langue : nom, pitch (remplace QuantumENGINE pour le JBL Quantum 600 : retour de voix, batterie, raccourci son spatial, mise à jour sur demande, moins de 300 Ko, sans pilote ni droits administrateur), principes de fonctionnement (dongle HID : `0x5D` retour de voix, `0x49`/`0x08` batterie, `0x68`/`0x09` connexion ; installation automatique dans `%LOCALAPPDATA%\Programs\DriverJBL-Q Custom` au premier lancement ; DTS Headphone:X v2.0 inclus avec le 600 via l'appli gratuite DTS Sound Unbound, réglé dans Windows), licences (MIT ; JBL et Quantum sont des marques de HARMAN, projet indépendant). Pas d'em dash, pas d'emoji.
- [ ] **Step 2 : `index.html`** : les trois points et les étapes d'installation reflètent la 1.1 (télécharger, lancer : l'appli s'installe seule ; batterie ; mise à jour depuis le menu) ; mêmes charte et structure ; captures à 1440×900 et 390×844 (claires) et 1440×900 (sombre) vues avant commit.
- [ ] **Step 3 : conception initiale** : une ligne en tête de `2026-11-27-retour-design.md` renvoyant à la conception 1.1 pour la barrière de taille (300 Ko) et l'emplacement d'installation.
- [ ] **Step 4 : vérifier** : `grep -n '—' README.md index.html` → rien.
- [ ] **Step 5 : commit** « Réécrire le README en français et en anglais et mettre à jour la page ».

### Task 6 : vérification sur le PC (par l'utilisateur)

- [ ] 1. v1.0.3 tournant depuis `Program Files`, lancer le nouvel exe depuis Téléchargements : l'ancienne icône disparaît, la nouvelle apparaît, bulle « Installé dans votre dossier utilisateur… ».
- [ ] 2. Casque allumé : « Batterie NN % » dans le menu et l'infobulle ; chiffre plausible.
- [ ] 3. « Son spatial… » ouvre la page Son de Windows.
- [ ] 4. « Rechercher une mise à jour » : « dernière version » ; Wi-Fi coupé : « Impossible de vérifier… ».
- [ ] 5. À la publication suivante : la mise à jour s'installe sans confirmation Windows et l'appli redémarre seule.
- [ ] 6. Redémarrer Windows : l'appli démarre depuis le dossier utilisateur ; 0 % de processeur au repos.
