/* Commandes d'information : G_shrubbot_spec999 (@001cb950), about (@001cc990), admintest (@001ccf00), seen (@001d8830),
   nitmod 2.3.5 x86_64. Signature : (ent, skiparg) ; ent == NULL pour la console ; renvoie 1 si la commande a abouti.
   finger (@001d6410) et stats (@001d9c20) : PAS ENCORE PORTEES (champs gclient_t à identifier : classe, tirs/touches). */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"

#define SLOT(e) ((e)->s.clientNum)

int  nitrox_GetAdminLevel(gentity_t *ent, int arg);        /* g_admin_check.c */
adminUser_t *GetUserPointer(gentity_t *ent);               /* g_admin_check.c */
long G_GetCurrentTime(void);                               /* g_admin_check.c */
void G_shrubbot_print(gentity_t *ent, const char *msg);    /* g_admin_print.c */
void G_shrubbot_duration(unsigned int seconds, char *buf, int size);   /* g_admin_util.c */

/* !spec999 : passe en spectateur tout joueur connecté dont le ping est 999.
   VERIFIE Ghidra : client+0x5b0 == 2 (connecté), client+0xbc0 != 3 (pas déjà spectateur), client+0x468 == 999.
   DEDUIT : client+0x468 = ps.ping, DAT_0032cdbe = "s". */
int G_shrubbot_spec999(gentity_t *ent, int skiparg)
{
    int i;
    (void)ent; (void)skiparg;
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *t = &g_entities[i];
        gclient_t *cl = t->client;
        if (!cl || cl->pers.connected != CON_CONNECTED || cl->sess.sessionTeam == TEAM_SPECTATOR || cl->ps.ping != 999)
            continue;
        SetTeam(t, (char *)"s", qtrue, (weapon_t)-1, (weapon_t)-1, qfalse);
        trap_SendServerCommand(-1, va("cpm \"^xspec999: ^7%s ^9moved to spectators^7\" -1", cl->pers.netname));
    }
    return 1;
}

/* !about : DAT_00328a2c = "2.3.6" (relevé dans le binaire, selon le brouillon) */
#define NITMOD_VERSION "custom.1.0.2"

int G_shrubbot_about(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    G_shrubbot_print(ent, va("^9-- Mod informations\n"));
    G_shrubbot_print(ent, va(" ^9Version : ^7N^1!^7tmod ^g%s\n", NITMOD_VERSION));
    G_shrubbot_print(ent, va(" ^9Website : ^g%s \n", "clan-coast.fr/nitmod.php"));
    G_shrubbot_print(ent, va(" ^9Build : ^g%s %s\n", "linux-x86_64", __DATE__));
    G_shrubbot_print(ent, va(" ^9SQLite version : ^g%s\n", "3.35.5"));
    G_shrubbot_print(ent, va("^9-- Original N!tmod\n"));
    G_shrubbot_print(ent, va(" ^7N^1!^7trox^0*^9: ^gProject lead, programmer\n"));
    G_shrubbot_print(ent, va(" ^hN^7ico^h$^9: ^gProgrammer\n"));
    G_shrubbot_print(ent, va(" ^77Killer^9: ^gProgrammer\n"));
    G_shrubbot_print(ent, va("^9-- Custom version\n"));
    G_shrubbot_print(ent, va(" ^0La-^QC^xo^/@^rs^ET^9: ^gMaintainer, admin commands, visuals\n"));
    G_shrubbot_print(ent, va(" ^7ET^5c|^f#.^dJa^4y^9.#^9: ^gAuthor of JxAC (CCxAC)\n"));
    return 1;
}

/* !admintest : annonce le niveau (et le nom du niveau) de l'appelant. L'original ne vérifie pas que
   GetUserPointer renvoie non NULL (reproduit : plantage possible si le joueur n'a pas de fiche).
   DAT_0033093e = "(^g" (relevé dans le binaire, selon le brouillon). */
#define ADMINTEST_OPEN "(^g"

int G_shrubbot_admintest(gentity_t *ent, int skiparg)
{
    adminUser_t *user;
    const char *levelname, *open, *name, *close;
    (void)skiparg;

    if (!ent) {
        G_shrubbot_print(NULL, "^xadmintest: ^9you are on the console.^7\n");
        return 1;
    }
    user = GetUserPointer(ent);
    levelname = user->level->name;                          /* original : *(user+0x50) + 4 */
    if (levelname[0] == '\0') { open = ""; name = ""; close = "^7"; }
    else                      { open = ADMINTEST_OPEN; name = levelname; close = "^9)^7"; }
    trap_SendServerCommand(-1, va("chat \"^xadmintest: ^7%s ^9is a level ^x%d ^9user %s%s%s\" -2",
                                  ent->client->pers.netname, nitrox_GetAdminLevel(ent, 0), open, name, close));
    return 1;
}

extern adminUser_t *Users[];                /* terminé par NULL */
#define SEEN_MAX 0x10                       /* au plus 15 fiches affichées */

/* !seen [name] : cherche les fiches dont le nom nettoyé contient le motif ; en ligne -> "is online", sinon "il y a X".
   Le court GUID affiché est guid + 24 (les 8 derniers caractères). Brouillon, non relu dans Ghidra.
   Original : GUID du client lu à client+0xef4 ; portage : G_NITMOD_AccountGuid (équivalence déduite). */
int G_shrubbot_seen(gentity_t *ent, int skiparg)
{
    char pattern[48], clean[48], dur[1024];
    int i, j, found = 0;
    adminUser_t *u;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!seen [name]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, pattern, 0x24);

    for (i = 0; Users[i]; i++) {
        int online = 0;
        u = Users[i];
        SanitizeString(u->name, clean, qtrue);
        if (!strstr(clean, Q_strlwr(pattern))) continue;
        if (++found >= SEEN_MAX) continue;                 /* au-delà de 15, on compte sans afficher */

        for (j = 0; j < level.numConnectedClients; j++) {  /* pas de break : un GUID connecté deux fois s'affiche deux fois */
            const char *g = G_NITMOD_AccountGuid(level.sortedClients[j]);
            if (g && strcmp(g, u->guid) == 0) {
                G_shrubbot_print(ent, va("^xSeen : ^w%s ^g(%s) is online.\n", u->name, u->guid + 24));
                online = 1;
            }
        }
        if (online) continue;

        if (u->timestamp == 0) {
            G_shrubbot_print(ent, va("^xSeen: ^w%s ^g(%s) ???\n", u->name, u->guid + 24));
        } else {
            long now = G_GetCurrentTime();
            G_shrubbot_duration((unsigned)(now - u->timestamp), dur, sizeof dur);
            G_shrubbot_print(ent, va("^xSeen: ^w%s ^g(%s) %s ago.\n", u->name, u->guid + 24, dur));
        }
    }

    if (found == 0) {
        G_shrubbot_print(ent, va("^xSeen: ^gNo player found.\n"));
        return 1;
    }
    if (found < 0xf) {
        G_shrubbot_print(ent, va("^xSeen: ^g%d player(s) found.\n", found));
        return 1;
    }
    G_shrubbot_print(ent, va("^xSeen: ^g%d player(s) found.\n", 0xf));
    if (found != 0xf)
        G_shrubbot_print(ent, va("^xSeen: ^gToo many matches (%d). Please be more specific.\n", found));
    return 1;
}
