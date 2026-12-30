/* DriverJBL-Q-Custom.c - appli residente de zone de notification : renvoie le niveau de sidetone au dongle
 * JBL Quantum 600 a chaque connexion du casque et affiche la batterie. Icone, menu, reglages,
 * installation dans le dossier utilisateur ; acces HID dans dongle.c, mise a jour dans update.c. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <strsafe.h>
#include <dbt.h>

#include "proto.h"
#include "dongle.h"
#include "update.h"

/* ---- Constantes ---- */

#define WM_TRAY          (WM_APP + 1)   /* message de rappel de l'icone */
#define WM_DONGLE        (WM_APP + 2)   /* evenements du fil d'ecoute du dongle */
#define WM_UPDATE_CHECKED (WM_APP + 3)  /* wParam = resultat, lParam = UpdateInfo* a liberer */
#define WM_UPDATE_DONE   (WM_APP + 4)   /* wParam = resultat de l'installation */
#define TRAY_UID         1
#define TIMER_APPLY      1              /* 100 ms apres la connexion du casque */
#define TIMER_RESCAN     2              /* 500 ms : regroupe les changements */
#define DELAY_APPLY_MS   100
#define DELAY_RESCAN_MS  500
#define DELAY_RETRY_MS   1000           /* nouvelle tentative : dongle present mais muet */
#define MAX_RETRIES      5              /* nouvelles recherches consecutives sans evenement */
#define CLOSE_WAIT_MS    5000           /* fermeture d'une instance deja lancee */
#define INSTALL_WAIT_MS  15000          /* fin d'une installation en cours, a la fermeture */
#define ICON_TRAY_DARK   2              /* casque blanc : barre des taches sombre */
#define ICON_TRAY_LIGHT  3              /* casque fonce : barre des taches claire */
#define DEFAULT_LEVEL    2              /* Moyen */
#define GAUGE_GREEN      RGB(0x10, 0x7C, 0x10)   /* jauge au-dessus de 30 % */
#define GAUGE_ORANGE     RGB(0xF7, 0x63, 0x0C)   /* jauge de 16 a 30 % */
#define GAUGE_RED        RGB(0xC4, 0x2B, 0x1C)   /* jauge a 15 % ou moins */

enum { IDM_LEVEL0 = 100, IDM_LEVEL1, IDM_LEVEL2, IDM_LEVEL3, IDM_AUTOSTART, IDM_QUIT,
       IDM_SPATIAL, IDM_UPDATE, IDM_GAUGE, IDM_SLIDER };

enum { ST_NO_DONGLE, ST_HEADSET_OFF, ST_HEADSET_ON };

#define APP_TITLE        L"DriverJBL-Q Custom"
#define WND_CLASS        L"DriverJBLQCustomWnd"
#define MUTEX_NAME       L"DriverJBL-Q-Custom.Instance"
#define INSTALL_TARGET   L"%LOCALAPPDATA%\\Programs\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe"
#define KEY_SETTINGS     L"Software\\DriverJBL-Q Custom"
#define KEY_RUN          L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define VALUE_LEVEL      L"Level"
#define VALUE_RUN        L"DriverJBL-Q Custom"

/* Libelles (ASCII uniquement dans le source : caracteres accentues en \u). */
static const wchar_t *const LEVEL_NAMES[RT_LEVEL_MAX + 1] = {
    L"\u00c9teint", L"Bas", L"Moyen", L"Haut"
};
static const wchar_t *const STATE_NAMES[] = {
    L"Dongle absent", L"Casque \u00e9teint", L"Casque connect\u00e9"
};
#define MSG_CHECK_FAILED L"Impossible de v\u00e9rifier les mises \u00e0 jour"

/* ---- Etat global ---- */

static HINSTANCE g_inst;
static HWND      g_hwnd;
static UINT      g_msg_taskbar_created;
static int       g_level = DEFAULT_LEVEL;
static int       g_state = ST_NO_DONGLE;
static Dongle   *g_dongle;
static HDEVNOTIFY g_devnotify;
static int       g_retries;          /* remis a 0 : peripherique, reveil, casque annonce */
static int       g_battery = -1;     /* pourcentage, -1 si inconnu */
static int       g_battery_armed = 1;
static HANDLE    g_mutex;            /* instance unique, cree sans proprietaire */
static BOOL      g_update_busy;      /* verification ou installation en cours */
static HANDLE    g_install_thread;   /* fil d'installation, attendu a la fermeture */
static BOOL      g_install_failed;   /* copie dans le dossier utilisateur impossible */

/* ---- Reglages (registre) ---- */

/* Niveau enregistre, ou DEFAULT_LEVEL si absent ou invalide. */
static int settings_load_level(void)
{
    HKEY key;
    DWORD value = 0, size = (DWORD)sizeof(value), type = 0;
    int level = DEFAULT_LEVEL;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY_SETTINGS, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return DEFAULT_LEVEL;
    if (RegQueryValueExW(key, VALUE_LEVEL, NULL, &type, (LPBYTE)&value, &size) == ERROR_SUCCESS
        && type == REG_DWORD && value <= (DWORD)RT_LEVEL_MAX)
        level = (int)value;
    RegCloseKey(key);
    return level;
}

static void settings_save_level(int level)
{
    HKEY key;
    DWORD value;

    if (!rt_level_valid(level)) return;
    value = (DWORD)level;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY_SETTINGS, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &key, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, VALUE_LEVEL, 0, REG_DWORD, (const BYTE *)&value, (DWORD)sizeof(value));
    RegCloseKey(key);
}

