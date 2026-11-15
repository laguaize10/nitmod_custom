/* Commandes "fun" : G_shrubbot_disorient (@001d6140), orient (@001ce360), pants (@001d42d0), lol = !nade (@001d4e90),
   pip (@001d58a0), panzerwar (@001d33d0), nitmod 2.3.5 x86_64. Logique verifiee Ghidra.
   Champs du projet a la place des offsets en dur. Deduit : "-1" (DAT_003390bd), "1"/"0" (DAT_00337663/0032ab32), level.time (DAT_00dfc7f0).
   Signature : (ent, skiparg) ; ent == NULL pour la console. */
#include <stdlib.h>
#include <string.h>
#include "g_local.h"
#include "nitmod_lua_events.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito);

void Nit_GibAll(void);
int G_GentitiesAvailable(void);

#define CL(t) ((t)->client)

static int OnTeam(gentity_t *t) { return CL(t)->sess.sessionTeam == TEAM_AXIS || CL(t)->sess.sessionTeam == TEAM_ALLIES; }
static int Above(gentity_t *ent, gentity_t *t) { return ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0); }

static void MatchErr(gentity_t *ent, const char *cmd, int *matches)
{
    char buf[1024];
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1%s %s\n", cmd, buf));
}

int G_shrubbot_disorient(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!disorient [name|slot#]\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "disorient", matches); return 0; }
    t = &g_entities[matches[0]];
    if (Above(ent, t)) { G_shrubbot_print(ent, "^1disorient error: ^9Specified player has a higher admin level than you do.\n"); return 0; }
    if (!OnTeam(t)) { G_shrubbot_print(ent, "^1disorient error: ^9Player must be on a team\n"); return 0; }
    if (CL(t)->nitmodDisoriented) {
        G_shrubbot_print(ent, va("^1disorient error: ^7%s ^9is already disoriented\n", CL(t)->pers.netname));
        return 0;
    }
    CL(t)->nitmodDisoriented = qtrue;
    trap_SendServerCommand(-1, va("cpm \"^xdisorient: ^7%s ^9is disoriented\" -1", CL(t)->pers.netname));
    return 1;
}

/* orient : aucun controle de niveau ni d'equipe (comme l'original). Test "empoisonne" de l'original = bit 0x200000 de
   ps.eFlags (+0x68, offsets calcules), nomme EF_VIEWING_CAMERA dans le projet ; sens reel non tranche. */
int G_shrubbot_orient(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!orient [name|slot#]\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "orient", matches); return 0; }
    t = &g_entities[matches[0]];
    if (!CL(t)->nitmodDisoriented) {
        G_shrubbot_print(ent, va("^1orient error: ^7%s ^9is not disoriented\n", CL(t)->pers.netname));
        return 0;
    }
    if (CL(t)->ps.eFlags & EF_VIEWING_CAMERA) { G_shrubbot_print(ent, "^1orient error: ^9Can't orient poisoned players\n"); return 0; }
    CL(t)->nitmodDisoriented = qfalse;
    trap_SendServerCommand(-1, va("cpm \"^xorient: ^7%s ^9is no longer disoriented\"", CL(t)->pers.netname));
    return 1;
}

/* pants : bit 0x10000 de ps.eFlags = NITMOD_EF_STRIPPED (= EF_SPARE3) */
int G_shrubbot_pants(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64], i, count = 0;
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!pants [name|slot#|-1]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        for (i = 0; i < level.numNonSpectatorClients; i++) {
            t = &g_entities[level.sortedClients[i]];
            if (Above(ent, t)) continue;
            if (t->health > 0 && !(CL(t)->ps.eFlags & NITMOD_EF_STRIPPED)) { count++; CL(t)->ps.eFlags |= NITMOD_EF_STRIPPED; }
        }
        trap_SendServerCommand(-1, va("cpm \"^xpants: %d ^9players stripped^7\"", count));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) {
        G_MatchOnePlayer(matches, buf, 0x400);
        G_shrubbot_print(ent, va("^1pants error: ^7%s^7\n", buf));
        return 0;
    }
    t = &g_entities[matches[0]];
    if (Above(ent, t)) { G_shrubbot_print(ent, "^1pants error: ^9Specified player has a higher admin level than you do.^7\n"); return 0; }
    if (CL(t)->ps.eFlags & NITMOD_EF_STRIPPED) { G_shrubbot_print(ent, "^1pants error: ^9Player is already stripped^7\n"); return 0; }
    if (!OnTeam(t)) { G_shrubbot_print(ent, "^1pants error: ^9Player must be on a team^7\n"); return 0; }
    if (t->health == 0) { G_shrubbot_print(ent, "^1pants error: ^9Player must be alive^7\n"); return 0; }
    CL(t)->ps.eFlags |= NITMOD_EF_STRIPPED;
    trap_SendServerCommand(-1, va("cpm \"^xpants: ^7%s ^9was stripped^7\"", CL(t)->pers.netname));
    return 1;
}

