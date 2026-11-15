/* Commandes d'admin ciblant un joueur : G_shrubbot_putteam (@001ce5d0), spec (@001cdf00), rename (@001cda50),
   warn (@001cd4c0), nitmod 2.3.5 x86_64. Verifie Ghidra. Signature : (ent, skiparg) ; ent == NULL pour la console.
   Champs deduits des offsets : ps.clientNum +0xa0, sess.sessionTeam +0xbc0, sess.spectatorState +0xbc8,
   sess.spectatorClient +0xbcc, pers.netname +0x5fc. */
#include <string.h>
#include "g_local.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int arg);

/* "^1<cmd> <message de G_MatchOnePlayer>" (0 ou plusieurs joueurs trouves) */
static void MatchError(gentity_t *ent, const char *cmd, int *matches)
{
    char buf[1024];
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1%s %s\n", cmd, buf));
}

int G_shrubbot_putteam(gentity_t *ent, int skiparg)
{
    char name[48], team[16];
    int matches[64];
    gentity_t *target;

    if (skiparg + 2 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!putteam ^7[name] [r|b|s]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    Q_SayArgv(skiparg + 2, team, 7);
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "putteam", matches);
        return 0;
    }
    target = &g_entities[matches[0]];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(target, 0)) {
        G_shrubbot_print(ent, va("^1putteam error: ^7%s ^9is a higher level admin than you are.\n", target->client->pers.netname));
        return 0;
    }
    if (!SetTeam(target, team, 1, -1, -1, 0)) {
        G_shrubbot_print(ent, "^1putteam error: ^9Put team failed^7\n");
        return 0;
    }
    return 1;
}

/* !spec : le joueur (jamais la console) suit la cible */
int G_shrubbot_spec(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64];
    gentity_t *target;

    if (!ent || !ent->client) return 0;
    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!spec ^7[name|slot#]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "spec", matches);
        return 0;
    }
    target = &g_entities[matches[0]];
    if (target->client->ps.clientNum == ent->client->ps.clientNum) return 0;
    if (target->client->sess.sessionTeam == TEAM_SPECTATOR) {
        G_shrubbot_print(ent, va("^1spec error: ^7%s ^9isn't on a team^7\n", target->client->pers.netname));
        return 0;
    }
    if (ent->client->sess.sessionTeam != TEAM_SPECTATOR)
        SetTeam(ent, "s", 1, -1, -1, 0);
    ent->client->sess.spectatorState = SPECTATOR_FOLLOW;
    ent->client->sess.spectatorClient = target->client->ps.clientNum;
    G_shrubbot_print(ent, va("^xspec: ^9Now following %s^7\n", target->client->pers.netname));
    return 1;
}

int G_shrubbot_rename(gentity_t *ent, int skiparg)
{
    char name[48], userinfo[1024];
    int matches[64], idx;
    const char *newname, *oldname;
    gentity_t *target;

    if (skiparg + 2 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!rename [name] [newname]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    newname = Q_SayConcatArgs(skiparg + 2);
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "rename", matches);
        return 0;
    }
    idx = matches[0];
    target = &g_entities[idx];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(target, 0)) {
        G_shrubbot_print(ent, va("^1rename error: ^7%s ^9is a higher level admin than you are.^7\n", target->client->pers.netname));
        return 0;
    }
    trap_GetUserinfo(idx, userinfo, 0x400);
    oldname = Info_ValueForKey(userinfo, "name");
    trap_SendServerCommand(-1, va("cpm \"^xrename: ^7%s ^9renamed to ^7%s\"", oldname, newname));
    Info_SetValueForKey(userinfo, "name", newname);
    trap_SetUserinfo(idx, userinfo);
    ClientCleanName(newname, target->client->pers.netname, 0x24);
    ClientUserinfoChanged(idx);
    return 1;
}

int G_shrubbot_warn(gentity_t *ent, int skiparg)
{
    char name[48];
    int matches[64], idx;
    const char *reason, *from;
    gentity_t *target;

    if (skiparg + 2 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!warn [name|slot#] [reason]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    reason = Q_SayConcatArgs(skiparg + 2);
    if (ClientNumbersFromString(name, matches) != 1) {
        MatchError(ent, "warn", matches);
        return 0;
    }
    idx = matches[0];
    target = &g_entities[idx];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(target, 0)) {
        G_shrubbot_print(ent, "^1warn error: ^9Specified player has a higher admin level than you do.^7\n");
        return 0;
    }
    nitmod_Sound_Global(0xc);
    trap_SendServerCommand(-1, va("cpm \"^xwarn: ^7%s ^9was warned^7\"", target->client->pers.netname));
    from = ent ? ent->client->pers.netname : "^3SERVER CONSOLE";
    trap_SendServerCommand(idx, va("cp \"^7%s ^xwarned ^9you because:\n^x%s\"", from, reason));
    return 1;
}
