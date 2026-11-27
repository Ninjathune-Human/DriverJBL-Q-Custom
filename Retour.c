/* Retour.c - appli residente de zone de notification : renvoie le niveau de sidetone
 * au dongle JBL Quantum 600. Cette etape : coquille sans HID (instance unique,
 * reglages, demarrage auto, icone et menu). Le HID arrive avec dongle.c. */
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

#include "proto.h"

/* ---- Constantes ---- */

#define WM_TRAY          (WM_APP + 1)   /* message de rappel de l'icone */
#define TRAY_UID         1
#define ICON_RES_ID      1
#define DEFAULT_LEVEL    2              /* Moyen */

enum { IDM_LEVEL0 = 100, IDM_LEVEL1, IDM_LEVEL2, IDM_LEVEL3, IDM_AUTOSTART, IDM_QUIT };

enum { ST_NO_DONGLE, ST_HEADSET_OFF, ST_HEADSET_ON };

#define KEY_SETTINGS     L"Software\\Retour"
#define KEY_RUN          L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define VALUE_LEVEL      L"Level"
#define VALUE_RUN        L"Retour"

/* Libelles (ASCII uniquement dans le source : caracteres accentues en \u). */
static const wchar_t *const LEVEL_NAMES[RT_LEVEL_MAX + 1] = {
    L"\u00c9teint", L"Bas", L"Moyen", L"Haut"
};
static const wchar_t *const STATE_NAMES[] = {
    L"Dongle absent", L"Casque \u00e9teint", L"Casque connect\u00e9"
};

/* ---- Etat global ---- */

static HINSTANCE g_inst;
static HWND      g_hwnd;
static UINT      g_msg_taskbar_created;
static int       g_level = DEFAULT_LEVEL;
static int       g_state = ST_NO_DONGLE;   /* pas de HID dans cette etape */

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

/* Ecrit la valeur Run avec le chemin courant de l'exe, entre guillemets. */
static void autostart_write(void)
{
    wchar_t exe[MAX_PATH];
    wchar_t cmd[MAX_PATH + 3];
    DWORD n;
    HKEY key;

    n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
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

/* Point d'appel : envoi du niveau au dongle (rempli avec le HID). */
static void apply_level(void)
{
}

/* ---- Icone de notification ---- */

static void tray_fill(NOTIFYICONDATAW *nid)
{
    ZeroMemory(nid, sizeof(*nid));
    nid->cbSize = (DWORD)sizeof(*nid);
    nid->hWnd = g_hwnd;
    nid->uID = TRAY_UID;
    nid->uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid->uCallbackMessage = WM_TRAY;
    nid->hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(ICON_RES_ID), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    StringCchPrintfW(nid->szTip, ARRAYSIZE(nid->szTip), L"Retour \u00b7 %ls \u00b7 %ls",
                     LEVEL_NAMES[g_level], STATE_NAMES[g_state]);
}

static void tray_add(void)
{
    NOTIFYICONDATAW nid;
    tray_fill(&nid);
    Shell_NotifyIconW(NIM_ADD, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

/* Met a jour l'infobulle : "Retour . <Niveau> . <etat>". */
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

/* ---- Menu ---- */

static void menu_show(HWND hwnd)
{
    HMENU menu = CreatePopupMenu();
    POINT pt;
    UINT cmd;
    int i;

    if (!menu) return;
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, STATE_NAMES[g_state]);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (i = 0; i <= RT_LEVEL_MAX; i++)
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(IDM_LEVEL0 + i), LEVEL_NAMES[i]);
    CheckMenuRadioItem(menu, IDM_LEVEL0, IDM_LEVEL3, (UINT)(IDM_LEVEL0 + g_level), MF_BYCOMMAND);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (autostart_enabled() ? MF_CHECKED : MF_UNCHECKED),
                IDM_AUTOSTART, L"Lancer au d\u00e9marrage de Windows");
    AppendMenuW(menu, MF_STRING, IDM_QUIT, L"Quitter");

    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (cmd >= IDM_LEVEL0 && cmd <= IDM_LEVEL3) {
        g_level = (int)cmd - IDM_LEVEL0;
        settings_save_level(g_level);
        tray_update();
        if (g_state == ST_HEADSET_ON) apply_level();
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
    if (msg == WM_DESTROY) {
        tray_remove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    WNDCLASSEXW wc;
    HANDLE mutex;
    MSG msg;

    (void)prev; (void)cmdline; (void)show;

    mutex = CreateMutexW(NULL, FALSE, L"Retour.Instance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    g_inst = inst;
    settings_first_run();
    g_level = settings_load_level();
    if (autostart_enabled()) autostart_write();   /* exe deplace depuis l'activation */

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = (UINT)sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"RetourWnd";
    if (!RegisterClassExW(&wc)) return 1;

    /* Fenetre ordinaire, jamais affichee (HWND_MESSAGE ne recoit pas TaskbarCreated). */
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Retour", WS_OVERLAPPED,
                             0, 0, 0, 0, NULL, NULL, inst, NULL);
    if (!g_hwnd) return 1;

    tray_add();

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
