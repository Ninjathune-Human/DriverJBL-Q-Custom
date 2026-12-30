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
#define RT_MSG_BATTERY_GET     0x49
#define RT_MSG_BATTERY_NOTIFY  0x08
#define RT_BATTERY_ALERT       15     /* alerte a ce niveau ou en dessous */
#define RT_BATTERY_REARM       20     /* alerte rearmee au-dessus de ce niveau */
#define RT_BATTERY_WARN        30     /* jauge orange jusqu'a ce niveau */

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

/* ---- Batterie ---- */

/* 1 si le rapport d'entree est une notification de batterie (octet 0 = 0x08). */
static inline int rt_battery_event(const unsigned char *buf, size_t len)
{
    return len >= 1 && buf[0] == RT_MSG_BATTERY_NOTIFY;
}

/* 1 si le niveau de batterie est un pourcentage plausible. */
static inline int rt_battery_valid(int level)
{
    return level >= 0 && level <= 100;
}

/* 1 quand l'alerte de batterie faible doit s'afficher : une fois sous le seuil,
 * puis plus rien tant que le niveau n'est pas remonte au-dessus de RT_BATTERY_REARM. */
static inline int rt_battery_alert(int level, int *armed)
{
    if (!rt_battery_valid(level)) return 0;
    if (level > RT_BATTERY_REARM) {
        *armed = 1;
        return 0;
    }
    if (*armed && level <= RT_BATTERY_ALERT) {
        *armed = 0;
        return 1;
    }
    return 0;
}

/* ---- Jauge du menu ---- */

/* Pixels remplis d'une jauge de largeur utile `width` pour un niveau 0..100 (0 si invalide). */
static inline int rt_gauge_fill(int level, int width)
{
    if (width <= 0 || !rt_battery_valid(level)) return 0;
    return (width * level + 50) / 100;
}

/* Teinte de la jauge : RT_TONE_LOW au seuil d'alerte ou en dessous, RT_TONE_WARN jusqu'a
 * RT_BATTERY_WARN, RT_TONE_OK au-dessus, RT_TONE_NONE si le niveau est invalide. */
enum { RT_TONE_NONE = -1, RT_TONE_OK, RT_TONE_WARN, RT_TONE_LOW };

static inline int rt_gauge_tone(int level)
{
    if (!rt_battery_valid(level)) return RT_TONE_NONE;
    if (level <= RT_BATTERY_ALERT) return RT_TONE_LOW;
    if (level <= RT_BATTERY_WARN) return RT_TONE_WARN;
    return RT_TONE_OK;
}

/* ---- Curseur des niveaux ---- */

/* Indice du cran le plus proche de x ; crans en first + i * step, i de 0 a count - 1. */
static inline int rt_slider_pick(int x, int first, int step, int count)
{
    int i;

    if (step <= 0 || count <= 0 || x <= first) return 0;
    i = (x - first + step / 2) / step;
    return i < count ? i : count - 1;
}

/* Niveau voisin au clavier : level + delta, borne a 0..count-1. */
static inline int rt_slider_step(int level, int delta, int count)
{
    int next = level + delta;

    if (next < 0) return 0;
    return next < count ? next : count - 1;
}

/* ---- Versions "vX.Y.Z" ---- */

/* Lit les trois composants ("v" facultatif, composants absents a 0, texte illisible = 0.0.0). */
static inline void rt_version_parse(const char *s, unsigned long v[3])
{
    int i;

    v[0] = v[1] = v[2] = 0;
    if (*s == 'v' || *s == 'V') s++;
    for (i = 0; i < 3; i++) {
        unsigned long n = 0;
        int digits = 0;
        while (*s >= '0' && *s <= '9') {
            if (n <= 99999999UL) n = n * 10UL + (unsigned long)(*s - '0');
            s++;
            digits++;
        }
        if (digits == 0) return;
        v[i] = n;
        if (*s != '.') return;
        s++;
    }
}

/* -1, 0 ou 1 selon que a est plus ancienne, egale ou plus recente que b. */
static inline int rt_version_cmp(const char *a, const char *b)
{
    unsigned long va[3], vb[3];
    int i;

    rt_version_parse(a, va);
    rt_version_parse(b, vb);
    for (i = 0; i < 3; i++) {
        if (va[i] < vb[i]) return -1;
        if (va[i] > vb[i]) return 1;
    }
    return 0;
}

/* ---- Reponse JSON de GitHub (lecture minimale, valeurs copiees brutes) ---- */

static inline const char *rt_json_skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/* Premiere paire "key":"valeur" a partir de p (start = debut du texte) : renvoie le
 * debut de la valeur et sa longueur, ou NULL. Une cle citee dans une valeur
 * (guillemets echappes) ou une valeur egale a la cle ne comptent pas. */
static inline const char *rt_json_next(const char *start, const char *p,
                                       const char *key, size_t *vlen)
{
    size_t klen = strlen(key);

    if (klen == 0) return NULL;
    for (;;) {
        const char *hit = strstr(p, key);
        const char *q;
        const char *v;

        if (hit == NULL) return NULL;
        p = hit + klen;
        if (hit == start || hit[-1] != '"' || hit[klen] != '"') continue;
        if (hit - start >= 2 && hit[-2] == '\\') continue;
        q = rt_json_skip_ws(hit + klen + 1);
        if (*q != ':') continue;
        q = rt_json_skip_ws(q + 1);
        if (*q != '"') continue;
        v = q + 1;
        q = v;
        while (*q != '"') {
            if (*q == '\0') return NULL;
            if (*q == '\\') {
                q++;
                if (*q == '\0') return NULL;
            }
            q++;
        }
        *vlen = (size_t)(q - v);
        return v;
    }
}

/* Copie n caracteres et termine ; -1 (out vide) si cap est trop petit. */
static inline int rt_copy_value(char *out, size_t cap, const char *v, size_t n)
{
    if (cap < n + 1) {
        if (cap > 0) out[0] = '\0';
        return -1;
    }
    memcpy(out, v, n);
    out[n] = '\0';
    return 0;
}

/* Valeur de la premiere paire "key":"valeur" ; 0, ou -1 (out vide) si absente ou trop longue. */
static inline int rt_json_string(const char *json, const char *key, char *out, size_t cap)
{
    size_t n = 0;
    const char *v = rt_json_next(json, json, key, &n);

    if (v == NULL) {
        if (cap > 0) out[0] = '\0';
        return -1;
    }
    return rt_copy_value(out, cap, v, n);
}

/* Premiere valeur de "browser_download_url" qui se termine par "/" + asset ; 0 ou -1. */
static inline int rt_json_asset_url(const char *json, const char *asset, char *out, size_t cap)
{
    size_t alen = strlen(asset);
    const char *p = json;

    for (;;) {
        size_t n = 0;
        const char *v = rt_json_next(json, p, "browser_download_url", &n);
        if (v == NULL) break;
        if (n >= alen + 1 && v[n - alen - 1] == '/' && memcmp(v + n - alen, asset, alen) == 0)
            return rt_copy_value(out, cap, v, n);
        p = v + n;
    }
    if (cap > 0) out[0] = '\0';
    return -1;
}

/* 1 si le contenu ressemble a un executable Windows (au moins 64 octets, signature MZ). */
static inline int rt_looks_like_exe(const unsigned char *buf, size_t len)
{
    return len >= 64 && buf[0] == 'M' && buf[1] == 'Z';
}

#endif /* RETOUR_PROTO_H */
