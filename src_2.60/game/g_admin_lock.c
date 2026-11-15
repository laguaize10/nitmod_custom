/* G_shrubbot_lockteams (@001d0950), G_shrubbot_lock (@001ce860), G_shrubbot_unlock (@001cebb0).
   Verifie Ghidra : lock (@001ce860). Deduit : unlock (lock = 0), "b" et "s", format va("%d").
   Signature : (ent, skiparg) ; ent == NULL pour la console ; renvoie 1 si la commande a abouti. */
#include "g_local.h"
#include "g_admin_sdk.h"
#include "../../pak/ui/menudef.h"

static int Locked(int lock, int team) { return lock && TeamCount(-1, team) != 0; }

int G_shrubbot_lockteams(gentity_t *ent, int skiparg, int lock)
{
    char cmd[40], arg[16];
    const char *name, *fmt;
    int specs = 0;

    Q_SayArgv(skiparg, cmd, 0x11);
    name = cmd + (cmd[0] == '!');
    if (Q_SayArgc() <= skiparg + 1) {
        G_shrubbot_print(ent, va("^9usage: ^g!%s [r|b|s|all]^7\n", name));
        return 0;
    }
    Q_SayArgv(skiparg + 1, arg, 4);

    if (Q_stricmp(arg, "all") == 0) {
        teamInfo[TEAM_AXIS].team_lock = Locked(lock, TEAM_AXIS);
        teamInfo[TEAM_ALLIES].team_lock = Locked(lock, TEAM_ALLIES);
        G_updateSpecLock(TEAM_AXIS, Locked(lock, TEAM_AXIS));
        G_updateSpecLock(TEAM_ALLIES, Locked(lock, TEAM_ALLIES));
        fmt = "cpm \"^x%s: ^9All teams %sed^7\" -1";
        specs = 1;
    } else if (Q_stricmp(arg, "r") == 0) {
        teamInfo[TEAM_AXIS].team_lock = Locked(lock, TEAM_AXIS);
        fmt = "cpm \"^x%s: ^9Axis team %sed^7\" -1";
    } else if (Q_stricmp(arg, "b") == 0) {
        teamInfo[TEAM_ALLIES].team_lock = Locked(lock, TEAM_ALLIES);
        fmt = "cpm \"^x%s: ^9Allied team %sed^7\" -1";
    } else if (Q_stricmp(arg, "s") == 0) {
        G_updateSpecLock(TEAM_AXIS, Locked(lock, TEAM_AXIS));
        G_updateSpecLock(TEAM_ALLIES, Locked(lock, TEAM_ALLIES));
        fmt = "cpm \"^x%s: ^9Spectators %sed^7\" -1";
        specs = 1;
    } else {
        G_shrubbot_print(ent, va("^9usage: ^g!%s ^7r|b|s|all^7\n", name));
        return 0;
    }

    if (specs) {
        if (lock) level.server_settings |= CV_SVS_LOCKSPECS;
        else level.server_settings &= ~CV_SVS_LOCKSPECS;
    }
    trap_SendServerCommand(-1, va(fmt, name, name));

    if (lock) level.server_settings |= CV_SVS_LOCKTEAMS;
    else level.server_settings &= ~CV_SVS_LOCKTEAMS;
    trap_SetConfigstring(CS_SERVERTOGGLES, va("%d", level.server_settings));
    return 1;
}

int G_shrubbot_lock(gentity_t *ent, int skiparg)   { return G_shrubbot_lockteams(ent, skiparg, 1); }
int G_shrubbot_unlock(gentity_t *ent, int skiparg) { return G_shrubbot_lockteams(ent, skiparg, 0); }
