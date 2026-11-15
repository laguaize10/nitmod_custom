/* Reconstruit depuis nitrox_CheckPermission (@002e4460), nitrox_CheckCommandPermission (@002e4530),
   nitrox_GetAdminLevel (@002e3f10), _shrubbot_command_permission (@001cc1c0) et _shrubbot_log (@001cf880),
   nitmod 2.3.5 x86_64. */
#include <string.h>
#include <time.h>
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"

#define SLOT(e) ((e)->s.clientNum)
#define CLIENT(e) ((e)->client)

extern int       adminSystemEnabled;
vmCvar_t g_logAdmin;   /* TODO : pas encore enregistré (cvar g_logAdmin) -> journal désactivé tant que vide */
void *CustomCommands[0x80];   /* customCommand_t*, terminé par NULL (original : 0x7f entrées max) */
/* Original : trap_RealTime -> struct tm -> mktime, -1 en cas d'erreur */
long G_GetCurrentTime(void)
{
    qtime_t q;
    struct tm t;
    trap_RealTime(&q);
    memset(&t, 0, sizeof(t));
    t.tm_sec = q.tm_sec; t.tm_min = q.tm_min; t.tm_hour = q.tm_hour;
    t.tm_mday = q.tm_mday; t.tm_mon = q.tm_mon; t.tm_year = q.tm_year;
    t.tm_isdst = q.tm_isdst;
    return (long)mktime(&t);
}
char *Q_SayConcatArgs(int start);
void  DecolorString(char *in, char *out);

#define ENT_USER(e)    ((e)->nitmodAdminUser)   /* original : ent+0x6d8 */
#define CL_NETNAME(c)  ((c)->pers.netname)      /* original : client+0x5fc */


#define ADMF_ALL_BIT   0x8000
#define ADMF_INCOGNITO 0x0400

/* flags : masque ADMF_* ; idx : indice du flag (0..15), le flag vaut 1 << idx.
   "all" ne couvre ni immunity (0), ni incognito (10), ni novote (11), ni nopm (14). */
static int HasFlag(int flags, int idx)
{
    if (flags == 0) return 0;
    if ((flags & ADMF_ALL_BIT) && idx != 0 && idx != 10 && idx != 11 && idx != 14) return 1;
    return (flags & (1 << idx)) != 0;
}

/* console : toujours vrai ; sinon flags de l'utilisateur, puis flags de son niveau */
int nitrox_CheckPermission(gentity_t *ent, int idx)
{
    adminUser_t *u;

    if (!adminSystemEnabled) return 0;
    if (!ent) return 1;
    u = ENT_USER(ent);
    if (!u) return 0;
    if (HasFlag(u->flags, idx)) return 1;
    if (!u->level) return 0;
    return HasFlag(u->level->flags, idx);
}

/* cmdIdx : indice dans g_shrubbot_cmds ; "all" (utilisateur ou niveau) donne toutes les commandes */
int nitrox_CheckCommandPermission(gentity_t *ent, int cmdIdx)
{
    adminUser_t *u;

    if (!adminSystemEnabled) return 0;
    if (!ent) return 1;
    if (cmdIdx < 0 || cmdIdx >= NUM_SHRUBBOT_CMDS) return 0;       /* ajout : pas de test dans l'original */
    u = ENT_USER(ent);
    if (!u) return 0;
    if (u->flags & ADMF_ALL_BIT) return 1;
    if (u->cmdPerm[cmdIdx] > 0) return 1;
    if (!u->level) return 0;
    if (u->level->flags & ADMF_ALL_BIT) return 1;
    return u->level->cmdPerm[cmdIdx] > 0;
}

/* numéro de niveau du joueur ; avec hideIncognito, 0 si lui ou son niveau a le flag incognito */
int nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito)
{
    adminUser_t *u;
    adminLevel_t *l;

    if (!ent || !adminSystemEnabled || !CLIENT(ent)) return 0;
    u = ENT_USER(ent);
    if (!u) return 0;
    l = u->level;
    if (hideIncognito) {
        if (u->flags & ADMF_INCOGNITO) return 0;
        if (l && (l->flags & ADMF_INCOGNITO)) return 0;
    }
    return l ? l->level : 0;               /* l'original déréférence l sans test */
}

/* une commande personnalisée n'est autorisée qu'aux niveaux listés dans son champ "levels" (égalité exacte) */
int _shrubbot_command_permission(gentity_t *ent, const char *name)
{
    customCommand_t **cc = (customCommand_t **)CustomCommands;
    adminUser_t *u;
    int userLevel = 0, i, k;

    if (!ent) return 1;                                  /* console */
    if (adminSystemEnabled && (u = ENT_USER(ent)) != NULL)
        userLevel = u->level ? u->level->level : 0;      /* l'original déréférence u->level sans test */

    for (i = 0; cc[i]; i++) {
        if (Q_stricmp(cc[i]->name, name) != 0) continue;
        for (k = 0; k < 65 && cc[i]->levels[k] != -1; k++)
            if (cc[i]->levels[k] == userLevel) return 1;
    }
    return 0;
}

/* écrit une ligne dans le fichier du cvar g_logAdmin.
   what == "attempted" : <date> [slot] [guid 'nom']: attempted "<texte>"
   sinon               : <date> [slot] [guid 'nom']: <what> <arguments> */
void _shrubbot_log(gentity_t *ent, const char *what, int logArg)
{
    fileHandle_t f;
    char timebuf[32], name[48], line[0x400];
    const char *args, *who, *guid, *fmt;
    int slot;
    long t;

    if (!g_logAdmin.string[0]) return;
    if (trap_FS_FOpenFile(g_logAdmin.string, &f, FS_APPEND) < 0) {
        G_Printf("_shrubbot_log: error could not open %s\n", g_logAdmin.string);
        return;
    }

    t = G_GetCurrentTime();
    if (t == -1) {
        Q_strncpyz(timebuf, "Time error!", 0x14);
    } else {
        time_t tt = (time_t)t;
        strftime(timebuf, 0x14, "%Y-%m-%d %H:%M:%S", localtime(&tt));
    }

    args = Q_SayConcatArgs(logArg + 1);
    memset(name, 0, sizeof(name));
    if (ent && CLIENT(ent)) DecolorString(CL_NETNAME(CLIENT(ent)), name);
    who = name[0] ? name : "console";

    if (ent && CLIENT(ent)) { slot = SLOT(ent); guid = G_NITMOD_AccountGuid(slot); }
    else                    { slot = -1;        guid = "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX"; }

    fmt = !Q_stricmp(what, "attempted") ? "%s [%2i] [%s '%s']: %s \"%s\"\n"
                                        : "%s [%2i] [%s '%s']: %s %s\n";
    Com_sprintf(line, sizeof(line), fmt, timebuf, slot, guid, who, what, args);
    trap_FS_Write(line, (int)strlen(line), f);
    trap_FS_FCloseFile(f);
}

/* Reconstruit depuis GetUserPointer (@002e3fa0) : fiche d'admin du joueur, erreur fatale si impossible */

adminUser_t *GetUserPointer(gentity_t *ent)
{
    if (!adminSystemEnabled) G_Error("GetUserPointer() AdminSystem disabled\n");
    if (ent && CLIENT(ent)) return ENT_USER(ent);
    G_Error("GetUserPointer() Entity is not valid\n");
    return NULL;
}