/* Chemin complet de l'exe en cours ; FALSE s'il ne tient pas dans le tampon. */
static BOOL exe_path(wchar_t *buf, DWORD cap)
{
    DWORD n = GetModuleFileNameW(NULL, buf, cap);
    return n != 0 && n < cap;
}

/* Ecrit la valeur Run avec le chemin courant de l'exe, entre guillemets. */
static void autostart_write(void)
{
    wchar_t exe[MAX_PATH];
    wchar_t cmd[MAX_PATH + 3];
    HKEY key;

    if (!exe_path(exe, MAX_PATH)) return;
    if (rt_run_command(cmd, sizeof(cmd) / sizeof(cmd[0]), exe) != 0) return;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &key, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, VALUE_RUN, 0, REG_SZ, (const BYTE *)cmd,
                   (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static BOOL autostart_enabled(void)
{
    HKEY key;
    LONG r;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return FALSE;
    r = RegQueryValueExW(key, VALUE_RUN, NULL, NULL, NULL, NULL);
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

static void autostart_set(BOOL on)
{
    HKEY key;

    if (on) {
        autostart_write();
        return;
    }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return;
    RegDeleteValueW(key, VALUE_RUN);
    RegCloseKey(key);
}

/* Premier lancement (cle absente) : cree la cle, niveau Moyen, demarrage auto actif. */
static void settings_first_run(void)
{
    HKEY key;
    DWORD disposition = 0;

    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY_SETTINGS, 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &key, &disposition) != ERROR_SUCCESS)
        return;
    RegCloseKey(key);
    if (disposition == REG_CREATED_NEW_KEY) {
        settings_save_level(DEFAULT_LEVEL);
        autostart_set(TRUE);
    }
}

/* ---- Application du niveau ---- */

static void apply_level(void)
{
    /* Envoi systematique, comme QuantumENGINE : le dongle peut annoncer
       le bon niveau alors que le casque ne l'applique pas. */
    if (!g_dongle) return;
    dongle_set_sidetone(g_dongle, g_level);
}

static void tray_update(void);
static void tray_balloon(const wchar_t *title, const wchar_t *text, DWORD info_flags);

/* ---- Batterie ---- */

/* Retient un niveau lu (invalide = inconnu) et affiche l'alerte de batterie faible une fois. */
static void battery_apply(int raw)
{
    wchar_t text[64];

    g_battery = rt_battery_valid(raw) ? raw : -1;
    tray_update();
    if (rt_battery_alert(raw, &g_battery_armed)) {
        StringCchPrintfW(text, ARRAYSIZE(text), L"Batterie faible : %d %%", raw);
        tray_balloon(APP_TITLE, text, NIIF_WARNING);
    }
}

/* Lit le niveau aupres du dongle (casque connecte seulement). */
static void battery_refresh(void)
{
    unsigned char value = 0;

    if (g_dongle && g_state == ST_HEADSET_ON
        && dongle_get(g_dongle, RT_MSG_BATTERY_GET, &value) == 0)
        battery_apply((int)value);
    else
        battery_apply(-1);
}

/* Ferme puis rouvre le dongle et relit l'etat du casque. */
static void rescan(void)
{
    MSG m;
    unsigned char wireless = 0;
    BOOL present = FALSE;

    KillTimer(g_hwnd, TIMER_APPLY);
    dongle_close(g_dongle);
    g_dongle = NULL;
    g_battery = -1;
    /* Messages restes en file d'une session fermee : ils ne doivent pas atteindre la suivante. */
    while (PeekMessageW(&m, g_hwnd, WM_DONGLE, WM_DONGLE, PM_REMOVE)) {}

    g_dongle = dongle_open(g_hwnd, WM_DONGLE, &present);
    if (!g_dongle) {
        g_state = ST_NO_DONGLE;
        /* Dongle present mais muet (reveil, rafale de branchement) : nouvelle tentative bornee. */
        if (present && g_retries < MAX_RETRIES) {
            g_retries++;
            SetTimer(g_hwnd, TIMER_RESCAN, DELAY_RETRY_MS, NULL);
        }
    } else if (dongle_get(g_dongle, RT_MSG_WIRELESS_GET, &wireless) == 0 && wireless != 0) {
        g_state = ST_HEADSET_ON;
        SetTimer(g_hwnd, TIMER_APPLY, DELAY_APPLY_MS, NULL);
    } else {
        g_state = ST_HEADSET_OFF;
    }
    tray_update();
}

/* ---- Icone de notification ---- */

/* Icone adaptee au theme de la barre des taches (sombre par defaut). */
static int tray_icon_id(void)
{
    DWORD light = 0, size = (DWORD)sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) != ERROR_SUCCESS)
        light = 0;
    return light ? ICON_TRAY_LIGHT : ICON_TRAY_DARK;
}

/* Infobulle : "DriverJBL-Q Custom . <Niveau> . <etat>[ . NN %]". */
static void tray_fill(NOTIFYICONDATAW *nid)
{
    ZeroMemory(nid, sizeof(*nid));
    nid->cbSize = (DWORD)sizeof(*nid);
    nid->hWnd = g_hwnd;
    nid->uID = TRAY_UID;
    nid->uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid->uCallbackMessage = WM_TRAY;
    nid->hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(tray_icon_id()), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if (g_battery >= 0)
        StringCchPrintfW(nid->szTip, ARRAYSIZE(nid->szTip),
                         L"DriverJBL-Q Custom \u00b7 %ls \u00b7 %ls \u00b7 %d %%",
                         LEVEL_NAMES[g_level], STATE_NAMES[g_state], g_battery);
    else
        StringCchPrintfW(nid->szTip, ARRAYSIZE(nid->szTip), L"DriverJBL-Q Custom \u00b7 %ls \u00b7 %ls",
                         LEVEL_NAMES[g_level], STATE_NAMES[g_state]);
}

