/* update.c - verification et installation d'une nouvelle version depuis GitHub. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <strsafe.h>

#include "proto.h"
#include "update.h"

#define API_HOST    L"api.github.com"
#define API_PATH    L"/repos/ninjathune-human/DriverJBL-Q-Custom/releases/latest"
#define API_ACCEPT  L"Accept: application/vnd.github+json\r\n"
#define ASSET_NAME  "DriverJBL-Q-Custom.exe"
#define MAX_JSON    (256UL * 1024UL)
#define MAX_EXE     (4UL * 1024UL * 1024UL)
#define TIMEOUT_MS  10000

/* GET https://host:port/path ; en cas de succes, *body (termine par un NUL, a liberer avec
 * HeapFree) recoit au plus `limit` octets, en entier si Content-Length est annonce.
 * Echec reseau ou statut different de 200 : UPD_ERR_NET avec la cause dans *detail / *http.
 * Corps trop gros ou tronque : UPD_ERR_FORMAT. */
static int http_get(const wchar_t *host, INTERNET_PORT port, const wchar_t *path,
                    const wchar_t *headers, DWORD limit, char **body, DWORD *len,
                    unsigned long *detail, int *http)
{
    HINTERNET session = NULL, conn = NULL, req = NULL;
    char *buf = NULL;
    DWORD status = 0, expected = 0, got = 0, size;
    BOOL has_length;
    wchar_t agent[64];
    int r = UPD_ERR_NET;

    *body = NULL;
    *len = 0;
    *detail = 0;
    *http = 0;
    StringCchPrintfW(agent, ARRAYSIZE(agent), L"DriverJBL-Q-Custom/%hs", APP_VERSION);

    session = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL) goto failed;
    WinHttpSetTimeouts(session, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS, TIMEOUT_MS);
    conn = WinHttpConnect(session, host, port, 0);
    if (conn == NULL) goto failed;
    req = WinHttpOpenRequest(conn, L"GET", path, NULL, WINHTTP_NO_REFERER,
                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (req == NULL) goto failed;
    if (!WinHttpSendRequest(req, headers ? headers : WINHTTP_NO_ADDITIONAL_HEADERS,
                            headers ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
        goto failed;
    if (!WinHttpReceiveResponse(req, NULL)) goto failed;

    size = (DWORD)sizeof(status);
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
        goto failed;
    if (status != 200) {
        *detail = status;
        *http = 1;
        goto done;
    }

    size = (DWORD)sizeof(expected);
    has_length = WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                     WINHTTP_HEADER_NAME_BY_INDEX, &expected, &size,
                                     WINHTTP_NO_HEADER_INDEX);
    if (has_length && expected > limit) {
        r = UPD_ERR_FORMAT;
        goto done;
    }

    /* Un octet de plus que la limite : un corps trop long se voit, et le NUL a sa place. */
    buf = (char *)HeapAlloc(GetProcessHeap(), 0, limit + 1);
    if (buf == NULL) {
        r = UPD_ERR_FORMAT;
        goto done;
    }
    for (;;) {
        DWORD avail = 0, n = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) goto failed;
        if (avail == 0) break;
        if (avail > limit + 1 - got) avail = limit + 1 - got;
        if (!WinHttpReadData(req, buf + got, avail, &n)) goto failed;
        if (n == 0) break;
        got += n;
        if (got > limit) {
            r = UPD_ERR_FORMAT;
            goto done;
        }
    }
    if (has_length && got != expected) {   /* telechargement tronque */
        r = UPD_ERR_FORMAT;
        goto done;
    }
    buf[got] = '\0';
    *body = buf;
    *len = got;
    buf = NULL;
    r = UPD_OK;
    goto done;

failed:
    *detail = GetLastError();
    r = UPD_ERR_NET;
done:
    if (buf) HeapFree(GetProcessHeap(), 0, buf);
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    return r;
}

