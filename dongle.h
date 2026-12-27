/* dongle.h - acces HID au dongle JBL Quantum 600 (Win32 uniquement).
 * Contrat de fils : dongle_get et dongle_set_sidetone s'appellent depuis le fil
 * appelant seulement ; le fil d'ecoute interne ne touche que ses propres poignees. */
#ifndef RETOUR_DONGLE_H
#define RETOUR_DONGLE_H

#include <windows.h>

typedef struct Dongle Dongle;

/* NULL si aucun dongle (ou aucune collection ne repond a GET 0x50). Sinon demarre
 * le fil d'ecoute qui poste (target, msg, wParam, lParam) avec wParam 1 = casque connecte,
 * 0 = casque eteint, 2 = plus aucune collection n'ecoute (le fil se termine alors),
 * 3 = notification de batterie (lParam = niveau lu dans le rapport, 0..255, ou -1 si
 * le rapport est trop court) ; lParam vaut 0 sinon.
 * *present (si non NULL) = TRUE si au moins une interface du dongle a ete enumeree,
 * meme si aucune collection n'a repondu a GET 0x50 (echec transitoire possible). */
Dongle *dongle_open(HWND target, UINT msg, BOOL *present);

/* Signale l'arret, attend le fil, ferme tout. Accepte NULL, sur d'un dongle perdu. */
void dongle_close(Dongle *d);

/* Lit le rapport `id` ; 0 si succes (valeur dans *value), -1 sinon. */
int dongle_get(Dongle *d, unsigned char id, unsigned char *value);

/* Envoie le niveau 0..3 ; 0 si succes, -1 si niveau invalide (rien n'est envoye) ou echec. */
int dongle_set_sidetone(Dongle *d, int level);

/* GUID de la classe d'interfaces HID (abonnement aux arrivees et departs). */
void dongle_hid_guid(GUID *guid);

#endif