static void tray_add(void)
{
    NOTIFYICONDATAW nid;
    tray_fill(&nid);
    Shell_NotifyIconW(NIM_ADD, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

static void tray_update(void)
{
    NOTIFYICONDATAW nid;
    tray_fill(&nid);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

static void tray_remove(void)
{
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = (DWORD)sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_UID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

/* Bulle de notification ; info_flags = NIIF_INFO ou NIIF_WARNING. */
static void tray_balloon(const wchar_t *title, const wchar_t *text, DWORD info_flags)
{
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = (DWORD)sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_UID;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = info_flags;
    StringCchCopyW(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle), title);
    StringCchCopyW(nid.szInfo, ARRAYSIZE(nid.szInfo), text);   /* tronque si trop long */
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* ---- Mise a jour sur demande ---- */

static int update_box(const wchar_t *text, UINT type)
{
    return MessageBoxW(g_hwnd, text, APP_TITLE, type | MB_SETFOREGROUND | MB_TOPMOST);
}

/* Fil de verification : ne touche a rien de l'interface, poste seulement son resultat. */
static DWORD WINAPI check_thread(LPVOID param)
{
    UpdateInfo *info = (UpdateInfo *)param;
    int r = update_check(APP_VERSION, info);

    if (!PostMessageW(g_hwnd, WM_UPDATE_CHECKED, (WPARAM)(INT_PTR)r, (LPARAM)info))
        HeapFree(GetProcessHeap(), 0, info);
    return 0;
}

/* Fil d'installation : remplace l'exe en cours puis poste le resultat. */
static DWORD WINAPI install_thread(LPVOID param)
{
    UpdateInfo *info = (UpdateInfo *)param;
    wchar_t exe[MAX_PATH];
    int r = UPD_ERR_FILE;

    if (exe_path(exe, MAX_PATH)) r = update_install(info->url, exe);
    HeapFree(GetProcessHeap(), 0, info);
    PostMessageW(g_hwnd, WM_UPDATE_DONE, (WPARAM)(INT_PTR)r, 0);
    return 0;
}

static void update_start(void)
{
    UpdateInfo *info;
    HANDLE thread;

    if (g_update_busy) return;   /* clic pendant une verification ou une installation */
    info = (UpdateInfo *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(UpdateInfo));
    if (!info) return;
    g_update_busy = TRUE;
    thread = CreateThread(NULL, 0, check_thread, info, 0, NULL);
    if (!thread) {
        HeapFree(GetProcessHeap(), 0, info);
        g_update_busy = FALSE;
        update_box(MSG_CHECK_FAILED L".", MB_ICONWARNING);
        return;
    }
    CloseHandle(thread);
}

static void update_failed(void)
{
    g_update_busy = FALSE;
    update_box(L"La mise \u00e0 jour a \u00e9chou\u00e9. L'ancienne version reste en place.", MB_ICONWARNING);
}

/* Resultat de la verification : message, puis installation si l'utilisateur accepte. */
static void update_checked(int r, UpdateInfo *info)
{
    wchar_t text[160];

    if (r != UPD_OK) {
        if (info->detail != 0 && info->http)
            StringCchPrintfW(text, ARRAYSIZE(text), MSG_CHECK_FAILED L" (HTTP %lu).", info->detail);
        else if (info->detail != 0)
            StringCchPrintfW(text, ARRAYSIZE(text), MSG_CHECK_FAILED L" (erreur %lu).", info->detail);
        else
            StringCchCopyW(text, ARRAYSIZE(text), MSG_CHECK_FAILED L".");
        HeapFree(GetProcessHeap(), 0, info);
        g_update_busy = FALSE;
        update_box(text, MB_ICONWARNING);
        return;
    }
    if (!info->newer) {
        HeapFree(GetProcessHeap(), 0, info);
        g_update_busy = FALSE;
        StringCchPrintfW(text, ARRAYSIZE(text), L"Vous avez la derni\u00e8re version (%hs).", APP_VERSION);
        update_box(text, MB_ICONINFORMATION);
        return;
    }
    StringCchPrintfW(text, ARRAYSIZE(text), L"La version %hs est disponible. L'installer maintenant ?",
                     info->tag);
    if (update_box(text, MB_YESNO | MB_ICONQUESTION) != IDYES) {
        HeapFree(GetProcessHeap(), 0, info);
        g_update_busy = FALSE;
        return;
    }
    g_install_thread = CreateThread(NULL, 0, install_thread, info, 0, NULL);   /* info lui revient */
    if (!g_install_thread) {
        HeapFree(GetProcessHeap(), 0, info);
        update_failed();
    }
}

/* Installation terminee : on relance la nouvelle version et on s'efface. */
static void update_done(int r)
{
    wchar_t exe[MAX_PATH];

    if (g_install_thread) {
        CloseHandle(g_install_thread);
        g_install_thread = NULL;
    }
    if (r != UPD_OK) {
        update_failed();
        return;
    }
    if (exe_path(exe, MAX_PATH)) {
        /* Le mutex est libere d'abord : la nouvelle instance n'a rien a reprendre. */
        CloseHandle(g_mutex);
        g_mutex = NULL;
        if ((INT_PTR)ShellExecuteW(NULL, L"open", exe, NULL, NULL, SW_SHOWNORMAL) > 32) {
            DestroyWindow(g_hwnd);
            return;
        }
        g_mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);   /* relance impossible : on reste */
    }
    g_update_busy = FALSE;
    update_box(L"La mise \u00e0 jour est install\u00e9e. Elle prendra effet au prochain d\u00e9marrage.",
               MB_ICONINFORMATION);
}

/* ---- Lignes dessinees du menu : jauge de batterie et curseur des niveaux ---- */

/* Police et mesures des menus a la resolution de l'ecran. */
typedef struct {
    HFONT font;
    int dpi, h, check_w, left;
} MenuMetrics;

/* Geometrie du curseur a l'ecran, relevee menu ouvert, pour interpreter clics et glissements. */
static RECT g_slider_screen;
static int  g_slider_x0, g_slider_step;
static BOOL g_slider_valid;

static BOOL menu_metrics(HDC dc, MenuMetrics *m)
{
    NONCLIENTMETRICSW ncm;
    TEXTMETRICW tm;
    HFONT old;
    UINT dpi = GetDpiForWindow(g_hwnd);

    if (dpi == 0) dpi = 96;
    ZeroMemory(m, sizeof(*m));
    ZeroMemory(&ncm, sizeof(ncm));
    ncm.cbSize = (UINT)sizeof(ncm);
    if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0, dpi)) return FALSE;
    m->font = CreateFontIndirectW(&ncm.lfMenuFont);
    if (!m->font) return FALSE;
    old = (HFONT)SelectObject(dc, m->font);
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    m->dpi = (int)dpi;
    m->h = tm.tmHeight;
    m->check_w = GetSystemMetricsForDpi(SM_CXMENUCHECK, dpi);
    /* Aligne sur le texte des autres lignes (recale d'apres une capture a 100 %). */
    m->left = 2 * m->check_w - MulDiv(11, m->dpi, 96);
    if (m->left < 0) m->left = 0;
    return TRUE;
}

static int text_width(HDC dc, HFONT font, const wchar_t *text)
{
    SIZE size;
    HFONT old = (HFONT)SelectObject(dc, font);

    size.cx = 0;
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);
    SelectObject(dc, old);
    return size.cx;
}

