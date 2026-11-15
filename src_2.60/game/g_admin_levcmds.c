/* Commandes de niveaux : G_shrubbot_levlist (@001ceee0), levinfo (@001ccfc0), levadd (@001d8fa0),
   levdelete (@001d8c40), setlevel (@001d17b0), nitmod 2.3.5 x86_64.
   Signature : (ent, skiparg) ; ent == NULL pour la console ; renvoie 1 si la commande a abouti
   (sauf levadd et levdelete, qui renvoient 0 même en cas de succès, comme l'original). */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"
#include "g_nitmod_admin.h"

#define SLOT(e)       ((e) ? (e)->s.clientNum : -1)
#define CLIENT(e)     ((e)->client)
#define CL_NETNAME(c) ((c)->pers.netname)       /* original : client+0x5fc */

extern adminLevel_t *Levels[];       /* terminé par NULL */
extern adminUser_t  *Users[];        /* terminé par NULL */

int  nitrox_LevelExists(int n);
adminLevel_t *nitrox_LevelPointer(int n);
void nitrox_SaveDBFile_levels(void);
int  nitrox_LoadDBFile_levels(void);
void nitrox_LoadUsers(void);
void nitrox_SetLevelPermissions(void *level);
void nitrox_SetLevelCommandPermissions(void *level);
void nitrox_SQLite_MigrateUsers(int oldLevel, int newLevel);
void nitrox_SaveSingleUser(adminUser_t *u, int mode);
void nitrox_SetAdminPointers(gentity_t *ent, adminUser_t *user);
adminUser_t *AllocUser(void);
adminUser_t *GetUserPointer(gentity_t *ent);               /* g_admin_check.c */
int  nitrox_GetAdminLevel(gentity_t *ent, int arg);        /* g_admin_check.c */
void Nit_SecureShrubError(gentity_t *ent, const char *cmd);   /* g_admin_levedit.c */
void G_shrubbot_print(gentity_t *ent, const char *msg);    /* g_admin_print.c */
void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac);   /* g_admin_connect.c */

static int LevelCount(void) { int n = 0; while (Levels[n]) n++; return n; }

/* secure shrub (vérifié Ghidra pour levedit : Enabled() && client+0xf34 == 0) ; portage : G_NITMOD_SecureShrubAllowed.
   Même test dans levadd/levdelete : DEDUIT du brouillon, non relu dans Ghidra. */
static int SecureDenied(gentity_t *ent, const char *cmd)
{
    if (ent && !G_NITMOD_SecureShrubAllowed(SLOT(ent))) {
        Nit_SecureShrubError(ent, cmd);
        return 1;
    }
    return 0;
}

/* ---- levlist ---- */
int G_shrubbot_levlist(gentity_t *ent, int skiparg)
{
    int i;
    (void)skiparg;
    G_shrubbot_print(ent, "^xlevlist:\n^9LVL | NAME\n^9---------------------------------------\n");
    for (i = 0; Levels[i]; i++)
        G_shrubbot_print(ent, va(" ^g%2d ^9| ^g%s^7\n", Levels[i]->level, Levels[i]->name[0] ? Levels[i]->name : "^gNO_NAME"));
    G_shrubbot_print(ent, "^9---------------------------------------\n");
    G_shrubbot_print(ent, "^9Use ^g!levinfo [level] ^9for specific infos about a level.^7\n");
    return 1;
}

/* ---- levinfo ---- */
int G_shrubbot_levinfo(gentity_t *ent, int skiparg)
{
    char arg[16];
    int n;
    adminLevel_t *l;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!levinfo [level]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, arg, 0xc);
    n = (int)strtol(arg, NULL, 10);
    if (!nitrox_LevelExists(n)) { G_shrubbot_print(ent, "^1levinfo error: ^9Unknown level^7\n"); return 0; }
    l = nitrox_LevelPointer(n);
    G_shrubbot_print(ent, "^xlevinfo: ^9Level Informations\n");
    G_shrubbot_print(ent, va("^9Level : ^g%d\n", l->level));
    G_shrubbot_print(ent, va("^9Name  : ^g%s\n", l->name));
    G_shrubbot_print(ent, va("^9Flags :^g%s\n", l->cmds));
    G_shrubbot_print(ent, va("^9GText : ^g%s\n", l->gtext));
    G_shrubbot_print(ent, va("^9GSound: ^g%s\n", l->gsound));
    return 1;
}