extern void G_NITMOD_ForceWarModeRefresh(void);

/* !panzerwar 2/3 : rejoue le chargement d'armes officiel (SetWolfSpawnWeapons) sur les joueurs vivants, humains et bots */
static int PanzerwarRegrant(void)
{
    int i, n = 0, want;
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *e = &g_entities[i];
        gclient_t *c = e->client;
        if (!e->inuse || !c) continue;
        if (c->pers.connected != CON_CONNECTED || e->health <= 0) continue;
        if (c->sess.sessionTeam != TEAM_AXIS && c->sess.sessionTeam != TEAM_ALLIES) continue;
        memset(c->ps.ammoclip, 0, sizeof(c->ps.ammoclip));
        SetWolfSpawnWeapons(c);
        want = (trap_Cvar_VariableIntegerValue("g_war") == 1) ? WP_PANZERFAUST : (int)c->sess.playerWeapon;
        c->ps.weapon = COM_BitCheck(c->ps.weapons, want) ? want : WP_KNIFE;
        n++;
    }
    return n;
}

/* appele au chargement du jeu (g_nitmod_weapon_config.c) : g_panzerwarAuto = nombre de nouvelles maps avant retour automatique de g_war a 0 */
void G_PanzerwarApplyPending(void)
{
    char cur[MAX_QPATH], last[MAX_QPATH];
    int n;

    trap_Cvar_VariableStringBuffer("mapname", cur, sizeof(cur));
    trap_Cvar_VariableStringBuffer("g_panzerwarLast", last, sizeof(last));
    if (Q_stricmp(cur, last) == 0) return;   /* meme map (map_restart) : on ne compte pas */
    trap_Cvar_Set("g_panzerwarLast", cur);
    n = trap_Cvar_VariableIntegerValue("g_panzerwarAuto");
    if (n <= 0) return;
    n--;
    trap_Cvar_Set("g_panzerwarAuto", va("%d", n));
    if (n == 0 && trap_Cvar_VariableIntegerValue("g_war") == 1) {
        trap_Cvar_Set("g_war", "0");
        G_NITMOD_ForceWarModeRefresh();
        G_LogPrintf("panzerwar: automatically disabled\n");
    }
}

