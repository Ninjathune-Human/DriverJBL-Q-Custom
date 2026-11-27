/* dongle.c - acces HID au dongle JBL Quantum 600 : enumeration, commandes feature,
 * fil d'ecoute des rapports d'entree (connexion / extinction du casque). */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include "proto.h"
#include "dongle.h"

#define MAX_LISTEN 8

struct Dongle {
    HWND   target;
    UINT   msg;

    /* Collection de commande (non recouvrante) : fil appelant uniquement. */
    HANDLE         cmd;
    DWORD          cmd_len;     /* FeatureReportByteLength */
    unsigned char *cmd_buf;

    /* Collections d'ecoute (recouvrantes) : fil d'ecoute uniquement. */
    int            n;
    HANDLE         h[MAX_LISTEN];
    HANDLE         ev[MAX_LISTEN];
    OVERLAPPED     ov[MAX_LISTEN];
    DWORD          in_len[MAX_LISTEN];
    unsigned char *in_buf[MAX_LISTEN];
    BOOL           pending[MAX_LISTEN];

    HANDLE         stop;
    HANDLE         thread;
};

static void *heap_zalloc(SIZE_T size)
{
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
}

static void heap_free(void *p)
{
    if (p != NULL)
        HeapFree(GetProcessHeap(), 0, p);
}

static void close_handle(HANDLE h)
{
    if (h != NULL && h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
}

static HANDLE open_path(const wchar_t *path, DWORD access, DWORD flags)
{
    return CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING, flags, NULL);
}

/* ---- Fil d'ecoute ---- */

/* Lance (ou relance) la lecture i. FALSE = echec definitif. */
static BOOL start_read(Dongle *d, int i)
{
    DWORD got = 0;

    d->pending[i] = FALSE;
    ZeroMemory(d->in_buf[i], d->in_len[i]);
    if (ReadFile(d->h[i], d->in_buf[i], d->in_len[i], &got, &d->ov[i]))
        d->pending[i] = TRUE;   /* fini en synchrone : l'evenement est signale */
    else if (GetLastError() == ERROR_IO_PENDING)
        d->pending[i] = TRUE;
    return d->pending[i];
}

/* Annule les lectures en attente et attend leur fin (les tampons restent valides). */
static void cancel_reads(Dongle *d)
{
    int i;
    DWORD got;

    for (i = 0; i < d->n; i++) {
        if (!d->pending[i])
            continue;
        CancelIoEx(d->h[i], &d->ov[i]);
        GetOverlappedResult(d->h[i], &d->ov[i], &got, TRUE);
        d->pending[i] = FALSE;
    }
}

static DWORD WINAPI listen_thread(LPVOID param)
{
    Dongle *d = (Dongle *)param;
    HANDLE wait_set[MAX_LISTEN + 1];
    int i;

    for (i = 0; i < d->n; i++)
        wait_set[i] = d->ev[i];
    wait_set[d->n] = d->stop;

    for (i = 0; i < d->n; i++) {
        if (!start_read(d, i))
            goto lost;
    }

    for (;;) {
        DWORD w = WaitForMultipleObjects((DWORD)d->n + 1, wait_set, FALSE, INFINITE);
        DWORD got = 0;
        int ev;

        if (w >= WAIT_OBJECT_0 + (DWORD)d->n) {
            if (w == WAIT_OBJECT_0 + (DWORD)d->n) {   /* arret demande */
                cancel_reads(d);
                return 0;
            }
            goto lost;                                /* erreur d'attente */
        }
        i = (int)(w - WAIT_OBJECT_0);
        d->pending[i] = FALSE;
        if (!GetOverlappedResult(d->h[i], &d->ov[i], &got, FALSE))
            goto lost;
        ev = rt_connected_event(d->in_buf[i], got);
        if (ev == 0 || ev == 1)
            PostMessageW(d->target, d->msg, (WPARAM)ev, 0);
        if (!start_read(d, i))
            goto lost;
    }

lost:
    cancel_reads(d);
    /* Arret demande par dongle_close : l'annulation des lectures n'est pas une perte. */
    if (WaitForSingleObject(d->stop, 0) == WAIT_OBJECT_0)
        return 0;
    /* Apres ce message, le fil ne touche plus a rien. */
    PostMessageW(d->target, d->msg, 2, 0);
    return 0;
}

/* ---- Ouverture / fermeture ---- */

static void dongle_release(Dongle *d)
{
    int i;

    for (i = 0; i < d->n; i++) {
        close_handle(d->h[i]);
        close_handle(d->ev[i]);
        heap_free(d->in_buf[i]);
    }
    close_handle(d->cmd);
    heap_free(d->cmd_buf);
    close_handle(d->stop);
    close_handle(d->thread);
    heap_free(d);
}

void dongle_close(Dongle *d)
{
    int i;

    if (d == NULL)
        return;
    if (d->thread != NULL) {
        SetEvent(d->stop);
        for (i = 0; i < d->n; i++)
            CancelIoEx(d->h[i], NULL);
        WaitForSingleObject(d->thread, INFINITE);
    }
    dongle_release(d);
}

