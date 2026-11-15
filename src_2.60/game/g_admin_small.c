/* Petites commandes d'admin : pause (@001cba40), unpause (@001cba60), shuffle (@001cba80), swap (@001cbd50),
   swap_restart (@001cbd20), reset (@001cbd80), nextmap (@001cbde0), cancelvote (@001cc360), passvote (@001cc3e0),
   time (@001cb8e0), uptime (@001d0e30), records (@001d0de0), news (@001cbca0).
   Verifie Ghidra : uptime, news. Les autres viennent du brouillon (non verifies).
   Ecarts : uptime utilise level.time (original : DAT_00dfc7f0 non identifie) ;
            news sans argument utilise level.rawmapname (original : DAT_00dfc7a8 non identifie).
   Signature : (ent, skiparg) ; renvoie 1 si la commande a abouti. */
#include "g_local.h"
#include "g_admin_sdk.h"
#include <time.h>

void nitrox_SQLite_FindMapRecords(int flags);   /* g_admin_sqlrecords.c */

int G_shrubbot_pause(gentity_t *ent, int skiparg)   { (void)skiparg; G_refPause_cmd(ent, 1); return 1; }
int G_shrubbot_unpause(gentity_t *ent, int skiparg) { (void)skiparg; G_refPause_cmd(ent, 0); return 1; }
int G_shrubbot_shuffle(gentity_t *ent, int skiparg) { (void)ent; (void)skiparg; G_shuffleTeams(); return 1; }

int G_shrubbot_swap(gentity_t *ent, int skiparg)
{
    (void)ent; (void)skiparg;
    G_swapTeams();
    trap_SendServerCommand(-1, "chat \"^xswap: ^9Teams swapped^7\" -2");
    return 1;
}

int G_shrubbot_swap_restart(gentity_t *ent, int skiparg)
{
    (void)ent; (void)skiparg;
    Svcmd_SwapTeams_f();
    trap_SendServerCommand(-1, "chat \"^xswap_restart: ^9Teams swapped, match restarting^7\" -2");
    return 1;
}

/* une fonction pour "reset" et "restart" : le nom tape decide */
int G_shrubbot_reset(gentity_t *ent, int skiparg)
{
    char cmd[32];
    (void)ent;
    Q_SayArgv(skiparg, cmd, 0x11);
    if (Q_stricmp(cmd, "reset") == 0) Svcmd_ResetMatch_f(0, 1);
    else                              Svcmd_ResetMatch_f(1, 1);
    return 1;
}

/* gametype 4 = campagne, 6 = map vote (valeurs du brouillon) */
int G_shrubbot_nextmap(gentity_t *ent, int skiparg)
{
    g_campaignInfo_t *c;
    (void)ent; (void)skiparg;

    if (g_gametype.integer != 4) {
        if (g_gametype.integer == 6 && (g_mapVoteFlags.integer & 0x10)) {
            LogExit("Nextmap forced by admin");
            trap_SendServerCommand(-1, "chat \"^3*** Nextmap forced by admin! Choose a new map! ***\" -2");
        } else {
            trap_SendConsoleCommand(EXEC_APPEND, "vstr nextmap\n");
        }
        return 1;
    }
    c = &g_campaigns[level.currentCampaign];
    if (c->current + 1 < c->mapCount) {
        /* argument de va("%i") perdu par Ghidra : deduit = indice de la map suivante */
        trap_Cvar_Set("g_currentCampaignMap", va("%i", c->current + 1));
        trap_SendConsoleCommand(EXEC_APPEND, va("map %s\n", c->mapnames[c->current + 1]));
        return 1;
    }
    trap_SendConsoleCommand(EXEC_APPEND, "vstr nextcampaign\n");
    return 1;
}

int G_shrubbot_cancelvote(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    level.voteInfo.voteNo = level.numConnectedClients;
    CheckVote();
    G_shrubbot_print(ent, "^xcancelvote: ^9Current vote has been canceled\n");
    return 1;
}

int G_shrubbot_passvote(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    level.voteInfo.voteNo  = 0;
    level.voteInfo.voteYes = level.numConnectedClients;
    CheckVote();
    G_shrubbot_print(ent, "^xpassvote: ^9Current vote has been forced to pass\n");
    return 1;
}

int G_shrubbot_time(gentity_t *ent, int skiparg)
{
    time_t t;
    char buf[64];
    (void)ent; (void)skiparg;

    t = time(&t);
    if (t != 0) {
        strftime(buf, 0x32, "%I:%M%p %Z", localtime(&t));
        trap_SendServerCommand(-1, va("chat \"^xtime:^g %s\" -2", buf));
    }
    return t != 0;
}

int G_shrubbot_uptime(gentity_t *ent, int skiparg)
{
    int secs = level.time / 1000;   /* ECART : voir en-tete */
    int rest = secs % 86400;
    (void)skiparg;

    G_shrubbot_print_chat(ent, va("^xuptime: ^g%i days, %i hours, %i minutes.",
                                  secs / 86400, rest / 3600, (rest % 3600) / 60));
    return 1;
}

int G_shrubbot_records(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (n_mapRecords.integer != 0) {
        nitrox_SQLite_FindMapRecords(7);   /* Ghidra ne voit qu'un argument : a verifier */
        return 1;
    }
    G_shrubbot_print_chat(ent, "^xrecords: ^gSorry, map records are not enabled.");
    return 1;
}

int G_shrubbot_news(gentity_t *ent, int skiparg)
{
    char name[1024];
    (void)ent;

    if (skiparg + 1 < Q_SayArgc()) Q_SayArgv(skiparg + 1, name, 0x400);
    else                           Q_strncpyz(name, level.rawmapname, 0x400);   /* ECART : voir en-tete */
    G_globalSound(va("sound/vo/%s/news_%s.wav", name, name));
    return 1;
}
