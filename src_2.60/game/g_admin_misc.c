/* Commandes diverses : G_shrubbot_delrecords (@001d0ed0), banguid (@001d75e0), nitmod 2.3.5 x86_64. Verifie Ghidra.
   (listplayers @001d93b0 : en bas.) Signature : (ent, skiparg) ; ent == NULL pour la console.
   Deduit : expires = duree - 0x386a4c20 + now (constante de l'original) ; guid des clients connectes lu par G_NITMOD_AccountGuid. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_local.h"
#include "g_nitmod_accounts.h"
#include "g_admin_ban.h"
#include "g_admin_types.h"
extern adminUser_t *Users[];      /* g_admin_globals.c */
extern banEntry_t *Bans[];        /* g_admin_globals.c */
extern vmCvar_t n_mapRecords;     /* g_admin_globals.c */

#ifndef NITMOD_TIME_EPOCH
#define NITMOD_TIME_EPOCH 0x386a4c20
#endif

int nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito);
void nitrox_SQLite_ClearAllMapRecords(void);
int nitrox_SQLite_ClearMapRecords(const char *map);
banEntry_t *AllocBan(int arg);
void nitrox_SaveSingleBan(banEntry_t *b, int mode);

void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac);
int  G_shrubbot_mute_check_part6(const char *guid, const char *mac);
extern int adminSystemEnabled;

