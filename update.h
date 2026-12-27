/* update.h - mise a jour sur demande depuis les versions publiees sur GitHub (Win32, WinHTTP).
 * Aucun appel d'interface ici : les fonctions s'appellent depuis un fil secondaire. */
#ifndef DRIVERJBLQ_UPDATE_H
#define DRIVERJBLQ_UPDATE_H

#include <windows.h>

/* Version compilee : la CI passe v1.1.<numero de run>, une compilation locale donne v0.0.0. */
#ifndef APP_VERSION
#define APP_VERSION "v0.0.0"
#endif

typedef struct {
    int newer;              /* 1 si tag est plus recent que la version en cours */
    char tag[32];           /* tag_name de la derniere version */
    char url[512];          /* adresse de telechargement de DriverJBL-Q-Custom.exe */
    unsigned long detail;   /* cause d'un echec reseau, 0 si inconnue : statut HTTP si http != 0,
                               sinon code d'erreur Windows ou WinHTTP */
    int http;
} UpdateInfo;

enum { UPD_OK = 0, UPD_ERR_NET = -1, UPD_ERR_FORMAT = -2, UPD_ERR_FILE = -3 };

/* Interroge GitHub et remplit *info (mis a zero d'abord). UPD_OK, UPD_ERR_NET ou UPD_ERR_FORMAT. */
int update_check(const char *current, UpdateInfo *info);

/* Telecharge l'exe (https seulement) vers <exe>.new, le valide, puis remplace <exe>
 * (l'ancien devient <exe>.old). En cas d'echec, <exe> reste celui d'origine. */
int update_install(const char *url, const wchar_t *exe);

/* Supprime <exe>.old s'il existe ; sans effet si c'est impossible. */
void update_cleanup(const wchar_t *exe);

#endif