/* ---- levadd ---- */
int G_shrubbot_levadd(gentity_t *ent, int skiparg)
{
    char arg[16];
    int n, i, count;
    adminLevel_t *l;

    if (SecureDenied(ent, "levadd")) return 0;
    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!levadd [level#]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, arg, 0xc);
    n = (int)strtol(arg, NULL, 10);
    for (i = 0; Levels[i]; i++) {
        if (Levels[i]->level == n) {
            G_shrubbot_print(ent, va("^1levadd error: ^9Level already exists : ^g%d^7\n", n));
            return 0;
        }
    }
    count = i;
    l = malloc(0xd68);                      /* l'original utilise malloc, pas AllocLevel : flags (+0xc2c) non initialisé,
                                               renseigné ensuite par nitrox_SetLevelPermissions */
    l->level = n;
    l->name[0] = l->cmds[0] = l->gtext[0] = l->gsound[0] = '\0';
    l->unk_c28 = 0;
    Levels[count] = l;
    G_shrubbot_print(ent, va("^xlevadd: ^9level ^7%d successfully added^7\n", n));
    nitrox_SaveDBFile_levels();
    nitrox_SetLevelPermissions(l);
    nitrox_SetLevelCommandPermissions(l);   /* brouillon : LevelCmdPerms, équivalent déduit */
    nitrox_LoadDBFile_levels();
    return 0;
}

/* ---- levdelete [level#] (MigrateUsersToLevel#) ---- */
int G_shrubbot_levdelete(gentity_t *ent, int skiparg)
{
    char a[16], b[24];
    int n, m = 0, count, i, migrated = 0;

    if (SecureDenied(ent, "levdelete")) return 0;
    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!levdelete [level#] (MigrateUsersToLevel#)^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, a, 0xc);
    Q_SayArgv(skiparg + 2, b, 0xc);
    n = (int)strtol(a, NULL, 10);
    count = LevelCount();

    if (!nitrox_LevelExists(n)) { G_shrubbot_print(ent, "^1levdelete error: ^9Unknown level^7\n"); return 0; }
    if (n == 0) { G_shrubbot_print(ent, "^1levdelete error: ^9Level ^70 ^gcan not be deleted!^7\n"); return 0; }
    if (count == 1) { G_shrubbot_print(ent, "^1levdelete error: ^9You can't delete the last level!^7\n"); return 0; }
    if (b[0] != '\0') {
        m = (int)strtol(b, NULL, 10);
        if (!nitrox_LevelExists(m)) { G_shrubbot_print(ent, "^1levdelete error: ^9Unknown level to migrate users to^7\n"); return 0; }
        if (n == m) {
            G_shrubbot_print(ent, "^1levdelete error: ^9You can't migrate users to the level you are about to delete^7\n");
            return 0;
        }
    }
    nitrox_LevelPointer(n)->unk_c28 = 1;                    /* niveau marqué comme supprimé (vérifié à la sauvegarde) */
    G_shrubbot_print(ent, va("^xlevdelete: ^9level ^7%d successfully deleted^7\n", n));
    for (i = 0; Users[i]; i++) {
        if (Users[i]->level->level == n) {
            Users[i]->level = nitrox_LevelPointer(m);
            migrated++;
        }
    }
    if (migrated) {
        nitrox_SQLite_MigrateUsers(n, m);
        G_shrubbot_print(ent, va("^xlevdelete: ^7%i ^gusers migrated to level ^7%i\n", migrated, m));
    }
    nitrox_SaveDBFile_levels();
    nitrox_LoadDBFile_levels();
    nitrox_LoadUsers();
    return 0;
}

/* ---- setlevel [name|slot#] [level] ---- */
int G_shrubbot_setlevel(gentity_t *ent, int skiparg)
{
    char name[48], arg[16], buf[1024], pname[36];
    char guid[0x21], ip[0x10], mac[0x12];
    int matches[64], lv, idx, nm, count, found = 0;
    gentity_t *t;
    gclient_t *cl;
    adminUser_t *u;

    if (skiparg + 2 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!setlevel [name|slot#] [level]\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    Q_SayArgv(skiparg + 2, arg, 0xc);
    lv = (int)strtol(arg, NULL, 10);

    if (!adminSystemEnabled) {
        /* système d'admin inactif : seuls les niveaux <= 0 passent (reproduit tel quel) */
        if (lv >= 1) { G_shrubbot_print(ent, "^1setlevel error: ^9you can't setlevel higher than your level\n"); return 0; }
        if (!nitrox_LevelExists(lv)) { G_shrubbot_print(ent, "^1setlevel error: ^9unknown level\n"); return 0; }
    } else if (ent) {
        int mine = 0;
        if (ent->nitmodAdminUser != NULL) mine = GetUserPointer(ent)->level->level;
        if (mine < lv) { G_shrubbot_print(ent, "^1setlevel error: ^9you can't setlevel higher than your level\n"); return 0; }
        if (!nitrox_LevelExists(lv)) { G_shrubbot_print(ent, "^1setlevel error: ^9unknown level\n"); return 0; }
    } else if (!nitrox_LevelExists(lv)) {
        G_shrubbot_print(NULL, "^1setlevel error: ^9unknown level\n");
        return 0;
    }

    nm = ClientNumbersFromString(name, matches);
    if (nm != 1) {
        G_NITMOD_MatchOnePlayerText(matches, nm, buf, sizeof(buf));   /* original : G_MatchOnePlayer @0016cb10 */
        G_shrubbot_print(ent, va("^1setlevel %s\n", buf));
        return 0;
    }
    idx = matches[0];
    t = &g_entities[idx];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
        G_shrubbot_print(ent, "^1setlevel error: ^9Specified player has a higher admin level than you.\n");
        return 0;
    }
    cl = CLIENT(t);
    FillConnInfo(t, guid, ip, mac);
    if (G_NITMOD_IsDemoClient(idx, trap_Cvar_VariableIntegerValue("sv_demoState"),
                              trap_Cvar_VariableIntegerValue("sv_demoClients"))) {
        G_shrubbot_print(ent, "^1setlevel error: ^9Player is a Demo Client\n"); return 0;
    }
    if (strlen(guid) != 0x20) { G_shrubbot_print(ent, "^1setlevel error: ^9Player has no or invalid NGUID\n"); return 0; }
    if (t->r.svFlags & SVF_BOT) { G_shrubbot_print(ent, "^1setlevel error: ^9Player is a Bot.\n"); return 0; }

    Q_strncpyz(pname, CL_NETNAME(cl), 0x24);
    for (count = 0; Users[count]; count++) {                /* toutes les fiches de ce GUID sont mises à jour */
        if (strcmp(Users[count]->guid, guid) == 0) {
            u = Users[count];
            u->level = nitrox_LevelPointer(lv);
            Q_strncpyz(u->name, pname, 0x24);
            nitrox_SaveSingleUser(u, 2);
            nitrox_SetAdminPointers(t, u);
            found = 1;
        }
    }
    if (!found) {                                           /* nouvelle fiche */
        u = AllocUser();
        u->level = nitrox_LevelPointer(lv);
        Q_strncpyz(u->name, pname, 0x24);
        Q_strncpyz(u->guid, guid, 0x21);
        Q_strncpyz(u->ip, ip, 0x12);
        Q_strncpyz(u->mac, mac, 0x12);
        nitrox_SaveSingleUser(u, 1);
        Users[count] = u;
        nitrox_SetAdminPointers(t, u);
    }
    trap_SendServerCommand(-1, va("cpm \"^xsetlevel: ^7%s^7^9's level set to ^x%d^7\" -1", CL_NETNAME(cl), lv));
    return 1;
}
