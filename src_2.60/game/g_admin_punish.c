/* G_shrubbot_slap (@001d30c0), poison (@001d37d0), pop (@001d5450), fling/throw/launch (@001d5c60) et
   G_FlingClient (@0019f1b0), nitmod 2.3.5 x86_64. Verifie Ghidra : conditions, messages, ordre des tests.
   Signature (ent, skiparg) ; ent == NULL pour la console.
   Champs du projet (deduits des offsets originaux, assertions plus bas) :
     ent+0x328 = health, client+0xbc0 = sess.sessionTeam, client+0x5fc = pers.netname,
     client+0xd bit 0x40 = ps.pm_flags & 0x4000 (limbo), client+0x68 = ps.eFlags,
     client+0x5324/0x5328/0x53c4 = nitmodPoisonAttacker/Stacks/NextTick (deduit par la semantique, cf. g_nitmod_poison.c),
     ent+0x24 = s.pos.trDelta, client+0x20 = ps.velocity, client+0xb0 = ps.viewangles.
   Ecarts / non verifie :
   - slap : l'evenement client (nitrox_TempEventFromQueue(..., 0x66)) est repris sous la forme du portage
     (G_TempEntity + NITMOD_LuaEventEncode(102)) ; onFireStart=2, svFlags=0x820, singleClient=victime : verifies Ghidra.
   - pop : EV_LOSE_HAT = evenement 0x33 de l'original (numerotation du projet differente, nom conserve) ;
     eFlags 0x1000 = EF_HEADSHOT (utilise seulement par "pop -1", comme l'original).
   - fling : G_FlingClient apparait avec 1 argument dans trois appels de Ghidra (argument perdu par le decompilateur) ;
     le mode (local_580) est passe partout (deduit). Constantes DAT_00328380 (double) et DAT_0031d760 (float) :
     50.0 et 1500.0 repris du portage (g_nitmod_admin.c:246), verifiees par appliquer.sh dans le binaire.
   - _shrubbot_admin_higher (g_admin_permission.c) : sens deduit (non relu dans ce lot). */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "g_local.h"
#include "nitmod_lua_events.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int arg);
int _shrubbot_admin_higher(gentity_t *ent, gentity_t *target);

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(gentity_t, health) == 0x328, "health");
_Static_assert(offsetof(gentity_t, s.pos.trDelta) == 0x24, "trDelta");
_Static_assert(offsetof(gclient_t, ps.velocity) == 0x20, "ps.velocity");
_Static_assert(offsetof(gclient_t, ps.viewangles) == 0xb0, "ps.viewangles");
_Static_assert(offsetof(gclient_t, ps.origin) == 0x14, "ps.origin");
_Static_assert(offsetof(gclient_t, pers.netname) == 0x5fc, "netname");
#endif

#define NIT_PMF_LIMBO 0x4000
#define OnTeam(t) ((t)->client->sess.sessionTeam == TEAM_AXIS || (t)->client->sess.sessionTeam == TEAM_ALLIES)

static void MatchError(gentity_t *ent, const char *cmd, int *matches)
{
    char buf[1024];
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1%s %s\n", cmd, buf));
}

/* ---- slap ---- */
int G_shrubbot_slap(gentity_t *ent, int skiparg)
{
    char name[48], amount[4];
    int matches[64], damage;
    gentity_t *t, *ev;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!slap [name|slot#] (damage)^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    Q_SayArgv(skiparg + 2, amount, 4);
    damage = (int)strtol(amount, NULL, 10);
    if (damage < 1) damage = 20;
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "slap", matches);
        return 0;
    }
    t = &g_entities[matches[0]];
    if (!ent) {
        if (!OnTeam(t)) { G_shrubbot_print(ent, "^1slap error: ^9Player must be on a team.^7\n"); return 0; }
    } else {
        if (nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
            G_shrubbot_print(ent, "^1slap error: ^9Specified player has a higher admin level than you do.^7\n");
            return 0;
        }
        if (!OnTeam(t)) { G_shrubbot_print(ent, "^1slap error: ^9Player must be on a team.^7\n"); return 0; }
    }
    if (t->health < 1 || (t->client->ps.pm_flags & NIT_PMF_LIMBO)) {
        G_shrubbot_print(ent, va("^1slap error: ^7%s ^9is dead.^7\n", t->client->pers.netname));
        return 0;
    }
    t->health = (damage < t->health) ? t->health - damage : 1;
    ev = G_TempEntity(t->client->ps.origin, EV_NITMOD_LUA_FIRST);
    ev->s.event = NITMOD_LuaEventEncode(102);        /* original : 0x66 */
    ev->s.onFireStart = 2;
    ev->r.svFlags = 0x820;                           /* SVF_BROADCAST | SVF_SINGLECLIENT */
    ev->r.singleClient = (int)(t - g_entities);
    trap_SendServerCommand(-1, va("cpm \"^xslap: ^7%s ^9was slapped^7\"", t->client->pers.netname));
    return 1;
}

