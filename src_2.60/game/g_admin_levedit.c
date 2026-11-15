/* Commande d'admin : G_shrubbot_leveledit (@001d6d00), nitmod 2.3.5 x86_64 (commande "levedit").
   Signature : (ent, skiparg) ; ent == NULL pour la console ; renvoie 1 si la commande a abouti.
   Contient aussi KnownPrivilege et Nit_SecureShrubError (@00217b20). */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"

#define SLOT(e) ((e) ? (e)->s.clientNum : -1)

extern adminLevel_t *Levels[];       /* terminé par NULL */

int  AdminFlagCount(void);                         /* g_admin_flags.c */
const char *AdminFlagName(int i);                  /* g_admin_flags.c */
void nitrox_SaveDBFile_levels(void);
void nitrox_SetLevelPermissions(void *level);
void nitrox_SetLevelCommandPermissions(void *level);
char *Q_SayConcatArgs(int start);
int  Nit_RemoveWordInString(char *s, const char *word);   /* g_admin_dispatch.c */
void G_shrubbot_print(gentity_t *ent, const char *msg);    /* g_admin_print.c */

/* Vérifié Ghidra (@00217b20) ; le %s = nom de la commande est déduit (Ghidra n'affiche pas l'argument) */
void Nit_SecureShrubError(gentity_t *ent, const char *cmd)
{
    G_shrubbot_print(ent, va("^1%s error: ^9Secure Shrubbot Login is enabled on this server. \n ^9Log in using ^g/sslogin ^9and try again.^7\n", cmd));
}

#define LEVEDIT_USAGE "^9usage: ^g!levedit [level] [grant|revoke|name|gtext|gsound] [args]^7\n"

/* une commande du serveur (g_shrubbot_cmds) ou un flag (AdminPermissions) */
extern int G_extra_count(void);
extern const char *G_extra_name(int i);
int KnownPrivilege(const char *s)
{
    int i;
    for (i = 0; i < NUM_SHRUBBOT_CMDS; i++)
        if (Q_stricmp(g_shrubbot_cmds[i].keyword, s) == 0) return 1;
    for (i = 0; i < G_extra_count(); i++)
        if (Q_stricmp(G_extra_name(i), s) == 0) return 1;
    for (i = 0; i < AdminFlagCount(); i++)
        if (Q_stricmp(AdminFlagName(i), s) == 0) return 1;
    return 0;
}