/* Fond repeint a chaque dessin : un texte redessine par-dessus lui-meme s'epaissirait.
   Un menu qui contient des lignes dessinees est rendu en style classique, sur COLOR_MENU.
   La surbrillance au survol (ODS_SELECTED) n'est pas dessinee. */
static void menu_background(HDC dc, const RECT *rc)
{
    FillRect(dc, rc, GetSysColorBrush(COLOR_MENU));
}

/* Disque plein centre en (x, y). */
static void draw_dot(HDC dc, int x, int y, int r, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    HGDIOBJ old_brush, old_pen;

    if (!brush) return;
    old_brush = SelectObject(dc, brush);
    old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, x - r, y - r, x + r + 1, y + r + 1);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(brush);
}

/* Jauge : "Casque connecte", barre, pourcentage. */
typedef struct { int text_w, bar_w, bar_h, pct_w, width, height; } GaugeBox;

static void gauge_box(HDC dc, const MenuMetrics *m, GaugeBox *g)
{
    g->text_w = text_width(dc, m->font, STATE_NAMES[ST_HEADSET_ON]);
    g->pct_w = text_width(dc, m->font, L"100 %");
    g->bar_w = 5 * m->h;
    g->bar_h = m->h / 2 > 4 ? m->h / 2 : 4;
    g->width = m->left + g->text_w + m->h + g->bar_w + m->h / 2 + g->pct_w + m->h;
    g->height = m->h + MulDiv(8, m->dpi, 96);
}

/* Curseur : un cran par niveau, libelle centre sous chaque cran. Positions relatives a la ligne. */
typedef struct { int label_w, step, first, pad, width, height; } SliderBox;

static void slider_box(HDC dc, const MenuMetrics *m, SliderBox *b)
{
    int i, w;

    b->label_w = 0;
    for (i = 0; i <= RT_LEVEL_MAX; i++) {
        w = text_width(dc, m->font, LEVEL_NAMES[i]);
        if (w > b->label_w) b->label_w = w;
    }
    b->step = b->label_w + m->h;
    b->first = m->left + b->label_w / 2;
    b->pad = MulDiv(4, m->dpi, 96);
    b->width = m->left + RT_LEVEL_MAX * b->step + b->label_w + m->h;
    b->height = 2 * m->h + 3 * b->pad;
}

static void owner_measure(MEASUREITEMSTRUCT *mi)
{
    HDC dc = GetDC(g_hwnd);
    MenuMetrics m;
    GaugeBox g;
    SliderBox b;
    int width, height;

    if (!dc) return;
    if (menu_metrics(dc, &m)) {
        if (mi->itemID == IDM_GAUGE) {
            gauge_box(dc, &m, &g);
            width = g.width;
            height = g.height;
        } else {
            slider_box(dc, &m, &b);
            width = b.width;
            height = b.height;
        }
        /* Windows ajoute lui-meme la largeur d'une coche. */
        mi->itemWidth = (UINT)(width > m.check_w ? width - m.check_w : width);
        mi->itemHeight = (UINT)height;
        DeleteObject(m.font);
    }
    ReleaseDC(g_hwnd, dc);
}