/* ---- poison ---- */
int G_shrubbot_poison(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!poison [name|slot#]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "poison", matches);
        return 0;
    }
    t = &g_entities[matches[0]];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
        G_shrubbot_print(ent, "^1poison error: ^9Specified player has a higher admin level than you do.^7\n");
        return 0;
    }
    if (!OnTeam(t)) {
        G_shrubbot_print(ent, "^1poison error: ^9Player must be on a team.^7\n");
        return 0;
    }
    t->client->ps.eFlags |= NITMOD_EF_POISONED;
    t->client->nitmodPoisonAttacker = t->s.number;   /* l'original met la cible elle-meme comme attaquant */
    t->client->nitmodPoisonStacks = 1;
    t->client->nitmodPoisonNextTick = level.time;
    trap_SendServerCommand(-1, va("cpm \"^xpoison: ^7%s ^9was poisoned^7\"", t->client->pers.netname));
    return 1;
}

/* ---- pop ---- */
static void PopEntity(gentity_t *t)
{
    vec3_t dir = { 5, 5, 5 };
    G_AddEvent(t, EV_LOSE_HAT, DirToByte(dir));
}

int G_shrubbot_pop(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64], n, i, count;
    gentity_t *t;

    /* l'original n'a AUCUN controle d'argc ici */
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        count = 0;
        for (i = 0; i < level.numNonSpectatorClients; i++) {
            t = &g_entities[level.sortedClients[i]];
            if (ent && nitrox_GetAdminLevel(t, 0) > nitrox_GetAdminLevel(ent, 0)) continue;
            if (t->client->ps.eFlags & EF_HEADSHOT) continue;
            t->client->ps.eFlags |= EF_HEADSHOT;
            PopEntity(t);
            count++;
        }
        trap_SendServerCommand(-1, va("cpm \"^xpop: %d ^9players pop'd\"", count));
        return 1;
    }
    n = ClientNumbersFromString(name, matches);
    if (n < 2) {
        if (n != 1) {
            MatchError(ent, "pop", matches);
            return 0;
        }
        t = &g_entities[matches[0]];
        if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
            G_shrubbot_print(ent, "^1pop error: ^9Specified player has a higher ^7admin level than you do.^7\n");
            return 0;
        }
        if (!OnTeam(t)) {
            G_shrubbot_print(ent, "^1pop error: ^9Player must be on a team^7\n");
            return 0;
        }
        PopEntity(t);
        trap_SendServerCommand(-1, va("cpm \"^xpop: ^7%s ^9was pop'd^7\" -1", t->client->pers.netname));
        return 1;
    }
    for (i = 0; i < n; i++) {
        t = &g_entities[matches[i]];
        if (ent) {
            if (nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0)) {
                G_shrubbot_print(ent, va("^1pop error: ^7%s ^9has a higher admin level than you do.^7\n", t->client->pers.netname));
                continue;
            }
        }
        if (!OnTeam(t)) {
            G_shrubbot_print(ent, va("^1pop error: ^7%s ^9must be on a team to be popped^7\n", t->client->pers.netname));
            continue;
        }
        PopEntity(t);
        trap_SendServerCommand(-1, va("cpm \"^xpop: ^7%s ^9was pop'd^7\"", t->client->pers.netname));
    }
    return 1;
}

/* ---- fling / throw / launch ---- */
#define FLING_SPREAD 50.0   /* DAT_00328380 (double) : repris du portage, verifie par appliquer.sh */
#define FLING_SCALE  1500.0f /* DAT_0031d760 (float)  : idem */