int G_shrubbot_leveledit(gentity_t *ent, int skiparg)
{
    char a1[16], act[16], arg[24], tmp[0x400];
    int n, idx;
    adminLevel_t *l;
    const char *s;

    /* original : Nit_SecureShrubEnabled() && client+0xf34 == 0 (vérifié Ghidra) ; portage : G_NITMOD_SecureShrubAllowed */
    if (ent && !G_NITMOD_SecureShrubAllowed(SLOT(ent))) {
        Nit_SecureShrubError(ent, "levedit");
        return 0;
    }
    if (skiparg + 2 >= Q_SayArgc()) { G_shrubbot_print(ent, LEVEDIT_USAGE); return 0; }
    Q_SayArgv(skiparg + 1, a1, 0xc);
    n = (int)strtol(a1, NULL, 10);
    Q_SayArgv(skiparg + 2, act, 0x10);
    Q_SayArgv(skiparg + 3, arg, 0x14);

    for (idx = 0; Levels[idx] && Levels[idx]->level != n; idx++) ;
    if (!Levels[idx]) {
        G_shrubbot_print(ent, va("^1levedit error: ^9Unknown level : ^g%d^7\n", n));
        return 0;
    }
    l = Levels[idx];

    if (Q_stricmp(act, "grant") == 0) {
        if (arg[0] == '\0') { G_shrubbot_print(ent, "^1levedit error: ^9No command/privilege specified\n"); return 0; }
        if (!KnownPrivilege(arg)) {
            G_shrubbot_print(ent, va("^1levedit error: ^9Unknown command/privilege : ^g'%s'\n", arg));
            return 0;
        }
        if (strstr(l->cmds, arg) != NULL) {                  /* test de sous-chaîne, comme l'original */
            G_shrubbot_print(ent, va("^1levedit error: ^9Acces to ^g'%s' ^9already granted to level ^g%d\n", arg, l->level));
            return 0;
        }
        Q_strcat(l->cmds, 0x400, " ");                       /* DAT_0033fa32 = " " (déduit) */
        Q_strcat(l->cmds, 0x400, arg);
        G_shrubbot_print(ent, va("^xlevedit: ^9Acces to ^g'%s' ^9successfully granted to level ^g%d\n", arg, l->level));
        nitrox_SaveDBFile_levels();
        nitrox_SetLevelPermissions(l);
        nitrox_SetLevelCommandPermissions(l);
        return 1;
    }
    if (Q_stricmp(act, "revoke") == 0) {
        if (arg[0] == '\0') { G_shrubbot_print(ent, "^1levedit error: ^9No command/privilege specified\n"); return 0; }
        if (!KnownPrivilege(arg)) {
            G_shrubbot_print(ent, va("^1levedit error: ^9Unknown command/privilege : ^g'%s'\n", arg));
            return 0;
        }
        if (strstr(l->cmds, va(" %s", arg)) == NULL) {
            G_shrubbot_print(ent, va("^1levedit error: ^9Acces to ^g'%s' ^9already revoked to level ^g%d\n", arg, l->level));
            return 0;
        }
        Nit_RemoveWordInString(l->cmds, va(" %s", arg));     /* DAT_0032cdbc = " %s" (relevé dans le binaire) */
        G_shrubbot_print(ent, va("^xlevedit: ^9Acces to ^g'%s' ^9successfully revoked to level ^g%d\n", arg, l->level));
        nitrox_SaveDBFile_levels();
        nitrox_SetLevelPermissions(l);
        nitrox_SetLevelCommandPermissions(l);                /* l'original recalcule inline : équivalence déduite, non vérifiée Ghidra */
        return 1;
    }
    if (Q_stricmp(act, "name") == 0) {
        s = Q_SayConcatArgs(skiparg + 3);
        if (!s) { G_shrubbot_print(ent, "^1levedit error: ^9No ^gname ^9specified^7\n"); return 0; }
        Q_strncpyz(l->name, s, 0x24);                        /* au plus 0x23 caractères */
        G_shrubbot_print(ent, va("^xlevedit : ^gname ^9has been modified for level ^g%d ^9: '^g%s^9'^7\n", l->level, l->name));
        nitrox_SaveDBFile_levels();
        return 1;
    }
    if (Q_stricmp(act, "gtext") == 0) {                      /* DAT_00330f03 = "gtext" (déduit de l'usage) */
        s = Q_SayConcatArgs(skiparg + 3);
        if (!s) { G_shrubbot_print(ent, "^1levedit error: ^9No ^ggreeting ^9specified^7\n"); return 0; }
        Q_strncpyz(l->gtext, s, 0x400);                      /* au plus 0x3ff caractères */
        G_shrubbot_print(ent, va("^xlevedit : ^ggreeting ^9has been modified for level ^g%d ^9: '^g%s^9'^7\n", l->level, l->gtext));
        nitrox_SaveDBFile_levels();
        return 1;
    }
    if (Q_stricmp(act, "gsound") == 0) {
        Q_SayArgv(skiparg + 3, tmp, 0x400);
        Q_strncpyz(l->gsound, tmp, 0x400);
        G_shrubbot_print(ent, va("^xlevedit : ^gGreeting sound ^9has been modified for level ^g%d ^9: '^g%s^9'^7\n", l->level, l->gsound));
        nitrox_SaveDBFile_levels();
        return 1;
    }
    G_shrubbot_print(ent, va("^1levedit error: ^9Unknown action^7\n"));
    G_shrubbot_print(ent, LEVEDIT_USAGE);
    return 0;
}
