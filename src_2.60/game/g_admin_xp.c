/* G_ResetXP (@001e05f0 + part.1 @001df190), G_shrubbot_resetxp (@001cd750), G_shrubbot_resetmyxp (@001cc470),
   G_shrubbot_give (@001cd2d0), nitmod 2.3.5 x86_64. Verifie Ghidra. Signature (ent, skiparg) ; ent == NULL = console.
   G_ResetXP : client+0xc54 -> sess.rank ; +0xbfc..+0xc14 -> sess.skillpoints[7] ; +0xc38..+0xc50 -> sess.skill[7]
     (ordre skillpoints, startskillpoints, startxptotal, skill, rank de l'original = ordre ET) ;
     +0xf0 = ps.stats[STAT_XP] ; +0x110 = ps.persistant[PERS_SCORE] ; +0x3d4 = ps.weapons[0] ; +0x190 = ps.ammo ;
     +0x290 = ps.ammoclip (les 4 derniers verifies par offsetof dans le projet, cf. assertions).
     startxptotal / startskillpoints NE sont PAS remis a zero (l'original ne le fait pas, contrairement a
     ResetXPComplete du portage). Le test "g_war hors 1..4" est un test non signe (comme g_client.c:715).
     NITMOD_SetSnapshotXP(0) remplace l'ecriture directe de stats[STAT_XP] : le projet decoupe l'XP en 2 stats.
     SetWolfSpawnWeapons : Ghidra montre un 2e argument (1), le projet n'en a qu'un (deduit : non pertinent).
   resetmyxp : G_ResetXP apparait sans argument dans Ghidra (perdu), deduit = ent.
   give : ExecGive est remplace par G_NITMOD_ExecGive du portage (NON compare a ExecGive @0016e200 dans ce lot).
     DAT_0034d7a0 = chaine vide (deduit). Quirk repris : "resetxp" lit la raison avec ConcatArgs, pas Q_SayConcatArgs. */
#include <stddef.h>
#include <string.h>
#include "g_local.h"
#include "nitmod_xp_snapshot.h"
#include "g_nitmod_restrictions.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int arg);
char *ConcatArgs(int start);

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(gclient_t, ps.ammo) == 0x190, "ps.ammo");
_Static_assert(offsetof(gclient_t, ps.ammoclip) == 0x290, "ps.ammoclip");
_Static_assert(offsetof(gclient_t, ps.weapons) == 0x3d4, "ps.weapons");
_Static_assert(offsetof(gclient_t, ps.persistant) == 0x110, "ps.persistant");
_Static_assert(offsetof(gclient_t, ps.stats) + 8 * sizeof(int) == 0xf0 && STAT_XP == 8, "ps.stats[STAT_XP]");
#endif

void G_ResetXP(gentity_t *ent)
{
    gclient_t *cl;
    int ammo[MAX_WEAPONS], clip[MAX_WEAPONS];

    if (!ent || !ent->client) return;
    cl = ent->client;
    cl->sess.rank = 0;
    memset(cl->sess.skillpoints, 0, sizeof(cl->sess.skillpoints));
    memset(cl->sess.skill, 0, sizeof(cl->sess.skill));
    G_CalcRank(cl);
    NITMOD_SetSnapshotXP(&cl->ps, 0);
    cl->ps.persistant[PERS_SCORE] = 0;
    if ((unsigned int)G_NITMOD_ConfiguredWarMode() - 1u >= 4u) {
        cl->ps.weapons[0] = 0;
        memcpy(ammo, cl->ps.ammo, sizeof(ammo));
        memcpy(clip, cl->ps.ammoclip, sizeof(clip));
        SetWolfSpawnWeapons(cl);
        memcpy(cl->ps.ammo, ammo, sizeof(ammo));
        memcpy(cl->ps.ammoclip, clip, sizeof(clip));
    }
    ClientUserinfoChanged((int)(ent - g_entities));
}

int G_shrubbot_resetxp(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64], idx;
    const char *reason, *sep, *from;
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!resetxp [name|slot#] [reason]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    reason = ConcatArgs(skiparg + 2);
    if (ClientNumbersFromString(name, matches) != 1) {
        G_MatchOnePlayer(matches, buf, 0x400);
        G_shrubbot_print(ent, va("^1resetxp: %s\n", buf));
        return 0;
    }
    idx = matches[0];
    t = &g_entities[idx];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
        G_shrubbot_print(ent, "^1resetxp error: ^9Specified player has a higher ^7 admin level than you.\n");
        return 0;
    }
    G_ResetXP(t);
    trap_SendServerCommand(-1, va("cpm \"^xresetxp: ^9XP has been reset for player ^7%s\"", t->client->pers.netname));
    if (ent && (int)(ent - g_entities) == idx) return 1;
    if (*reason == '\0') { sep = ""; reason = ""; } else sep = "^7 because:\n";
    from = ent ? ent->client->pers.netname : "^3SERVER CONSOLE";
    trap_SendServerCommand(idx, va("chat \"^xresetxp ^7%s ^9has reset your XP %s%s\" -2", from, sep, reason));
    return 1;
}

int G_shrubbot_resetmyxp(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (!ent || !ent->client) return 0;
    G_ResetXP(ent);
    trap_SendServerCommand(-1, va("cpm \"^xresetmyxp: ^9XP has been reset for player ^7%s\"", ent->client->pers.netname));
    G_shrubbot_print(ent, "^xresetmyxp: ^7you have reset your XP\n");
    return 1;
}

int G_shrubbot_give(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64];
    const char *item, *a1, *a2;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!give [name|slot#] [item] [args]^7\n");
        return 0;
    }
    if ((unsigned int)G_NITMOD_ConfiguredWarMode() - 1u < 4u) {
        G_shrubbot_print(ent, "^1give error: ^9Not allowed during panzerwar/sniperwar !^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    item = Q_SayConcatArgs(skiparg + 2);
    a1 = Q_SayConcatArgs(skiparg + 3);
    a2 = Q_SayConcatArgs(skiparg + 4);
    if (ClientNumbersFromString(name, matches) == 1) {
        G_NITMOD_ExecGive(&g_entities[matches[0]], item, a1 ? a1 : "", a2 ? a2 : "");
        return 1;
    }
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1give %s\n", buf));
    return 0;
}
