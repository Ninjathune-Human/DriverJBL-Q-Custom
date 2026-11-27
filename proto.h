/* proto.h - protocole HIDV1 du dongle JBL Quantum 600 (partie pure, sans Windows). */
#ifndef RETOUR_PROTO_H
#define RETOUR_PROTO_H

#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#define RT_VID                 0x0ECB
#define RT_PID_A               0x203C
#define RT_PID_B               0x1F46
#define RT_MSG_HWINFO          0x50
#define RT_MSG_SIDETONE_GET    0x5C
#define RT_MSG_SIDETONE_SET    0x5D
#define RT_MSG_WIRELESS_GET    0x68
#define RT_MSG_WIRELESS_NOTIFY 0x09
#define RT_LEVEL_MAX           3

/* 1 si le niveau de sidetone est dans [0, RT_LEVEL_MAX]. */
static inline int rt_level_valid(int level)
{
    return level >= 0 && level <= RT_LEVEL_MAX;
}

/* Requete de lecture : tampon a 0, buf[0] = id. */
static inline int rt_build_get(unsigned char *buf, size_t len, unsigned char id)
{
    if (len < 2) return -1;
    memset(buf, 0, len);
    buf[0] = id;
    return 0;
}

/* Ecriture du niveau de sidetone : tampon a 0, buf[0] = 0x5D, buf[1] = niveau. */
static inline int rt_build_sidetone_set(unsigned char *buf, size_t len, int level)
{
    if (len < 2 || !rt_level_valid(level)) return -1;
    memset(buf, 0, len);
    buf[0] = RT_MSG_SIDETONE_SET;
    buf[1] = (unsigned char)level;
    return 0;
}

/* Lit la valeur d'une reponse si elle porte l'identifiant attendu. */
static inline int rt_read_value(const unsigned char *buf, size_t len,
                                unsigned char id, unsigned char *out)
{
    if (len < 2 || buf[0] != id) return -1;
    *out = buf[1];
    return 0;
}

/* Notification sans fil : 1 connecte, 0 deconnecte, -1 autre message. */
static inline int rt_connected_event(const unsigned char *buf, size_t len)
{
    if (len < 2 || buf[0] != RT_MSG_WIRELESS_NOTIFY) return -1;
    return buf[1] != 0 ? 1 : 0;
}

/* 1 si le chemin HID designe le dongle (VID/PID connus), casse ignoree. */
static inline int rt_path_is_dongle(const wchar_t *path)
{
    wchar_t low[512];
    size_t i;
    for (i = 0; i < 511 && path[i] != L'\0'; i++)
        low[i] = (wchar_t)towlower((wint_t)path[i]);
    low[i] = L'\0';
    return wcsstr(low, L"vid_0ecb&pid_203c") != NULL
        || wcsstr(low, L"vid_0ecb&pid_1f46") != NULL;
}

/* Ecrit "<exe>" entre guillemets ; -1 si cap est trop petit. */
static inline int rt_run_command(wchar_t *out, size_t cap, const wchar_t *exe)
{
    size_t n = wcslen(exe);
    if (cap < n + 3) return -1;
    out[0] = L'"';
    memcpy(out + 1, exe, n * sizeof(wchar_t));
    out[n + 1] = L'"';
    out[n + 2] = L'\0';
    return 0;
}

#endif /* RETOUR_PROTO_H */
