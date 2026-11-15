/* Reconstruit depuis G_shrubbot_greeting (@001cff30), nitmod 2.3.5 x86_64.
   Appelée quand un joueur arrive : joue le son d'accueil (gsound) et affiche le texte d'accueil (gtext) de sa fiche,
   à défaut ceux de son niveau ; un joueur "incognito" reçoit ceux du niveau 0. */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
#include "g_nitmod_legacy_cvars.h"

#define GREETING_NAME_TOKEN "[n]"        /* DAT_00324214 : relevé dans le binaire (selon le brouillon) */

int  nitrox_CheckPermission(gentity_t *ent, int idx);          /* g_admin_check.c */
adminUser_t  *GetUserPointer(gentity_t *ent);                  /* g_admin_check.c */
adminLevel_t *nitrox_LevelPointer(int n);
char *Q_StrReplace(const char *src, const char *find, const char *replace);   /* g_admin_dispatch.c */

#define ADMP_INCOGNITO 10

void G_shrubbot_greeting(gentity_t *ent)
{
    const char *gsound = NULL, *gtext = NULL, *fmt;
    adminUser_t *u;
    adminLevel_t *l;
    char *msg;

    if (!ent || !adminSystemEnabled || !ent->client || !ent->nitmodAdminUser) return;

    if (!nitrox_CheckPermission(ent, ADMP_INCOGNITO)) {
        u = GetUserPointer(ent);
        if (u->gsound[0])                   gsound = u->gsound;
        else if (u->level->gsound[0])       gsound = u->level->gsound;
        if (gsound) trap_SendServerCommand(-1, va("gsnd %s", gsound));

        if (u->gtext[0])                    gtext = u->gtext;
        else if (u->level->gtext[0])        gtext = u->level->gtext;
        else return;
    } else {
        l = nitrox_LevelPointer(0);
        if (l->gsound[0]) trap_SendServerCommand(-1, va("gsnd %s", l->gsound));
        if (!l->gtext[0]) return;
        gtext = l->gtext;
    }

    msg = Q_StrReplace(gtext, GREETING_NAME_TOKEN, ent->client->pers.netname);   /* original : client+0x5fc */
    switch (G_NITMOD_LegacyCvarInteger("n_greetingPos", 0)) {   /* original : vmCvar n_greetingPos */
    case 1:  fmt = "cp \"%s\" -2";    break;
    case 2:  fmt = "cpm \"%s\" -2";   break;
    case 3:  fmt = "bp \"%s\" -2";    break;
    case 4:  fmt = "print \"%s\" -2"; break;
    default: fmt = "chat \"%s\" -2";  break;
    }
    trap_SendServerCommand(-1, va(fmt, msg));
}