static int G_FlingClient(gentity_t *e, int mode)
{
    vec3_t v;
    double d;

    if (!e || !e->client || e->health < 1) return 0;
    if (mode == 0) {
        d = (double)((float)(rand() & 0x7fff) / 32767.0f) - 0.5;
        v[0] = (float)((d + d) * FLING_SPREAD);
        d = (double)((float)(rand() & 0x7fff) / 32767.0f) - 0.5;
        v[1] = (float)((d + d) * FLING_SPREAD);
        v[2] = 10.0f;
    } else if (mode == 1) {
        AngleVectors(e->client->ps.viewangles, v, NULL, NULL);
        v[2] = 0.25f;
    } else {
        v[0] = 0; v[1] = 0; v[2] = 10.0f;
    }
    VectorNormalize(v);
    v[0] *= FLING_SCALE; v[1] *= FLING_SCALE; v[2] *= FLING_SCALE;
    e->s.pos.trDelta[0] += v[0];
    e->s.pos.trDelta[1] += v[1];
    e->s.pos.trDelta[2] += v[2];
    e->client->ps.velocity[0] += v[0];
    e->client->ps.velocity[1] += v[1];
    e->client->ps.velocity[2] += v[2];
    return 1;
}

static void FlingSummary(int mode, int count)
{
    char *fmt;
    if (mode == 1) fmt = "cpm \"^xthrow: %d ^9players thrown^7\"";
    else if (mode == 2) fmt = "cpm \"^xlaunch: %d ^9players launched^7\"";
    else if (mode == 0) fmt = "cpm \"^xfling: %d ^9players flung^7\"";
    else return;
    trap_SendServerCommand(-1, va(fmt, count));
}

int G_shrubbot_fling(gentity_t *ent, int skiparg)
{
    char cmd[9], name[48];
    const char *p;
    int matches[64], mode, n, i, count;
    gentity_t *t;

    Q_SayArgv(skiparg, cmd, 9);
    p = (cmd[0] == '!') ? cmd + 1 : cmd;
    /* strstr("throw", cmd) : l'original cherche la commande tapee DANS le mot (arguments dans cet ordre) */
    if (strstr("throw", p)) mode = 1;
    else if (strstr("launch", p)) mode = 2;
    else mode = strstr("fling", p) ? 0 : -1;

    skiparg++;
    if (skiparg >= Q_SayArgc()) {
        count = 0;
        for (i = 0; i < level.numNonSpectatorClients; i++) {
            t = &g_entities[level.sortedClients[i]];
            if (!_shrubbot_admin_higher(ent, t)) continue;
            count += G_FlingClient(t, mode);
        }
        FlingSummary(mode, count);
        return 1;
    }
    Q_SayArgv(skiparg, name, 0x24);
    n = ClientNumbersFromString(name, matches);
    if (n < 2) {
        const char *word;
        if (n != 1) {
            if (mode == 1) word = "throw"; else if (mode == 2) word = "launch";
            else if (mode == 0) word = "fling"; else return 0;
            MatchError(ent, word, matches);
            return 0;
        }
        t = &g_entities[matches[0]];
        if (_shrubbot_admin_higher(ent, t)) {
            if (!G_FlingClient(t, mode)) return 1;
            if (mode == 1) trap_SendServerCommand(-1, va("cpm \"^xthrow: ^7%s ^9was thrown^7\"", t->client->pers.netname));
            else if (mode == 2) trap_SendServerCommand(-1, va("cpm \"^xlaunch: ^7%s ^9was launched^7\"", t->client->pers.netname));
            else if (mode == 0) trap_SendServerCommand(-1, va("cpm \"^xfling: ^7%s ^9was flung^7\"", t->client->pers.netname));
            return 1;
        }
        if (mode == 1) word = "throw"; else if (mode == 2) word = "launch";
        else if (mode == 0) word = "fling"; else return 0;
        G_shrubbot_print(ent, va("^1%s error: ^7%s ^9has a higher admin level than you.^7\n", word, t->client->pers.netname));
        return 0;
    }
    count = 0;
    for (i = 0; i < n; i++) {
        t = &g_entities[matches[i]];
        if (!_shrubbot_admin_higher(ent, t)) continue;
        count += G_FlingClient(t, mode);
    }
    FlingSummary(mode, count);
    return 1;
}