/* panzerwar [1|on|0|off|2|3] : 1/0 = prochaine map (1 se coupe seul apres cette map), 2/3 = immediat sur la map en cours */
int G_shrubbot_panzerwar(gentity_t *ent, int skiparg)
{
    char arg[56];
    const char *msg;
    int n;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage : ^g!panzerwar <mode>^7\n");
        G_shrubbot_print(ent, "^g 1 ^9= panzerwar ON for everyone on the next map, back to normal after that map^7\n");
        G_shrubbot_print(ent, "^g 0 ^9= panzerwar OFF (takes effect next map)^7\n");
        G_shrubbot_print(ent, "^g 2 ^9= panzerwar ON for everyone NOW, back to normal at the end of this map^7\n");
        G_shrubbot_print(ent, "^g 3 ^9= panzerwar OFF for everyone NOW (class weapons back)^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, arg, 0x24);
    if (Q_stricmp(arg, "2") == 0) {
        trap_Cvar_Set("g_war", "1");
        G_NITMOD_ForceWarModeRefresh();
        n = PanzerwarRegrant();
        trap_Cvar_Set("g_panzerwarAuto", "1");
        G_shrubbot_print(ent, va("^9panzerwar: ^g%d^9 player(s) updated.^7\n", n));
        trap_SendServerCommand(-1, "cpm \"^xpanzerwar: ^2Enabled now !\"");
        return 1;
    }
    if (Q_stricmp(arg, "3") == 0) {
        if (trap_Cvar_VariableIntegerValue("g_war") != 1) { G_shrubbot_print(ent, "^1panzerwar error: ^9Panzerwar is already disabled.^7\n"); return 0; }
        trap_Cvar_Set("g_war", "0");
        G_NITMOD_ForceWarModeRefresh();
        n = PanzerwarRegrant();
        trap_Cvar_Set("g_panzerwarAuto", "0");
        G_shrubbot_print(ent, va("^9panzerwar: ^g%d^9 player(s) updated.^7\n", n));
        trap_SendServerCommand(-1, "cpm \"^xpanzerwar: ^1Disabled now !\"");
        return 1;
    }
    if (Q_stricmp(arg, "1") == 0 || Q_stricmp(arg, "on") == 0) {
        if (trap_Cvar_VariableIntegerValue("g_war") == 1) { G_shrubbot_print(ent, "^1panzerwar error: ^9Panzerwar is already enabled.^7\n"); return 0; }
        trap_Cvar_Set("g_war", "1");
        trap_Cvar_Set("g_panzerwarAuto", "2");
        Nit_GibAll();   /* meme boucle G_Damage(..., 0x28, 0) que l'original */
        msg = "cpm \"^xpanzerwar: ^2Enabled !\"";
    } else if (Q_stricmp(arg, "0") == 0 || Q_stricmp(arg, "off") == 0) {
        if (trap_Cvar_VariableIntegerValue("g_war") != 1) { G_shrubbot_print(ent, "^1panzerwar error: ^9Panzerwar is already disabled.^7\n"); return 0; }
        trap_Cvar_Set("g_war", "0");
        trap_Cvar_Set("g_panzerwarAuto", "0");
        Nit_GibAll();
        msg = "cpm \"^xpanzerwar: ^1Disabled !\"";
    } else {
        return 0;
    }
    trap_SendServerCommand(-1, msg);
    return 1;
}

/* lol = !nade : G_createClusterNade(t, n, 1) de l'original = G_NITMOD_CreateClusterNade(t, n, qtrue) du projet */
int lol_flood_control;   /* date (ms) de la derniere !nade : 600 ms minimum entre deux */

#define NADE_TOO_MANY "^1nade error: ^9too many entities, use fewer nades or nade fewer players.^7\n"

int G_shrubbot_lol(gentity_t *ent, int skiparg)
{
    char name[48], num[16];
    int matches[64], n, i, count = 0, nades = 0;
    gentity_t *t;
    long v;

    if (level.time - lol_flood_control < 600) {
        G_shrubbot_print(ent, "^1nade error: ^9denied by entities overflow protection.^7\n");
        return 0;
    }
    lol_flood_control = level.time;

    /* nombre de nades : absent = 0 (lance 1 nade) ; <= 0 -> 1 ; max 16 */
    if (skiparg + 2 < Q_SayArgc()) {
        Q_SayArgv(skiparg + 2, num, 4);
        v = strtol(num, NULL, 10);
        nades = 1;
        if (v > 0) nades = (v < 17) ? (int)v : 16;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!nade [name|slot#|-1] [nades]^7\n"); return 0; }

    if (Q_stricmp(name, "-1") == 0) {
        if (G_GentitiesAvailable() - 2 * nades * level.numConnectedClients <= 0x3f) { G_shrubbot_print(ent, NADE_TOO_MANY); return 0; }
        for (i = 0; i < level.numNonSpectatorClients; i++) {
            t = &g_entities[level.sortedClients[i]];
            if (Above(ent, t)) continue;
            G_NITMOD_CreateClusterNade(t, 1, qtrue);         /* 1 nade quel que soit l'argument, comme l'original */
            count++;
        }
        trap_SendServerCommand(-1, va("cpm \"^xnade: ^7%d players naded^7\"", count));
        return 1;
    }
    n = ClientNumbersFromString(name, matches);
    if (n < 2) {
        if (n != 1) { MatchErr(ent, "nade", matches); return 0; }
        t = &g_entities[matches[0]];
        if (Above(ent, t)) { G_shrubbot_print(ent, "^1nade error: ^9Specified player has a higher admin level than you do.^7\n"); return 0; }
        if (CL(t)->sess.sessionTeam == TEAM_SPECTATOR) {
            G_shrubbot_print(ent, va("^1nade error: ^7%s ^9must be on a team to be naded^7\n", CL(t)->pers.netname));
            return 1;                                       /* renvoie 1 malgre l'erreur : comme l'original */
        }
        G_NITMOD_CreateClusterNade(t, nades ? nades : 1, qtrue);
        trap_SendServerCommand(-1, va("cpm \"^xnade: ^7%s ^9was naded^7\"", CL(t)->pers.netname));
        return 1;
    }
    if (G_GentitiesAvailable() - 3 * nades * n < 0x40) { G_shrubbot_print(ent, NADE_TOO_MANY); return 0; }
    for (i = 0; i < n; i++) {
        t = &g_entities[matches[i]];
        if (Above(ent, t)) {
            G_shrubbot_print(ent, va("^1nade error: ^7%s ^9has a higher admin level than you do.^7\n", CL(t)->pers.netname));
            continue;
        }
        if (!OnTeam(t)) {
            G_shrubbot_print(ent, va("^1nade error: ^7%s ^9must be on a team to be naded^7\n", CL(t)->pers.netname));
            continue;
        }
        G_NITMOD_CreateClusterNade(t, nades ? nades : 1, qtrue);
        trap_SendServerCommand(-1, va("cpm \"^xnade: ^7%s ^9was naded\"", CL(t)->pers.netname));
    }
    return 1;
}

/* G_MakePip (@0019f100) : l'original appelle nitrox_TempEventFromQueue(origin, 0x3d), absente du projet ; le portage encode
   l'evenement 61 par G_TempEntity + EV_NITMOD_LUA_FIRST + NITMOD_LuaEventEncode (repris de g_nitmod_admin.c).
   Verifie Ghidra/binaire : z - 6.0, angles2 = (18, 18, 0.5), 5000 et 6000. Non verifie : s.density = +0xf4 (frame = +0xb0 compte).
   Non repris : la reutilisation d'une entite de la file de 32 (derniere utilisation > 299 ms). */
void G_MakePip(gentity_t *ent)
{
    gentity_t *event = G_TempEntity(ent->r.currentOrigin, EV_NITMOD_LUA_FIRST);
    event->s.event = NITMOD_LuaEventEncode(61);
    VectorCopy(ent->r.currentOrigin, event->s.origin);
    event->s.origin[2] -= 6;
    VectorCopy(ent->r.currentAngles, event->s.angles);
    event->s.density = 5000;
    event->s.frame = 6000;
    VectorSet(event->s.angles2, 18, 18, 0.5f);
}

/* pip : pas de message d'usage (l'argument est lu meme s'il manque) */
int G_shrubbot_pip(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64], n, i, count = 0;
    gentity_t *t;

    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        for (i = 0; i < level.numNonSpectatorClients; i++) {
            t = &g_entities[level.sortedClients[i]];
            if (Above(ent, t)) continue;
            G_MakePip(t);
            count++;
        }
        trap_SendServerCommand(-1, va("cpm \"^xpip: %d ^9players pip'd^7\"", count));
        return 1;
    }
    n = ClientNumbersFromString(name, matches);
    if (n < 2) {
        if (n != 1) { MatchErr(ent, "pip", matches); return 0; }
        t = &g_entities[matches[0]];
        if (Above(ent, t)) { G_shrubbot_print(ent, "^1pip error: ^9Specified player has a higher admin level than you do.^7\n"); return 0; }
        if (!OnTeam(t)) { G_shrubbot_print(ent, "^1pip error: ^9Player must be on a team\n"); return 0; }
        G_MakePip(t);
        trap_SendServerCommand(-1, va("cpm \"^xpip: ^7%s ^9was pip'd^7\"", CL(t)->pers.netname));
        return 1;
    }
    for (i = 0; i < n; i++) {
        t = &g_entities[matches[i]];
        if (Above(ent, t)) {
            G_shrubbot_print(ent, va("^1pip error: ^7%s ^9has a higher admin level than you do.\n", CL(t)->pers.netname));
            continue;
        }
        if (!OnTeam(t)) {
            G_shrubbot_print(ent, va("^1pip error: ^7%s ^9must be on a team^7\n", CL(t)->pers.netname));
            continue;
        }
        G_MakePip(t);
        trap_SendServerCommand(-1, va("cpm \"^xpip: ^7%s ^9was pip'd^7\"", CL(t)->pers.netname));
    }
    return 1;
}

/* Original nitrox_CrazyGravityCmd @001cc830 (verifie Ghidra). */
void G_shrubbot_print_part_8(const char *msg);
int nitrox_CrazyGravityCmd(void *entv, int skiparg)
{
    gentity_t *ent = (gentity_t *)entv;
    char v[2];
    if (Q_SayArgc() > skiparg + 1) {
        Q_SayArgv(skiparg + 1, v, 2);
        if (v[0] == '1' && v[1] == '\0') {
            trap_Cvar_Set("n_crazyGravity", "1");
            trap_SendServerCommand(-1, "cpm \"^xcrazygravity: ^2Enabled !\"");
            return 1;
        }
        if (v[0] == '0' && v[1] == '\0') {
            trap_Cvar_Set("n_crazyGravity", "0");
            trap_SendServerCommand(-1, "cpm \"^xcrazygravity: ^1Disabled!\"");
            return 1;
        }
    }
    if (ent) trap_SendServerCommand((int)(ent - g_entities), va("print \"%s\"", "^9usage : ^g!crazygravity [0|1]^7\n"));
    else G_shrubbot_print_part_8("^9usage : ^g!crazygravity [0|1]^7\n");
    return 0;
}
