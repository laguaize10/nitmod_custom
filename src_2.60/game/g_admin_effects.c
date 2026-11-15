/* Commandes d'effets : G_shrubbot_freeze (@001d4610), unfreeze (@001d4920), blind (@001d3a90), unblind (@001d3d80),
   burn (@001d4c40), glow (@001d3fe0), nitmod 2.3.5 x86_64. Logique verifiee Ghidra.
   Champs du projet (nitmodFrozen / nitmodBlinded / nitmodGlowing) a la place des offsets +0x53c0 / +0x68 bits 0x400000 et 0x40.
   Adaptation du portage (absente de l'original) : G_NITMOD_UpdateAdminGlow apres chaque changement de glow.
   G_BurnMeGood : 2 arguments dans le projet, 3 dans l'original (3e = 0, non repris).
   "-1" (DAT_003390bd, deduit) = tous les joueurs que l'appelant peut affecter. */
#include <string.h>
#include "g_local.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito);
int _shrubbot_admin_higher(gentity_t *ent, gentity_t *target);

#define CL(t) ((t)->client)

static int OnTeam(gentity_t *t) { return CL(t)->sess.sessionTeam == TEAM_AXIS || CL(t)->sess.sessionTeam == TEAM_ALLIES; }

/* la console (ent == NULL) n'a pas de niveau : jamais bloquee */
static int HigherLevel(gentity_t *ent, gentity_t *t)
{
    return ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(t, 0);
}

/* "^1<cmd> <message de G_MatchOnePlayer><sfx>\n" */
static void MatchErr(gentity_t *ent, const char *cmd, const char *sfx, int *matches)
{
    char buf[1024];
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1%s %s%s\n", cmd, buf, sfx));
}

static int ApplyAll(gentity_t *ent, int (*fn)(gentity_t *))
{
    int i, n = 0;
    for (i = 0; i < level.numNonSpectatorClients; i++) {
        gentity_t *t = &g_entities[level.sortedClients[i]];
        if (!HigherLevel(ent, t)) n += fn(t);
    }
    return n;
}

static int FreezeOne(gentity_t *t)   { if (!CL(t)->nitmodFrozen) { CL(t)->nitmodFrozen = qtrue; return 1; } return 0; }
static int UnfreezeOne(gentity_t *t) { if (CL(t)->nitmodFrozen) { CL(t)->nitmodFrozen = qfalse; return 1; } return 0; }
static int BlindOne(gentity_t *t)    { CL(t)->nitmodBlinded = qtrue; return 1; }
static int UnblindOne(gentity_t *t)  { CL(t)->nitmodBlinded = qfalse; return 1; }
static int BurnOne(gentity_t *t)     { G_BurnMeGood(t, t); return 1; }
static int GlowOne(gentity_t *t)     { if (!CL(t)->nitmodGlowing) { CL(t)->nitmodGlowing = qtrue; G_NITMOD_UpdateAdminGlow(t); return 1; } return 0; }