/* delrecords [map_name|DELETEALL] : renvoie 1 dans tous les cas sauf l'usage */
int G_shrubbot_delrecords(gentity_t *ent, int skiparg)
{
    char map[64];
    const char *msg;

    if (n_mapRecords.integer == 0) {
        G_shrubbot_print_chat(ent, "^xdelrecords: ^gSorry, map records are not enabled.");
        return 1;
    }
    if (Q_SayArgc() <= skiparg + 1) { G_shrubbot_print(ent, "^9usage: ^g!delrecord [map_name|DELETEALL]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, map, 0x40);
    if (strcmp(map, "DELETEALL") == 0) {                    /* sensible a la casse */
        nitrox_SQLite_ClearAllMapRecords();
        msg = va("^xdelrecords: ^9Sucessfully deleted all map records^7\n");
    } else if (nitrox_SQLite_ClearMapRecords(map)) {
        msg = va("^xdelrecords: ^9Map records for ^g%s^9 successfully deleted from database^7\n", map);
    } else {
        msg = va("^9delrecords : ^9map records not found for '^g%s^9'\n", map);
    }
    G_shrubbot_print(ent, msg);
    return 1;
}

/* banguid [userID] [seconds] [reason] : bannit une fiche d'utilisateur par son UserID (guid + 24) */
int G_shrubbot_banguid(gentity_t *ent, int skiparg)
{
    char id[48], secs[8], ipbuf[48], when[0x400];
    int permban = nitrox_CheckPermission(ent, 7), noreason = nitrox_CheckPermission(ent, 5);
    int need, mult = 1, duration, i, n, idx = -1;
    long v;
    time_t now;
    const char *reason;
    adminUser_t *u;
    banEntry_t *b;

    if (time(&now) == 0) return 0;
    need = (permban && noreason) ? skiparg + 2 : (permban || noreason) ? skiparg + 3 : skiparg + 4;
    if (Q_SayArgc() < need) { G_shrubbot_print(ent, "^9usage: ^g!banguid [guid] [seconds] [reason]\n"); return 0; }

    Q_SayArgv(skiparg + 1, id, 0x24);
    Q_SayArgv(skiparg + 2, secs, 7);
    if (secs[0]) {                                          /* suffixe w/d/h/m (sinon secondes) */
        size_t last = strlen(secs) - 1;
        char c = secs[last];
        if ((unsigned char)(c - '0') > 9) {
            mult = (c == 'w') ? 604800 : (c == 'd') ? 86400 : (c == 'h') ? 3600 : (c == 'm') ? 60 : 1;
            secs[last] = '\0';
        }
    }
    v = strtol(secs, NULL, 10);
    if ((int)v < 1) {
        if (!permban) { G_shrubbot_print(ent, "^1banguid error: ^9seconds must be a positive integer\n"); return 0; }
        reason = Q_SayConcatArgs(skiparg + 2);              /* ban permanent : la raison commence a l'argument 2 */
        duration = 0;
    } else {
        duration = mult * (int)v;
        reason = Q_SayConcatArgs(skiparg + 3);
    }

    for (i = 0; Users[i]; i++)
        if (Q_stricmp(id, Users[i]->guid + 24) == 0) { idx = i; break; }
    for (i = 0; Bans[i]; i++)                               /* doublon teste meme si la fiche n'existe pas, comme l'original */
        if (Q_stricmp(id, Bans[i]->guid + 24) == 0) { G_shrubbot_print(ent, "^1banguid error: ^9Player already banned.\n"); return 0; }
    if (idx < 0) { G_shrubbot_print(ent, "^1banguid error: ^9Player not found.\n"); return 0; }
    u = Users[idx];

    if (ent && ent->client && nitrox_GetAdminLevel(ent, 0) < u->level->level) {
        G_shrubbot_print(ent, "^1banguid error: ^9Specified player has a higher admin level than you do.\n");
        return 0;
    }
    if (Q_stricmp(u->ip, "localhost") == 0 || Q_stricmp(u->ip, "127.0.0.1") == 0) {
        G_shrubbot_print(ent, va("^1banguid error: ^9Cannot ban local players (IP: %s).\n", u->ip));
        return 0;
    }

    b = AllocBan(1);
    if (!b) return 0;
    Q_strncpyz(b->name, u->name, 0x24);
    Q_strncpyz(b->guid, u->guid, 0x21);
    Q_strncpyz(b->mac, u->mac, 0x12);
    for (n = 0; n < 0x24 && u->ip[n] && u->ip[n] != ':'; n++) ipbuf[n] = u->ip[n];   /* IP sans le port */
    ipbuf[n] = '\0';
    Q_strncpyz(b->ip, ipbuf, 0x12);
    strftime(b->made, 0x32, "%m/%d/%y %H:%M:%S", localtime(&now));
    Q_strncpyz(b->banner, ent ? ent->client->pers.netname : "console", 0x24);
    b->expires = duration ? duration - NITMOD_TIME_EPOCH + (int)now : 0;
    Q_strncpyz(b->reason, reason[0] ? reason : "banned by admin", 0x400);
    for (n = 0; Bans[n]; n++) ;
    nitrox_SaveSingleBan(b, 1);
    Bans[n] = b;

    G_shrubbot_print(ent, va("banguid: %s^7 is now banned\n", b->name));
    if (duration == 0) Q_strncpyz(when, "PERMANENTLY", 0x400);
    else               Com_sprintf(when, 0x400, "for %i seconds", duration);
    for (i = 0; i < level.numConnectedClients; i++) {       /* ejecte les clients connectes avec ce GUID */
        int cn = level.sortedClients[i];
        const char *g = G_NITMOD_AccountGuid(cn);
        if (g && Q_stricmp(b->guid, g) == 0)
            trap_DropClient(cn, va("You have been banned %s, Reason: %s", when, reason[0] ? reason : "banned by admin"), 0);
    }
    return 1;
}

/* ---- listplayers (@001d93b0) : verifie Ghidra. Signature reelle (ent) seul ; la table passe (ent, skiparg), sans effet.
   Couleur du slot : "1" (DAT_00337663, deduit) si mute, "g" (DAT_0034dee0, releve dans le binaire) sinon.
   Projet : sess.muted a la place de client+0xbf8 ; guid/mac par FillConnInfo a la place de client+0x620 / +0xafc. ---- */
static int SlotMuted(int idx)
{
    char guid[0x21], ip[0x10], mac[0x12];
    if (level.clients[idx].sess.muted) return 1;
    if (!adminSystemEnabled) return 0;
    FillConnInfo(&g_entities[idx], guid, ip, mac);
    return G_shrubbot_mute_check_part6(guid, mac) != 0;
}

static int TeamMembers(int team)
{
    int i, n = 0;
    for (i = 0; i < level.numConnectedClients; i++)
        if (level.clients[level.sortedClients[i]].sess.sessionTeam == team) n++;
    return n;
}

static void ListTeam(gentity_t *ent, int team, const char *header)
{
    int i;
    if (TeamMembers(team) == 0) return;
    G_shrubbot_print(ent, header);
    for (i = 0; i < level.numConnectedClients; i++) {
        int idx = level.sortedClients[i];
        if (level.clients[idx].sess.sessionTeam != team) continue;
        G_shrubbot_print(ent, va(" ^%s%2i ^9| ^g%-2i ^9| ^7%s\n", SlotMuted(idx) ? "1" : "g",
                                 idx, nitrox_GetAdminLevel(&g_entities[idx], 1), level.clients[idx].pers.netname));
    }
}

int G_shrubbot_listplayers(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (level.numConnectedClients < 1) { G_shrubbot_print(ent, "^9No players connected\n"); return 0; }
    G_shrubbot_print(ent, "^9  # | L  | NAME                                  \n");
    ListTeam(ent, TEAM_AXIS, "^9----------------------^_AXIS^9-----------------------\n");
    ListTeam(ent, TEAM_ALLIES, "^9---------------------^4ALLIES^9----------------------\n");
    ListTeam(ent, TEAM_SPECTATOR, "^9-------------------^xSPECTATORS^9--------------------\n");
    G_shrubbot_print(ent, "^9-------------------------------------------------\n");
    G_shrubbot_print(ent, "^9Info : ^gred slot# = player muted\n");
    G_shrubbot_print(ent, va("^x%d ^9players connected\n", level.numConnectedClients));
    return 1;
}
