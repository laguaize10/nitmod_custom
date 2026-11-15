/* Reconstruit depuis G_shrubbot_permission (@001cf270) et _shrubbot_admin_higher (@001cf4c0), nitmod 2.3.5 x86_64
   (désassemblage objdump du binaire nitmod, adresses du binaire = adresses Ghidra - 0x100000). */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"

adminUser_t *GetUserPointer(gentity_t *ent);               /* g_admin_check.c */
int  nitrox_GetAdminLevel(gentity_t *ent, int arg);        /* g_admin_check.c */

/* "all" ne couvre pas ces quatre permissions (comparaison exacte, comme l'original) */
static int IsExcluded(const char *name)
{
    return !strcmp(name, "immunity") || !strcmp(name, "incognito") || !strcmp(name, "novote") || !strcmp(name, "nopm");
}

/* 1 si la liste contient "all" (et que name n'est pas l'une des quatre exclues), ou contient au moins une commande
   de la table ; sinon 0. Le nom demandé n'intervient pas dans la recherche des commandes : comportement de l'original. */
static int ScanList(const char *list, const char *name)
{
    char *p = (char *)list, *tok;
    int found = 0, i;

    while ((tok = COM_ParseExt(&p, qfalse)) != NULL && tok[0]) {
        if (Q_stricmp(tok, "all") == 0 && !IsExcluded(name)) return 1;
        for (i = 0; i < NUM_SHRUBBOT_CMDS; i++) {
            if (Q_stricmp(g_shrubbot_cmds[i].keyword, tok) == 0) { found = 1; break; }
        }
    }
    return found;
}

int G_shrubbot_permission(gentity_t *ent, const char *name)
{
    adminUser_t *u;

    if (!adminSystemEnabled) return 0;
    if (!ent) return 1;                                     /* console */
    if (!ent->nitmodAdminUser) return 0;                    /* original : ent+0x6d8 */
    u = GetUserPointer(ent);
    if (!u->cmds[0]) return 0;                              /* liste vide : le niveau n'est pas consulté */
    if (ScanList(u->cmds, name)) return 1;
    u = GetUserPointer(ent);                                /* l'original rappelle GetUserPointer avant de lire le niveau */
    if (!u->level->cmds[0]) return 0;
    return ScanList(u->level->cmds, name);
}

/* l'appelant peut agir sur la cible : console ou cible absente -> oui, sinon niveau(ent) >= niveau(cible) */
int _shrubbot_admin_higher(gentity_t *ent, gentity_t *target)
{
    if (!ent || !target) return 1;
    return nitrox_GetAdminLevel(ent, 0) >= nitrox_GetAdminLevel(target, 0);
}
