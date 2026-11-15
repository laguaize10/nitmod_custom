/* Reconstruit depuis nitrox_SaveSingleUser (@0021a190), nitmod 2.3.5 x86_64.
   Emballage : ne fait rien si l'admin est désactivé. mode 0 = supprimer, 1 = enregistrer. */
#include "g_admin_sdk.h"

void nitrox_SQLite_SaveUser(adminUser_t *u, int mode);

void nitrox_SaveSingleUser(adminUser_t *u, int mode)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_SaveUser(u, mode);
}