int G_shrubbot_freeze(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!freeze [name|slot#|-1]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        trap_SendServerCommand(-1, va("cpm \"^xfreeze: %d ^9players frozen^7\"", ApplyAll(ent, FreezeOne)));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "freeze", "^7", matches); return 0; }
    t = &g_entities[matches[0]];
    if (HigherLevel(ent, t)) { G_shrubbot_print(ent, "^1freeze error: ^9Specified player has a higher admin level than you do.^7\n"); return 0; }
    if (!OnTeam(t)) { G_shrubbot_print(ent, "^1freeze error: ^9Player must be on a team^7\n"); return 0; }
    if (CL(t)->nitmodFrozen) { G_shrubbot_print(ent, "^1freeze error: ^9Player is already freezed^7\n"); return 0; }
    CL(t)->nitmodFrozen = qtrue;
    trap_SendServerCommand(-1, va("cpm \"^xfreeze: ^7%s ^9was frozen^7\"", CL(t)->pers.netname));
    return 1;
}

int G_shrubbot_unfreeze(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!unfreeze [name|slot#|-1]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        trap_SendServerCommand(-1, va("cpm \"^xunfreeze: %d players unfrozen^7\"", ApplyAll(ent, UnfreezeOne)));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "unfreeze", "^7", matches); return 0; }
    t = &g_entities[matches[0]];
    if (HigherLevel(ent, t)) { G_shrubbot_print(ent, "^1unfreeze error: ^9Specivied player has a higher admin level than you do.^7\n"); return 0; }
    if (!OnTeam(t)) { G_shrubbot_print(ent, "^1unfreeze error: ^9Player must be on a team^7\n"); return 0; }
    if (!CL(t)->nitmodFrozen) { G_shrubbot_print(ent, "^1unfreeze error: ^9Player is not freezed^7\n"); return 0; }
    CL(t)->nitmodFrozen = qfalse;
    trap_SendServerCommand(-1, va("cpm \"^xunfreeze: ^7%s ^9was unfroze^7\"", CL(t)->pers.netname));
    return 1;
}

int G_shrubbot_blind(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!blind [name|slot#|-1]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        trap_SendServerCommand(-1, va("cpm \"^xblind: %d ^9players are now blind^7\"", ApplyAll(ent, BlindOne)));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "blind", "", matches); return 0; }
    t = &g_entities[matches[0]];
    if (HigherLevel(ent, t)) { G_shrubbot_print(ent, "^1blind error: ^9Specified player has a higher admin level than you.^7\n"); return 0; }
    if (CL(t)->sess.sessionTeam == TEAM_SPECTATOR) { G_shrubbot_print(ent, "^1blind error: ^9Can't blind spectators\n"); return 0; }
    if (CL(t)->nitmodBlinded) {
        G_shrubbot_print(ent, va("^1blind error: ^7%s ^9is already blind^7\n", CL(t)->pers.netname));
        return 0;
    }
    CL(t)->nitmodBlinded = qtrue;
    trap_SendServerCommand(-1, va("cpm \"^xblind: ^7%s ^9is now blind\"", CL(t)->pers.netname));
    return 1;
}

/* unblind : pas de controle de niveau ni d'equipe pour un joueur seul (comme l'original) */
int G_shrubbot_unblind(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!unblind [name|slot#]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        trap_SendServerCommand(-1, va("cpm \"^xunblind: ^7%d ^9players can see again^7\"", ApplyAll(ent, UnblindOne)));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "unblind", "", matches); return 0; }
    t = &g_entities[matches[0]];
    if (!CL(t)->nitmodBlinded) {
        G_shrubbot_print(ent, va("^1unblind error: ^7%s ^9is not blind^7\n", CL(t)->pers.netname));
        return 0;
    }
    CL(t)->nitmodBlinded = qfalse;
    trap_SendServerCommand(-1, va("cpm \"^xunblind: ^7%s ^9can see again\"", CL(t)->pers.netname));
    return 1;
}

/* !burn [name|slot#|-1] : SANS argument, brule tout le monde (comme l'original) */
int G_shrubbot_burn(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 < Q_SayArgc()) {
        Q_SayArgv(skiparg + 1, name, 0x24);
        if (Q_stricmp(name, "-1") != 0) {
            if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "burn", "^7", matches); return 0; }
            t = &g_entities[matches[0]];
            if (!_shrubbot_admin_higher(ent, t)) {
                G_shrubbot_print(ent, "^1burn error: ^9Specified player has a higher admin level than you do.^7\n");
                return 0;
            }
            if (!OnTeam(t)) { G_shrubbot_print(ent, "^1burn error: ^9player must be on a team^7\n"); return 0; }
            G_BurnMeGood(t, t);
            trap_SendServerCommand(-1, va("cpm \"^xburn: ^7%s ^9was set ablaze^7\"", CL(t)->pers.netname));
            return 1;
        }
    }
    trap_SendServerCommand(-1, va("cpm \"^xburn: %d ^9players burned^7\"", ApplyAll(ent, BurnOne)));
    return 1;
}

/* !glow : bascule pour un joueur seul ; -1 = active pour tous (sans basculer) */
int G_shrubbot_glow(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *t;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage: ^g!glow [name|slot#|-1]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (Q_stricmp(name, "-1") == 0) {
        trap_SendServerCommand(-1, va("cpm \"^xglow: %d ^9players are now glowing^7\"", ApplyAll(ent, GlowOne)));
        return 1;
    }
    if (ClientNumbersFromString(name, matches) != 1) { MatchErr(ent, "glow", "^7", matches); return 0; }
    t = &g_entities[matches[0]];
    if (HigherLevel(ent, t)) { G_shrubbot_print(ent, "^1glow error: ^9Specified player has a higher admin level than you do.^7\n"); return 0; }
    if (!OnTeam(t)) { G_shrubbot_print(ent, "^1glow error: ^9player must be on a team^7\n"); return 0; }
    CL(t)->nitmodGlowing = !CL(t)->nitmodGlowing;
    G_NITMOD_UpdateAdminGlow(t);
    trap_SendServerCommand(-1, va(CL(t)->nitmodGlowing ? "cpm \"^xglow: ^7%s ^9is now glowing^7\""
                                                       : "cpm \"^xglow: ^7%s ^9stopped glowing^7\"", CL(t)->pers.netname));
    return 1;
}