int update_check(const char *current, UpdateInfo *info)
{
    char *json = NULL;
    DWORD len = 0;
    int r;

    ZeroMemory(info, sizeof(*info));
    r = http_get(API_HOST, INTERNET_DEFAULT_HTTPS_PORT, API_PATH, API_ACCEPT, MAX_JSON,
                 &json, &len, &info->detail, &info->http);
    if (r != UPD_OK) return r;
    if (rt_json_string(json, "tag_name", info->tag, sizeof(info->tag)) != 0
        || rt_json_asset_url(json, ASSET_NAME, info->url, sizeof(info->url)) != 0)
        r = UPD_ERR_FORMAT;
    else
        info->newer = rt_version_cmp(info->tag, current) > 0;
    HeapFree(GetProcessHeap(), 0, json);
    return r;
}

/* Ecrit le fichier en entier et le vide sur le disque ; 0 ou -1. */
static int file_write(const wchar_t *path, const char *data, DWORD len)
{
    HANDLE f;
    DWORD written = 0;
    BOOL ok;

    f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return -1;
    ok = WriteFile(f, data, len, &written, NULL) && written == len && FlushFileBuffers(f);
    if (!CloseHandle(f)) ok = FALSE;
    return ok ? 0 : -1;
}

/* L'exe en cours devient .old (renommer un exe lance est permis), le .new prend sa place.
 * En cas d'echec, l'exe d'origine est remis. 0 ou -1. */
static int file_swap(const wchar_t *exe, const wchar_t *fresh, const wchar_t *old)
{
    SetFileAttributesW(old, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(old);   /* reste d'une mise a jour precedente, s'il n'est plus verrouille */
    if (!MoveFileExW(exe, old, MOVEFILE_REPLACE_EXISTING)) return -1;
    if (!MoveFileExW(fresh, exe, 0)) {
        MoveFileExW(old, exe, 0);
        return -1;
    }
    return 0;
}

int update_install(const char *url, const wchar_t *exe)
{
    wchar_t wurl[1024], host[256], fresh[MAX_PATH + 8], old[MAX_PATH + 8];
    URL_COMPONENTS uc;
    char *data = NULL;
    DWORD len = 0;
    unsigned long detail = 0;
    int http = 0, r;

    if (FAILED(StringCchPrintfW(fresh, ARRAYSIZE(fresh), L"%ls.new", exe))
        || FAILED(StringCchPrintfW(old, ARRAYSIZE(old), L"%ls.old", exe)))
        return UPD_ERR_FILE;

    if (MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, (int)ARRAYSIZE(wurl)) == 0)
        return UPD_ERR_FORMAT;
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = (DWORD)sizeof(uc);
    uc.dwHostNameLength = (DWORD)-1;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS
        || uc.lpszHostName == NULL || uc.lpszUrlPath == NULL)
        return UPD_ERR_FORMAT;
    if (FAILED(StringCchCopyNW(host, ARRAYSIZE(host), uc.lpszHostName, uc.dwHostNameLength)))
        return UPD_ERR_FORMAT;

    /* Le chemin pointe dans wurl et va jusqu'a la fin : la requete eventuelle suit. */
    r = http_get(host, uc.nPort, uc.lpszUrlPath, NULL, MAX_EXE, &data, &len, &detail, &http);
    if (r == UPD_OK) {
        if (!rt_looks_like_exe((const unsigned char *)data, len))
            r = UPD_ERR_FORMAT;
        else if (file_write(fresh, data, len) != 0 || file_swap(exe, fresh, old) != 0)
            r = UPD_ERR_FILE;
        HeapFree(GetProcessHeap(), 0, data);
    }
    if (r != UPD_OK) DeleteFileW(fresh);
    return r;
}

void update_cleanup(const wchar_t *exe)
{
    wchar_t old[MAX_PATH + 8];

    if (FAILED(StringCchPrintfW(old, ARRAYSIZE(old), L"%ls.old", exe))) return;
    SetFileAttributesW(old, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(old);
}
