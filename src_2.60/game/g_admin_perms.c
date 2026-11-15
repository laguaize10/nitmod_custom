#include "g_admin_sdk.h"
#include <stddef.h>
#ifndef qfalse
#define qfalse 0
#endif
/* Reconstruit depuis nitrox_SetAdminCommandPermissions (@001cf070)
   et nitrox_SetLevelCommandPermissions (@001cf170), nitmod 2.3.5 x86_64 */
#define NUM_SHRUBBOT_CMDS 78            /* 0x4e */

/* g_shrubbot_cmds : entrées de 40 octets, seul le champ keyword est utilisé ici */

/* cmds : chaîne "kick ban mute" ; perms : tableau de 78 int (mis à 0 puis à 1) */
static void SetCommandPermissions(const char *cmds, int perms[NUM_SHRUBBOT_CMDS])
{
    char *p, *tok;
    int i;

    memset(perms, 0, sizeof(int) * NUM_SHRUBBOT_CMDS);
    if (!cmds || !cmds[0]) return;

    p = (char *)cmds;
    while ((tok = COM_ParseExt(&p, qfalse)) != NULL && tok[0]) {
        for (i = 0; i < NUM_SHRUBBOT_CMDS; i++) {
            if (!Q_stricmp(tok, g_shrubbot_cmds[i].keyword)) {
                perms[i] = 1;
                break;
            }
        }
    }
}

/* Utilisateur : chaîne à user+0x58, tableau à user+0x10f0 */
void nitrox_SetAdminCommandPermissions(void *user)
{
    if (!user) return;
    SetCommandPermissions((char *)user + 0x58, (int *)((char *)user + 0x10f0));
}

/* Niveau : chaîne à level+0x28, tableau à level+0xc30 */
void nitrox_SetLevelCommandPermissions(void *level)
{
    if (!level) return;
    SetCommandPermissions((char *)level + 0x28, (int *)((char *)level + 0xc30));
}