static void gauge_draw(const DRAWITEMSTRUCT *di, const MenuMetrics *m)
{
    HDC dc = di->hDC;
    int level = (int)di->itemData;   /* niveau fige a l'ouverture du menu */
    int tone = rt_gauge_tone(level);
    GaugeBox g;
    HBRUSH brush;
    RECT text, bar, fill;
    wchar_t pct[16];
    int top;

    gauge_box(dc, m, &g);
    SetTextColor(dc, GetSysColor(COLOR_MENUTEXT));
    text = di->rcItem;
    text.left += m->left;
    DrawTextW(dc, STATE_NAMES[ST_HEADSET_ON], -1, &text, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);

    top = (di->rcItem.top + di->rcItem.bottom - g.bar_h) / 2;
    SetRect(&bar, text.left + g.text_w + m->h, top, text.left + g.text_w + m->h + g.bar_w, top + g.bar_h);
    FrameRect(dc, &bar, GetSysColorBrush(COLOR_GRAYTEXT));
    fill = bar;
    InflateRect(&fill, -2, -2);
    fill.right = fill.left + rt_gauge_fill(level, fill.right - fill.left);
    if (fill.right > fill.left && fill.bottom > fill.top) {
        brush = CreateSolidBrush(tone == RT_TONE_LOW ? GAUGE_RED
                                 : tone == RT_TONE_WARN ? GAUGE_ORANGE : GAUGE_GREEN);
        if (brush) {
            FillRect(dc, &fill, brush);
            DeleteObject(brush);
        }
    }

    StringCchPrintfW(pct, ARRAYSIZE(pct), L"%d %%", level);
    text.left = bar.right + m->h / 2;
    DrawTextW(dc, pct, -1, &text, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
}

static void slider_draw(const DRAWITEMSTRUCT *di, const MenuMetrics *m)
{
    HDC dc = di->hDC;
    int level = (int)di->itemData;   /* niveau fige a l'ouverture du menu */
    SliderBox b;
    RECT line, label;
    int i, x, y, x0, label_top;

    slider_box(dc, m, &b);
    x0 = di->rcItem.left + b.first;
    y = di->rcItem.top + b.pad + m->h / 2;
    label_top = di->rcItem.top + 2 * b.pad + m->h;

    SetRect(&line, x0, y - 1, x0 + RT_LEVEL_MAX * b.step, y + 1);
    FillRect(dc, &line, GetSysColorBrush(COLOR_GRAYTEXT));
    for (i = 0; i <= RT_LEVEL_MAX; i++) {
        x = x0 + i * b.step;
        if (i == level)
            draw_dot(dc, x, y, m->h / 3 > 4 ? m->h / 3 : 4, GetSysColor(COLOR_MENUTEXT));
        else
            draw_dot(dc, x, y, m->h / 6 > 2 ? m->h / 6 : 2, GetSysColor(COLOR_GRAYTEXT));
        /* Niveau actif dans la couleur du texte, les autres en gris (meme graisse : rien ne bouge). */
        SetTextColor(dc, GetSysColor(i == level ? COLOR_MENUTEXT : COLOR_GRAYTEXT));
        SetRect(&label, x - b.step / 2, label_top, x + b.step / 2, label_top + m->h);
        DrawTextW(dc, LEVEL_NAMES[i], -1, &label, DT_SINGLELINE | DT_TOP | DT_CENTER | DT_NOPREFIX);
    }

}

static void owner_draw(const DRAWITEMSTRUCT *di)
{
    HDC dc = di->hDC;
    MenuMetrics m;
    HFONT old;
    int saved;

    if (!menu_metrics(dc, &m)) return;
    saved = SaveDC(dc);
    menu_background(dc, &di->rcItem);
    old = (HFONT)SelectObject(dc, m.font);
    SetBkMode(dc, TRANSPARENT);
    if (di->itemID == IDM_GAUGE) gauge_draw(di, &m);
    else slider_draw(di, &m);
    SelectObject(dc, old);
    RestoreDC(dc, saved);
    DeleteObject(m.font);
}

/* Position de la ligne du curseur a l'ecran, menu ouvert, pour retrouver le cran vise. */
static BOOL slider_locate(HMENU menu)
{
    int i, count = GetMenuItemCount(menu);
    MenuMetrics m;
    SliderBox b;
    RECT rc;
    HDC dc;

    g_slider_valid = FALSE;
    for (i = 0; i < count; i++)
        if (GetMenuItemID(menu, i) == IDM_SLIDER) break;
    if (i >= count || !GetMenuItemRect(NULL, menu, (UINT)i, &rc)) return FALSE;
    dc = GetDC(g_hwnd);
    if (!dc) return FALSE;
    if (menu_metrics(dc, &m)) {
        slider_box(dc, &m, &b);
        g_slider_screen = rc;
        g_slider_x0 = rc.left + b.first;
        g_slider_step = b.step;
        g_slider_valid = TRUE;
        DeleteObject(m.font);
    }
    ReleaseDC(g_hwnd, dc);
    return g_slider_valid;
}

/* ---- Menu ---- */

/* Choisit un niveau de retour de la voix : enregistre, affiche, envoie si le casque est connecte. */
static void level_set(int level)
{
    if (!rt_level_valid(level)) return;
    g_level = level;
    settings_save_level(g_level);
    tray_update();
    if (g_state == ST_HEADSET_ON) apply_level();
}

/* Reglage du curseur pendant que le menu est ouvert. */
static HMENU g_menu;          /* menu ouvert, NULL sinon */
static HHOOK g_menu_hook;     /* filtre des messages du menu, le temps de son ouverture */
static BOOL  g_slider_hot;    /* ligne du curseur en surbrillance */
static BOOL  g_slider_drag;   /* glissement en cours */

/* Fenetre du menu ouvert : la fenetre de menu (#32768) de ce fil qui affiche g_menu. */
static BOOL CALLBACK find_menu_window(HWND wnd, LPARAM out)
{
    wchar_t cls[16];

    if (GetClassNameW(wnd, cls, (int)ARRAYSIZE(cls)) && lstrcmpW(cls, L"#32768") == 0
        && (HMENU)SendMessageW(wnd, MN_GETHMENU, 0, 0) == g_menu) {
        *(HWND *)out = wnd;
        return FALSE;
    }
    return TRUE;
}

/* Applique un niveau sans fermer le menu, puis redessine la seule ligne du curseur
   (slider_locate doit avoir reussi). */
static void slider_set(int level)
{
    MENUITEMINFOW mii;
    RECT rc;
    HWND menu_wnd = NULL;

    if (level == g_level) return;
    level_set(level);
    ZeroMemory(&mii, sizeof(mii));
    mii.cbSize = (UINT)sizeof(mii);
    mii.fMask = MIIM_DATA;
    mii.dwItemData = (ULONG_PTR)(UINT)level;
    SetMenuItemInfoW(g_menu, IDM_SLIDER, FALSE, &mii);

    /* Fenetre du menu retrouvee par son menu, meme si quelque chose la recouvre. */
    EnumThreadWindows(GetCurrentThreadId(), find_menu_window, (LPARAM)&menu_wnd);
    if (!menu_wnd) return;
    rc = g_slider_screen;
    MapWindowPoints(NULL, menu_wnd, (LPPOINT)&rc, 2);
    InvalidateRect(menu_wnd, &rc, FALSE);
    UpdateWindow(menu_wnd);
}

/* Filtre des messages du menu ouvert : les clics, glissements et fleches qui visent la ligne
   du curseur sont traites ici et consommes, Windows ne ferme donc pas le menu. */
static LRESULT CALLBACK menu_filter(int code, WPARAM wp, LPARAM lp)
{
    const MSG *m = (const MSG *)lp;

    if (code == MSGF_MENU && m && g_menu) {
        switch (m->message) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:     /* menu ouvert avec TPM_RIGHTBUTTON : le clic droit choisit aussi */
        case WM_RBUTTONDBLCLK:
            if (slider_locate(g_menu) && PtInRect(&g_slider_screen, m->pt)) {
                g_slider_drag = TRUE;
                slider_set(rt_slider_pick(m->pt.x, g_slider_x0, g_slider_step, RT_LEVEL_MAX + 1));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            if (g_slider_drag) {
                if (m->wParam & (MK_LBUTTON | MK_RBUTTON))
                    slider_set(rt_slider_pick(m->pt.x, g_slider_x0, g_slider_step, RT_LEVEL_MAX + 1));
                else
                    g_slider_drag = FALSE;
                return TRUE;
            }
            break;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (g_slider_drag || (slider_locate(g_menu) && PtInRect(&g_slider_screen, m->pt))) {
                g_slider_drag = FALSE;
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (g_slider_hot && (m->wParam == VK_LEFT || m->wParam == VK_RIGHT)) {
                if (slider_locate(g_menu))
                    slider_set(rt_slider_step(g_level, m->wParam == VK_LEFT ? -1 : 1, RT_LEVEL_MAX + 1));
                return TRUE;
            }
            break;
        default:
            break;
        }
    }
    return CallNextHookEx(g_menu_hook, code, wp, lp);
}

static void menu_show(HWND hwnd)
{
    HMENU menu;
    POINT pt;
    UINT cmd;

    if (g_menu) return;   /* menu deja ouvert (clic sur l'icone pendant son affichage) */
    if (g_state == ST_HEADSET_ON) battery_refresh();
    menu = CreatePopupMenu();
    if (!menu) return;
    /* Casque connecte et niveau connu : ligne dessinee avec la jauge (niveau fige dans l'element).
       Les lignes gardent leur place quel que soit l'etat. */
    if (g_state == ST_HEADSET_ON && g_battery >= 0)
        AppendMenuW(menu, MF_OWNERDRAW | MF_DISABLED, IDM_GAUGE, (LPCWSTR)(ULONG_PTR)(UINT)g_battery);
    else
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, STATE_NAMES[g_state]);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"Retour de la voix");
    AppendMenuW(menu, MF_OWNERDRAW, IDM_SLIDER, (LPCWSTR)(ULONG_PTR)(UINT)g_level);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_SPATIAL, L"Param\u00e8tres son de Windows\u2026");
    AppendMenuW(menu, MF_STRING, IDM_UPDATE, L"Rechercher une mise \u00e0 jour");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (autostart_enabled() ? MF_CHECKED : MF_UNCHECKED),
                IDM_AUTOSTART, L"Lancer au d\u00e9marrage de Windows");
    AppendMenuW(menu, MF_STRING, IDM_QUIT, L"Quitter");

    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    g_menu = menu;
    g_slider_valid = FALSE;
    g_slider_hot = FALSE;
    g_slider_drag = FALSE;
    g_menu_hook = SetWindowsHookExW(WH_MSGFILTER, menu_filter, NULL, GetCurrentThreadId());
    cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    if (g_menu_hook) UnhookWindowsHookEx(g_menu_hook);
    g_menu_hook = NULL;
    g_menu = NULL;
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);

    /* Entree sur la ligne du curseur (IDM_SLIDER) : le menu se ferme, le niveau reste le meme. */
    if (cmd == IDM_SPATIAL) {
        ShellExecuteW(NULL, L"open", L"ms-settings:sound", NULL, NULL, SW_SHOWNORMAL);
    } else if (cmd == IDM_UPDATE) {
        update_start();
    } else if (cmd == IDM_AUTOSTART) {
        autostart_set(!autostart_enabled());
    } else if (cmd == IDM_QUIT) {
        DestroyWindow(hwnd);
    }
}

