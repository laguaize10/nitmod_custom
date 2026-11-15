/* Commandes d'utilisateurs : G_shrubbot_userdelete (@001ce110), userinfo (@001da4c0), useredit (@001d7db0),
   nitmod 2.3.5 x86_64. Signature : (ent, skiparg) ; ent == NULL pour la console.
   Le "UserID" est le court GUID : les 8 derniers caractères du GUID (user->guid + 24). */
#include <stdlib.h>
#include <string.h>
#include "g_local.h"
#include "g_admin_types.h"
extern adminUser_t *Users[];      /* g_admin_globals.c */
extern char bigTextBuffer[];      /* g_admin_globals.c */



#define ENT_CLIENT(e)   ((char *)(e)->client)


int  KnownPrivilege(const char *s);                         /* g_admin_levedit.c : commande ou flag connu */
int  nitrox_LevelExists(int n);
adminLevel_t *nitrox_LevelPointer(int n);
void nitrox_LoadUsers(void);
void nitrox_SaveSingleUser(adminUser_t *u, int mode);       /* mode 0 = supprimer, 1 = ajouter, 2 = mettre à jour */
void nitrox_SetAdminPermissions(void *user);                /* g_admin_flags.c */
void nitrox_SetAdminCommandPermissions(void *user);         /* non trouvé dans le dépôt : à vérifier (cf. g_admin_perms.c) */
int  nitrox_GetTokenForString(const char *s);               /* g_admin_gperf.c : jeton gperf d'un mot (0x117 si inconnu) */
int Nit_RemoveWordInString(char *s, const char *word);     /* non lu */
int  Nit_SecureShrubEnabled(void);                          /* non lu */
void Nit_SecureShrubError(gentity_t *ent, const char *cmd); /* non lu */
long G_GetCurrentTime(void);                                /* g_admin_check.c */
void G_shrubbot_duration(unsigned int seconds, char *buf, int size);   /* g_admin_bansave.c */
void nitrox_bigBufferPrint(gentity_t *ent);                 /* non lu */

static int SecureDenied(gentity_t *ent, const char *cmd)
{
    if (ent && Nit_SecureShrubEnabled() != 0 && *(int *)(ENT_CLIENT(ent) + 0xf34) == 0) {
        Nit_SecureShrubError(ent, cmd);
        return 1;
    }
    return 0;
}

static int FindUser(const char *id)
{
    int i;
    for (i = 0; Users[i]; i++)
        if (Q_stricmp(id, Users[i]->guid + 24) == 0) return i;
    return -1;
}

/* ajoute au tampon ; console : texte sans couleurs, tampon vidé dès que la ligne ferait dépasser 0xef caractères */
static void BufAppend(gentity_t *ent, const char *msg)
{
    char tmp[1024];
    if (ent) { Q_strcat(bigTextBuffer, 100000, msg); return; }
    DecolorString(msg, tmp);
    if (strlen(tmp) + strlen(bigTextBuffer) > 0xef) {
        G_shrubbot_print(NULL, bigTextBuffer);
        bigTextBuffer[0] = '\0';
    }
    Q_strcat(bigTextBuffer, 100000, tmp);
}