/* Ajoute une collection d'ecoute (poignee recouvrante). Sans effet si pleine ou en echec. */
static void add_listener(Dongle *d, const wchar_t *path, DWORD in_len)
{
    int i = d->n;
    HANDLE h;

    if (i >= MAX_LISTEN)
        return;
    h = open_path(path, GENERIC_READ, FILE_FLAG_OVERLAPPED);
    if (h == INVALID_HANDLE_VALUE)
        return;
    d->in_buf[i] = (unsigned char *)heap_zalloc(in_len);
    d->ev[i] = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (d->in_buf[i] == NULL || d->ev[i] == NULL) {
        close_handle(h);
        close_handle(d->ev[i]);
        heap_free(d->in_buf[i]);
        d->ev[i] = NULL;
        d->in_buf[i] = NULL;
        return;
    }
    d->h[i] = h;
    d->in_len[i] = in_len;
    d->ov[i].hEvent = d->ev[i];
    d->n = i + 1;
}

/* Examine une interface HID du dongle. */
static void probe_interface(Dongle *d, const wchar_t *path)
{
    HANDLE h;
    PHIDP_PREPARSED_DATA pp = NULL;
    HIDP_CAPS caps;
    BOOL have_caps;

    ZeroMemory(&caps, sizeof(caps));

    h = open_path(path, GENERIC_READ | GENERIC_WRITE, 0);
    if (h == INVALID_HANDLE_VALUE)
        return;
    have_caps = HidD_GetPreparsedData(h, &pp);
    if (!have_caps) {
        CloseHandle(h);
        return;
    }
    have_caps = (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS);
    HidD_FreePreparsedData(pp);
    if (!have_caps || caps.UsagePage < 0xFF00) {
        CloseHandle(h);
        return;
    }

    /* Collection de commande : la premiere qui repond a GET 0x50. */
    if (d->cmd == NULL && caps.FeatureReportByteLength >= 2) {
        DWORD len = caps.FeatureReportByteLength;
        unsigned char *buf = (unsigned char *)heap_zalloc(len);

        if (buf != NULL && rt_build_get(buf, len, RT_MSG_HWINFO) == 0
            && HidD_GetFeature(h, buf, len)) {
            d->cmd = h;
            d->cmd_len = len;
            d->cmd_buf = buf;
            h = INVALID_HANDLE_VALUE;
        } else {
            heap_free(buf);
        }
    }
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);

    if (caps.InputReportByteLength > 0)
        add_listener(d, path, caps.InputReportByteLength);
}

static void enumerate(Dongle *d)
{
    GUID guid;
    HDEVINFO set;
    DWORD index;
    SP_DEVICE_INTERFACE_DATA ifd;

    HidD_GetHidGuid(&guid);
    set = SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        return;

    ZeroMemory(&ifd, sizeof(ifd));
    ifd.cbSize = (DWORD)sizeof(ifd);
    for (index = 0; SetupDiEnumDeviceInterfaces(set, NULL, &guid, index, &ifd); index++) {
        DWORD need = 0;
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;

        SetupDiGetDeviceInterfaceDetailW(set, &ifd, NULL, 0, &need, NULL);
        if (need < sizeof(*detail))
            continue;
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)heap_zalloc(need);
        if (detail == NULL)
            continue;
        detail->cbSize = (DWORD)sizeof(*detail);
        if (SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, need, NULL, NULL)
            && rt_path_is_dongle(detail->DevicePath))
            probe_interface(d, detail->DevicePath);
        heap_free(detail);
    }
    SetupDiDestroyDeviceInfoList(set);
}

Dongle *dongle_open(HWND target, UINT msg)
{
    Dongle *d = (Dongle *)heap_zalloc(sizeof(*d));

    if (d == NULL)
        return NULL;
    d->target = target;
    d->msg = msg;
    enumerate(d);
    if (d->cmd == NULL)
        goto fail;

    d->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (d->stop == NULL)
        goto fail;
    if (d->n > 0) {
        d->thread = CreateThread(NULL, 0, listen_thread, d, 0, NULL);
        if (d->thread == NULL)
            goto fail;
    }
    return d;

fail:
    dongle_release(d);
    return NULL;
}

/* ---- Commandes (fil appelant) ---- */

int dongle_get(Dongle *d, unsigned char id, unsigned char *value)
{
    if (d == NULL || d->cmd == NULL || value == NULL)
        return -1;
    if (rt_build_get(d->cmd_buf, d->cmd_len, id) != 0)
        return -1;
    if (!HidD_GetFeature(d->cmd, d->cmd_buf, d->cmd_len))
        return -1;
    return rt_read_value(d->cmd_buf, d->cmd_len, id, value) == 0 ? 0 : -1;
}

int dongle_set_sidetone(Dongle *d, int level)
{
    if (d == NULL || d->cmd == NULL)
        return -1;
    if (rt_build_sidetone_set(d->cmd_buf, d->cmd_len, level) != 0)
        return -1;
    return HidD_SetFeature(d->cmd, d->cmd_buf, d->cmd_len) ? 0 : -1;
}