/* ---- Fenetre cachee ---- */

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_TRAY) {
        if (lp == WM_LBUTTONUP || lp == WM_RBUTTONUP) menu_show(hwnd);
        return 0;
    }
    if (msg == g_msg_taskbar_created && g_msg_taskbar_created != 0) {
        tray_add();   /* l'explorateur a redemarre : on remet l'icone */
        return 0;
    }
    if (msg == WM_SETTINGCHANGE && lp && lstrcmpW((LPCWSTR)lp, L"ImmersiveColorSet") == 0) {
        tray_update();   /* theme clair/sombre change : on change d'icone */
        return 0;
    }
    if (msg == WM_DONGLE) {
        if (!g_dongle) return 0;
        if (wp == 1) {
            g_retries = 0;   /* casque annonce : l'ecoute fonctionne */
            g_state = ST_HEADSET_ON;
            SetTimer(hwnd, TIMER_APPLY, DELAY_APPLY_MS, NULL);
            tray_update();
        } else if (wp == 0) {
            g_state = ST_HEADSET_OFF;
            g_battery = -1;
            tray_update();
        } else if (wp == 2) {
            /* Plus aucune collection n'ecoute : nouvelle recherche, bornee par le meme compteur. */
            if (g_retries < MAX_RETRIES) {
                g_retries++;
                SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
            }
        } else if (wp == 3 && g_state == ST_HEADSET_ON) {
            if (lp >= 0) battery_apply((int)lp);   /* niveau porte par la notification */
            else battery_refresh();
        }
        return 0;
    }
    if (msg == WM_MENUSELECT) {
        /* Surbrillance suivie pour les fleches gauche et droite du curseur. */
        g_slider_hot = LOWORD(wp) == IDM_SLIDER && HIWORD(wp) != 0xFFFF && lp != 0;
        return 0;
    }
    if (msg == WM_MEASUREITEM) {
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        if (mi && mi->CtlType == ODT_MENU && (mi->itemID == IDM_GAUGE || mi->itemID == IDM_SLIDER)) {
            owner_measure(mi);
            return TRUE;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_DRAWITEM) {
        const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp;
        if (di && di->CtlType == ODT_MENU && (di->itemID == IDM_GAUGE || di->itemID == IDM_SLIDER)) {
            owner_draw(di);
            return TRUE;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_UPDATE_CHECKED) {
        update_checked((int)(INT_PTR)wp, (UpdateInfo *)lp);
        return 0;
    }
    if (msg == WM_UPDATE_DONE) {
        update_done((int)(INT_PTR)wp);
        return 0;
    }
    if (msg == WM_TIMER) {
        if (wp == TIMER_APPLY) {
            KillTimer(hwnd, TIMER_APPLY);
            if (g_state == ST_HEADSET_ON) {
                apply_level();
                battery_refresh();
            }
        } else if (wp == TIMER_RESCAN) {
            KillTimer(hwnd, TIMER_RESCAN);
            rescan();
        }
        return 0;
    }
    if (msg == WM_DEVICECHANGE) {
        if (wp == DBT_DEVICEARRIVAL || wp == DBT_DEVICEREMOVECOMPLETE) {
            const DEV_BROADCAST_DEVICEINTERFACE_W *di = (const DEV_BROADCAST_DEVICEINTERFACE_W *)lp;
            if (di && di->dbcc_devicetype == DBT_DEVTYP_DEVICEINTERFACE
                && rt_path_is_dongle(di->dbcc_name)) {
                g_retries = 0;
                SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
            }
        }
        return TRUE;
    }
    if (msg == WM_POWERBROADCAST) {
        if (wp == PBT_APMRESUMEAUTOMATIC) {
            g_retries = 0;
            SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
        }
        return TRUE;
    }
    if (msg == WM_DESTROY) {
        /* Une installation en cours ne doit pas etre coupee entre ses deux renommages. */
        if (g_install_thread) {
            WaitForSingleObject(g_install_thread, INSTALL_WAIT_MS);
            CloseHandle(g_install_thread);
            g_install_thread = NULL;
        }
        KillTimer(hwnd, TIMER_APPLY);
        KillTimer(hwnd, TIMER_RESCAN);
        if (g_devnotify) UnregisterDeviceNotification(g_devnotify);
        g_devnotify = NULL;
        dongle_close(g_dongle);
        g_dongle = NULL;
        tray_remove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---- Installation dans le dossier utilisateur et instance unique ---- */

static BOOL install_target(wchar_t *path, DWORD cap)
{
    DWORD n = ExpandEnvironmentStringsW(INSTALL_TARGET, path, cap);
    return n != 0 && n <= cap && path[0] != L'%';
}

/* Ferme une instance deja lancee (une v1.0.x comprise) et attend la fin de son processus,
 * CLOSE_WAIT_MS au plus. image (peut etre NULL) recoit le chemin de son exe, vide si inconnu. */
static void close_running_instance(wchar_t *image, DWORD cap)
{
    HWND other;
    HANDLE process;
    DWORD pid = 0, size = cap;

    if (image && cap) image[0] = L'\0';
    other = FindWindowW(WND_CLASS, NULL);
    if (!other) return;
    GetWindowThreadProcessId(other, &pid);
    process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    else if (image && cap && !QueryFullProcessImageNameW(process, 0, image, &size))
        image[0] = L'\0';
    PostMessageW(other, WM_CLOSE, 0, 0);
    if (process) {
        WaitForSingleObject(process, CLOSE_WAIT_MS);
        CloseHandle(process);
    }
}

/* Cree un dossier et son parent (deja presents : sans effet). */
static void make_dirs(const wchar_t *file)
{
    wchar_t dir[MAX_PATH];
    wchar_t *slash;

    if (FAILED(StringCchCopyW(dir, ARRAYSIZE(dir), file))) return;
    slash = wcsrchr(dir, L'\\');
    if (!slash) return;
    *slash = L'\0';                       /* ...\Programs\DriverJBL-Q Custom */
    slash = wcsrchr(dir, L'\\');
    if (slash) {
        *slash = L'\0';                   /* ...\Programs */
        CreateDirectoryW(dir, NULL);
        *slash = L'\\';
    }
    CreateDirectoryW(dir, NULL);
}

/* Si l'exe ne tourne pas depuis le dossier utilisateur : s'y copie, lance la copie et renvoie
 * TRUE (l'appelant quitte). En cas d'echec, continue depuis l'emplacement courant. La copie
 * n'est lancee qu'apres une copie reussie : pas de relance en boucle possible. */
static BOOL self_install(const wchar_t *exe)
{
    wchar_t target[MAX_PATH], previous[MAX_PATH], stream[MAX_PATH + 32], params[MAX_PATH + 16];
    const wchar_t *old;

    if (!install_target(target, MAX_PATH)) {
        g_install_failed = TRUE;
        return FALSE;
    }
    if (lstrcmpiW(exe, target) == 0) return FALSE;

    close_running_instance(previous, MAX_PATH);
    make_dirs(target);
    if (!CopyFileW(exe, target, FALSE)) {
        g_install_failed = TRUE;
        return FALSE;
    }
    SetFileAttributesW(target, FILE_ATTRIBUTE_NORMAL);   /* une copie en lecture seule bloquerait les mises a jour */
    /* La copie garde la marque "telechargee d'Internet" : on la retire pour eviter
       une seconde alerte SmartScreen sur l'exe installe. */
    if (SUCCEEDED(StringCchPrintfW(stream, ARRAYSIZE(stream), L"%ls:Zone.Identifier", target)))
        DeleteFileW(stream);

    /* Fichier devenu inutile : l'ancienne instance fermee (Program Files...), sinon celui-ci. */
    old = (previous[0] && lstrcmpiW(previous, exe) != 0 && lstrcmpiW(previous, target) != 0)
        ? previous : exe;
    if (FAILED(StringCchPrintfW(params, ARRAYSIZE(params), L"/installed \"%ls\"", old)))
        return FALSE;
    return (INT_PTR)ShellExecuteW(NULL, L"open", target, params, NULL, SW_SHOWNORMAL) > 32;
}

/* Une seule instance : une instance deja lancee est fermee et remplacee. */
static BOOL single_instance(void)
{
    g_mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
    if (g_mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(g_mutex);
        close_running_instance(NULL, 0);
        g_mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
        if (g_mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(g_mutex);
            g_mutex = NULL;
            return FALSE;
        }
    }
    return TRUE;
}

/* Bulle apres une installation : lancement avec /installed "<ancien fichier>". */
static void installed_notice(void)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    wchar_t text[256];

    if (!argv) return;
    if (argc >= 3 && lstrcmpiW(argv[1], L"/installed") == 0) {
        StringCchPrintfW(text, ARRAYSIZE(text),   /* tronque si le chemin est tres long */
                         L"Install\u00e9 dans votre dossier utilisateur. "
                         L"Vous pouvez supprimer l'ancien fichier : %ls", argv[2]);
        tray_balloon(APP_TITLE, text, NIIF_INFO);
    }
    LocalFree(argv);
}

/* Bulle si la copie dans le dossier utilisateur a echoue. */
static void install_failed_notice(void)
{
    wchar_t exe[MAX_PATH], text[256];

    if (!g_install_failed || !exe_path(exe, MAX_PATH)) return;
    StringCchPrintfW(text, ARRAYSIZE(text),
                     L"Installation impossible dans votre dossier utilisateur. "
                     L"L'application fonctionne depuis : %ls", exe);
    tray_balloon(APP_TITLE, text, NIIF_WARNING);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    WNDCLASSEXW wc;
    wchar_t exe[MAX_PATH];
    MSG msg;

    (void)prev; (void)cmdline; (void)show;
    g_inst = inst;

    if (exe_path(exe, MAX_PATH)) {
        update_cleanup(exe);               /* .old laisse par la derniere mise a jour */
        if (self_install(exe)) return 0;   /* la copie installee prend le relais */
    }
    if (!single_instance()) return 0;

    settings_first_run();
    g_level = settings_load_level();
    if (autostart_enabled()) autostart_write();   /* exe deplace depuis l'activation */

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = (UINT)sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.lpszClassName = WND_CLASS;
    if (!RegisterClassExW(&wc)) return 1;

    /* Fenetre ordinaire, jamais affichee (HWND_MESSAGE ne recoit pas TaskbarCreated). */
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, APP_TITLE, WS_OVERLAPPED,
                             0, 0, 0, 0, NULL, NULL, inst, NULL);
    if (!g_hwnd) return 1;

    tray_add();
    installed_notice();
    install_failed_notice();

    {
        DEV_BROADCAST_DEVICEINTERFACE_W filter;
        ZeroMemory(&filter, sizeof(filter));
        filter.dbcc_size = (DWORD)sizeof(filter);
        filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
        dongle_hid_guid(&filter.dbcc_classguid);
        g_devnotify = RegisterDeviceNotificationW(g_hwnd, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
    }
    rescan();

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