/* ---- userdelete [UserID] : la condition "skiparg < argc" est celle de l'original ---- */
int G_shrubbot_userdelete(gentity_t *ent, int skiparg)
{
    char id[16];
    int i;

    if (SecureDenied(ent, "userdelete")) return 0;
    if (Q_SayArgc() <= skiparg) { G_shrubbot_print(ent, "^9usage: ^g!userdelete [UserID]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, id, 9);
    i = FindUser(id);
    if (i < 0) { G_shrubbot_print(ent, va("^1userdelete error: ^9Unknown UserID : ^g%s^7\n", id)); return 0; }
    nitrox_SaveSingleUser(Users[i], 0);
    G_shrubbot_print(ent, va("^xuserdelete: ^9User ^7%s ^9(UserID ^g%s^9) successfully deleted from database^7\n", Users[i]->name, id));
    G_Printf("Reloading users from database...\n");
    nitrox_LoadUsers();
    return 0;                                   /* renvoie 0 même en cas de succès, comme l'original */
}

/* ---- userinfo [UserID] : exactement 8 caractères (les suivants sont ignorés à la saisie) ---- */
int G_shrubbot_userinfo(gentity_t *ent, int skiparg)
{
    char id[16], dur[64];
    int i;
    adminUser_t *u;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!userinfo [userID]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, id, 9);
    if (strlen(id) != 8) {
        G_shrubbot_print(ent, "^1userinfo error: ^9UserID must be 8 chars long. (Extra chars will be ignored)^7\n");
        return 0;
    }
    i = FindUser(id);
    if (i < 0) { G_shrubbot_print(ent, va("^1userinfo error: ^9Unknown UserID (^g%s^9)^7\n", id)); return 0; }
    u = Users[i];

    bigTextBuffer[0] = '\0';
    BufAppend(ent, va("^9Name:   ^g%s\n", u->name));
    BufAppend(ent, va("^9Level:  ^g%d\n", u->level->level));
    BufAppend(ent, va("^9NGUID:  ^g%s\n", u->guid));
    BufAppend(ent, va("^9UserID: ^g%s\n", u->guid + 24));
    BufAppend(ent, va("^9IP:     ^g%s\n", u->ip));
    BufAppend(ent, va("^9MAC:    ^g%s\n", u->mac));
    if (u->gtext[0])  BufAppend(ent, va("^9GText:  ^g%s\n", u->gtext));
    if (u->gsound[0]) BufAppend(ent, va("^9GSound: ^g%s\n", u->gsound));
    if (u->cmds[0])   BufAppend(ent, va("^9Flags:  ^g%s\n", u->cmds));
    if (u->timestamp != 0) {
        G_shrubbot_duration((unsigned)(G_GetCurrentTime() - u->timestamp), dur, 0x40);
        BufAppend(ent, va("^xSeen:   ^g%s ago.\n", dur));
    }
    if (!ent)                              G_shrubbot_print(NULL, bigTextBuffer);
    else if (strlen(bigTextBuffer) > 1000) nitrox_bigBufferPrint(ent);
    else                                   G_shrubbot_print(ent, bigTextBuffer);
    return 1;
}

/* ---- useredit [UserID] [grant|revoke|gtext|gsound|level] [args] ---- */
#define USEREDIT_USAGE "^9usage: ^g!useredit [UserID] [grant|revoke|level|gtext|gsound] [args]^7\n"

static void Commit(adminUser_t *u)
{
    nitrox_SaveSingleUser(u, 2);
    nitrox_SetAdminPermissions(u);
    nitrox_SetAdminCommandPermissions(u);      /* dans l'original : recalcul de cmdPerm inline (même logique) */
}

/* le jeton du privilège est-il déjà dans la chaîne de flags/commandes de l'utilisateur ? (comparaison par jeton gperf) */
static int HasToken(adminUser_t *u, const char *arg)
{
    char *p = u->cmds, *tok;
    int t = nitrox_GetTokenForString(arg);
    while ((tok = COM_ParseExt(&p, 0)) != NULL && tok[0])
        if (nitrox_GetTokenForString(tok) == t) return 1;
    return 0;
}

static int CheckPrivilegeArg(gentity_t *ent, const char *arg)
{
    if (arg[0] == '\0') { G_shrubbot_print(ent, "^1useredit error: ^9No command/privilege specified\n"); return 0; }
    if (!KnownPrivilege(arg)) {
        G_shrubbot_print(ent, va("^1useredit error: ^9Unknown command/privilege : ^g'%s'\n", arg));
        return 0;
    }
    return 1;
}

int G_shrubbot_useredit(gentity_t *ent, int skiparg)
{
    char id[16], act[16], arg[24], tmp[0x400];
    int idx, n;
    adminUser_t *u;
    const char *s;

    if (SecureDenied(ent, "useredit")) return 0;
    if (skiparg + 2 >= Q_SayArgc()) { G_shrubbot_print(ent, USEREDIT_USAGE); return 0; }
    Q_SayArgv(skiparg + 1, id, 9);
    Q_SayArgv(skiparg + 2, act, 0x10);
    Q_SayArgv(skiparg + 3, arg, 0x14);

    idx = FindUser(id);
    if (idx < 0) { G_shrubbot_print(ent, va("^1useredit error: ^9Unknown UserID : ^g%s^7\n", id)); return 0; }
    u = Users[idx];

    if (Q_stricmp(act, "grant") == 0) {
        if (!CheckPrivilegeArg(ent, arg)) return 0;
        if (HasToken(u, arg)) {
            G_shrubbot_print(ent, va("^1useredit error: ^9Acces to ^g'%s' ^9already granted to user ^7'%s'\n", arg, u->name));
            return 0;
        }
        Q_strcat(u->cmds, 0x400, " ");                       /* DAT_0033fa32 = " " (déduit) */
        Q_strcat(u->cmds, 0x400, arg);
        Commit(u);
        G_shrubbot_print(ent, va("^xuseredit: ^9Acces to ^g'%s' ^9successfully granted to user ^7'%s'\n", arg, u->name));
        return 1;
    }
    if (Q_stricmp(act, "revoke") == 0) {
        if (!CheckPrivilegeArg(ent, arg)) return 0;
        if (!HasToken(u, arg)) {
            G_shrubbot_print(ent, va("^1useredit error: ^9Acces to ^g'%s' ^9already revoked to user ^7'%s'\n", arg, u->name));
            return 0;
        }
        Nit_RemoveWordInString(u->cmds, va(" %s", arg));     /* DAT_0032cdbc = " %s" (relevé dans le binaire) */
        Commit(u);
        G_shrubbot_print(ent, va("^xuseredit: ^9Acces to ^g'%s' ^9successfully revoked to user ^7'%s'\n", arg, u->name));
        return 1;
    }
    if (Q_stricmp(act, "gtext") == 0) {                      /* DAT_00330f03 = "gtext" (déduit de l'usage) */
        s = Q_SayConcatArgs(skiparg + 3);
        if (!s) { G_shrubbot_print(ent, "^1useredit error: ^9No ^ggreeting ^9specified^7\n"); return 0; }
        Q_strncpyz(u->gtext, s, 0x400);
        Commit(u);
        G_shrubbot_print(ent, va("^xuseredit : ^gGreeting text ^9has been modified for user ^7%s ^9: '^g%s^9'^7\n", u->name, u->gtext));
        return 1;
    }
    if (Q_stricmp(act, "gsound") == 0) {
        Q_SayArgv(skiparg + 3, tmp, 0x400);
        Q_strncpyz(u->gsound, tmp, 0x400);
        Commit(u);
        G_shrubbot_print(ent, va("^xuseredit : ^gGreeting sound ^9has been modified for user ^7%s ^9: '^g%s^9'^7\n", u->name, u->gsound));
        return 1;
    }
    if (Q_stricmp(act, "level") == 0) {
        if (!Q_SayArgv(skiparg + 3, tmp, 0xc)) { G_shrubbot_print(ent, "^1useredit error: ^9no level specified\n"); return 0; }
        n = (int)strtol(tmp, NULL, 10);
        if (!nitrox_LevelExists(n)) { G_shrubbot_print(ent, "^1useredit error: ^9unknown level\n"); return 0; }
        u->level = nitrox_LevelPointer(n);
        Commit(u);
        G_shrubbot_print(ent, va("^xuseredit : ^7%s^9's level set to ^g%d^9^7\n", u->name, u->level->level));
        return 1;
    }
    G_shrubbot_print(ent, va("^1useredit error: ^9Unknown action^7\n"));
    G_shrubbot_print(ent, USEREDIT_USAGE);
    return 0;
}
