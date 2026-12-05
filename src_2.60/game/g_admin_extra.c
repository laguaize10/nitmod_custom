/* Commandes admin ajoutees au nouveau systeme (NITMOD_NEW_ADMIN), hors de la table g_shrubbot_cmds (78 entrees, figee). */
#include "g_admin_sdk.h"
#include "g_admin_extra.h"
#include "g_nitmod_geoip.h"
#include "vpnguard/vpn_bridge.h"
#include "ccxac/ccxac_gserver.h"
#include "ccxac/ccxac_gbridge.h"

#define EXTRA_COUNT 20
#define EXTRA_ALL_BIT 0x8000

static const struct { const char *name; const char *desc; const char *syntax; } extras[EXTRA_COUNT] = {
    {"ss", "Takes a screenshot of a player (CCxAC)", "[name|slot#]"},
    {"map", "Choose a map with !map mapname", "[map_name]"},
    {"maplist", "List all maps without .bsp (use the name with !map)", "[filter]"},
    {"maxbots", "Sets the maximum number of bots on the server", "[number]"},
    {"minbots", "Sets the minimum number of bots on the server", "[number]"},
    {"botwar", "Bots against humans: 1=Allies 2=Axis (example: !botwar 1 2 3)", "[botTeam] [humanTeam] [botsPerHuman]"},
    {"botsveryeasy", "Sets bot difficulty to 2", ""},
    {"botseasy", "Sets bot difficulty to 3", ""},
    {"botsmed", "Sets bot difficulty to 4", ""},
    {"botshard", "Sets bot difficulty to 5", ""},
    {"botsultra", "Sets bot difficulty to 6", ""},
    {"vpn", "Manage vpnGuard or queue fresh background checks", "[status|on|off|reload|check [name|slot#|all]]"},
    {"whitelist", "Manage persistent VPN IPv4 exemptions and ranges", "[show [page]|add-ip IP REASON|add-ip-range START END REASON|remove-entry ID]"},
    {"blacklist", "Manage persistent VPN IPv4 blocks and ranges", "[show [page]|add-ip IP REASON|add-ip-range START END REASON|remove-entry ID]"},
    {"nguidlist", "Manage persistent VPN exemptions by NGUID", "[show [page]|add-nguid NGUID REASON|remove-nguid NGUID]"},
    {"vpn-check", "Check one public IPv4 address against local rules and online providers", "[ip]"},
    {"axisflags", "Sets the country flag shown for Axis bots (no argument = list of countries)", "[list [page]|number|country name]"},
    {"alliesflags", "Sets the country flag shown for Allies bots (no argument = list of countries)", "[list [page]|number|country name]"},
    {"axisflagsoff", "Axis bots use their original flag again", ""},
    {"alliesflagsoff", "Allies bots use their original flag again", ""}
};

void G_NITMOD_OmniBotCaptureDefaults(void);
void G_NITMOD_OmniBotCaptureBotwar(int disabling);

static const struct { const char *name; const char *message; int difficulty; int moveskill; } botLevels[5] = {
    {"botsveryeasy", "The bots are very easy", 2, 2},
    {"botseasy", "The bots are set to easy", 3, 2},
    {"botsmed", "The bots are set to medium", 4, 3},
    {"botshard", "The bots are set to hard", 5, 4},
    {"botsultra", "The bots are set to Ultra Hard", 6, 4}
};

int G_extra_count(void) { return EXTRA_COUNT; }
const char *G_extra_name(int i) { return extras[i].name; }
const char *G_extra_desc(int i) { return extras[i].desc; }
const char *G_extra_syntax(int i) { return extras[i].syntax; }

static int HasToken(const char *list, const char *name)
{
    char *p;
    char *tok;
    if (!list || !list[0]) return 0;
    p = (char *)list;
    while ((tok = COM_ParseExt(&p, qfalse)) != NULL && tok[0])
        if (!Q_stricmp(tok, name)) return 1;
    return 0;
}

/* console : toujours vrai ; sinon flags de l'utilisateur puis de son niveau ("all" donne tout) */
int G_extra_allowed(gentity_t *ent, const char *name)
{
    adminUser_t *u;
    if (!Q_stricmp(name, "maplist")) name = "map";
    if (!adminSystemEnabled) return 0;
    if (!ent) return 1;
    u = ent->nitmodAdminUser;
    if (!u) return 0;
    if (u->flags & EXTRA_ALL_BIT) return 1;
    if (HasToken(u->cmds, name)) return 1;
    if (!u->level) return 0;
    if (u->level->flags & EXTRA_ALL_BIT) return 1;
    return HasToken(u->level->cmds, name);
}

static void Out(gentity_t *ent, const char *msg) { G_shrubbot_print(ent, msg); }

static int CountryContains(const char *hay, const char *needle)
{
    int n = (int)strlen(needle), h = (int)strlen(hay), i;
    for (i = 0; i + n <= h; ++i)
        if (!Q_stricmpn(hay + i, needle, n)) return 1;
    return 0;
}

static void RefreshBotFlags(void)
{
    int i;
    for (i = 0; i < level.maxclients; ++i) {
        if (g_entities[i].inuse && g_entities[i].client &&
            (g_entities[i].r.svFlags & SVF_BOT) &&
            g_entities[i].client->pers.connected == CON_CONNECTED)
            ClientUserinfoChanged(i);
    }
}

static void FlagList(gentity_t *ent, int page)
{
    char line[256];
    int i, row, k;
    if (page < 1) page = 1;
    if (page > 8) page = 8;
    Out(ent, va("^xCountry flags (page %d/8) - use !<team>flags list <page>:\n", page));
    for (row = 0; row < 8; ++row) {
        line[0] = 0;
        for (i = 0; i < 4; ++i) {
            k = (page - 1) * 32 + row * 4 + i;
            if (k > 250) break;
            Q_strcat(line, sizeof(line), va("^g%d^7 %s   ", k, G_NITMOD_CountryNames[k]));
        }
        if (line[0]) {
            Q_strcat(line, sizeof(line), "\n");
            Out(ent, line);
        }
    }
}

static int FlagsCommand(gentity_t *ent, const char *name, int argc, const char *argv[])
{
    const char *cv, *team;
    char text[128], cur[16], line[512];
    int axis, v = -1, i, found = 0, last = -1, c;

    axis = !Q_stricmpn(name, "axis", 4);
    cv = axis ? "g_botFlagAxis" : "g_botFlagAllies";
    team = axis ? "Axis" : "Allies";

    if (!Q_stricmp(name, axis ? "axisflagsoff" : "alliesflagsoff")) {
        trap_Cvar_Set(cv, "-1");
        RefreshBotFlags();
        Out(ent, va("^x%s: ^9%s bots use their original flag again\n", name, team));
        return 1;
    }

    trap_Cvar_VariableStringBuffer(cv, cur, sizeof(cur));
    c = atoi(cur);

    if (argc < 2 || !Q_stricmp(argv[1], "list")) {
        if (c >= 0 && c <= 250)
            Out(ent, va("^x%s bots: ^9current flag ^7%d (%s)\n", team, c, G_NITMOD_CountryNames[c]));
        else
            Out(ent, va("^x%s bots: ^9original flags\n", team));
        FlagList(ent, argc > 2 ? atoi(argv[2]) : 1);
        Out(ent, va("^9usage: ^g!%sflags [number|country name]^9, off: ^g!%sflagsoff^7\n", axis ? "axis" : "allies", axis ? "axis" : "allies"));
        return 1;
    }

    text[0] = 0;
    for (i = 1; i < argc; ++i) {
        if (i > 1) Q_strcat(text, sizeof(text), " ");
        Q_strcat(text, sizeof(text), argv[i]);
    }

    if (text[0] >= '0' && text[0] <= '9') {
        v = atoi(text);
        if (v < 0 || v > 250) { Out(ent, "^1flags: ^9number must be between 0 and 250\n"); return 1; }
    } else {
        for (i = 0; i < 251; ++i) {
            if (!Q_stricmp(G_NITMOD_CountryNames[i], text)) { v = i; found = 1; break; }
        }
        if (!found) {
            for (i = 0; i < 251; ++i) {
                if (CountryContains(G_NITMOD_CountryNames[i], text)) { found++; last = i; }
            }
            if (found == 0) { Out(ent, "^1flags: ^9no country found, use ^g!axisflags list^7\n"); return 1; }
            if (found > 1) {
                int shown = 0;
                Com_sprintf(line, sizeof(line), "^xflags: ^9several matches, be more precise:^7");
                for (i = 0; i < 251 && shown < 12; ++i) {
                    if (CountryContains(G_NITMOD_CountryNames[i], text)) {
                        Q_strcat(line, sizeof(line), va(" ^g%d^7 %s,", i, G_NITMOD_CountryNames[i]));
                        shown++;
                    }
                }
                Q_strcat(line, sizeof(line), "\n");
                Out(ent, line);
                return 1;
            }
            v = last;
        }
    }

    trap_Cvar_Set(cv, va("%d", v));
    RefreshBotFlags();
    Out(ent, va("^x%s: ^9%s bots now use flag ^7%d (%s)\n", name, team, v, G_NITMOD_CountryNames[v]));
    return 1;
}

static int MapListCompare(const void *a, const void *b) { return Q_stricmp((const char *)a, (const char *)b); }
static void MapListLower(char *s) { for(; *s; ++s) if(*s >= 'A' && *s <= 'Z') *s += 32; }

int G_extra_run(gentity_t *ent, const char *name, int skiparg)
{
    static char args[16][1024];
    const char *argv[16];
    int argc, i, n, target;
    char cmd[64];

    n = (ent && ent->client) ? ent->s.clientNum : -1;
    argc = Q_SayArgc() - skiparg;
    if (argc < 1) argc = 1;
    if (argc > 16) argc = 16;
    for (i = 0; i < argc; ++i) {
        Q_SayArgv(skiparg + i, args[i], sizeof(args[i]));
        argv[i] = args[i];
    }

    if (!Q_stricmp(name, "vpn") || !Q_stricmp(name, "whitelist") || !Q_stricmp(name, "blacklist") ||
        !Q_stricmp(name, "nguidlist") || !Q_stricmp(name, "vpn-check")) {
        VPN_Command(n, name, argc, argv);
        return 1;
    }
    if (!Q_stricmp(name, "maplist")) {
        static char mlFiles[65536];
        static char mlNames[2048][40];
        char mlMsg[900], mlCell[64], mlTmp[64];
        const char *mlP = mlFiles;
        int mlCount, mlTotal = 0, mlK, mlLen, mlCol, mlCols, mlWidth = 0, mlSent = 0, mlTruncated = 0;
        mlCount = trap_FS_GetFileList("maps", ".bsp", mlFiles, sizeof(mlFiles));
        for (mlK = 0; mlK < mlCount && mlTotal < 2048; ++mlK, mlP += strlen(mlP) + 1) {
            char mlLow[64], mlFilter[64];
            Q_strncpyz(mlTmp, mlP, sizeof(mlTmp));
            mlLen = (int)strlen(mlTmp);
            if (mlLen > 4 && !Q_stricmp(mlTmp + mlLen - 4, ".bsp")) mlTmp[mlLen - 4] = 0;
            if (!mlTmp[0]) continue;
            if (argc > 1) {
                Q_strncpyz(mlLow, mlTmp, sizeof(mlLow)); MapListLower(mlLow);
                Q_strncpyz(mlFilter, argv[1], sizeof(mlFilter)); MapListLower(mlFilter);
                if (!strstr(mlLow, mlFilter)) continue;
            }
            Q_strncpyz(mlNames[mlTotal++], mlTmp, sizeof(mlNames[0]));
        }
        if (!mlTotal) { Out(ent, argc > 1 ? "^1maplist: ^9No map matches that filter\n" : "^1maplist: ^9No maps found\n"); return 1; }
        qsort(mlNames, mlTotal, sizeof(mlNames[0]), MapListCompare);
        for (mlK = 0; mlK < mlTotal; ++mlK) { mlLen = (int)strlen(mlNames[mlK]); if (mlLen > mlWidth) mlWidth = mlLen; }
        mlWidth += 2;
        mlCols = 110 / mlWidth; if (mlCols < 1) mlCols = 1; if (mlCols > 8) mlCols = 8;
        Out(ent, va("^xmaplist: ^g%i ^9maps - use the name exactly as shown (no .bsp), e.g. ^g!map %s^7\n", mlTotal, mlNames[0]));
        mlMsg[0] = 0;
        for (mlK = 0; mlK < mlTotal; mlK += mlCols) {
            char mlRow[360];
            Q_strncpyz(mlRow, "^9", sizeof(mlRow));
            for (mlCol = 0; mlCol < mlCols && mlK + mlCol < mlTotal; ++mlCol) {
                Com_sprintf(mlCell, sizeof(mlCell), "%-*s", mlWidth, mlNames[mlK + mlCol]);
                Q_strcat(mlRow, sizeof(mlRow), mlCell);
            }
            Q_strcat(mlRow, sizeof(mlRow), "\n");
            if (strlen(mlMsg) + strlen(mlRow) >= 880) {
                Out(ent, mlMsg); mlMsg[0] = 0;
                if (++mlSent >= 40) { mlTruncated = 1; break; }
            }
            Q_strcat(mlMsg, sizeof(mlMsg), mlRow);
        }
        if (mlMsg[0] && !mlTruncated) Out(ent, mlMsg);
        if (mlTruncated) Out(ent, "^1maplist: ^9Too many maps to show, use ^g!maplist [filter]^7\n");
        return 1;
    }
    if (!Q_stricmp(name, "map")) {
        if (argc < 2) { Out(ent, "^9usage: ^g!map [map_name]^7\n"); return 1; }
        if (strchr(argv[1], ';') || strchr(argv[1], '"') || strchr(argv[1], '\n') || strchr(argv[1], '\r')) { Out(ent, "^1map: ^9Invalid map name\n"); return 1; }
        { char nmKeep[MAX_STRING_CHARS], nmCmd[MAX_STRING_CHARS]; trap_Cvar_VariableStringBuffer("nextmap", nmKeep, sizeof(nmKeep)); if(nmKeep[0]) Com_sprintf(nmCmd, sizeof(nmCmd), "map %s;set nextmap \"%s\"\n", argv[1], nmKeep); else Com_sprintf(nmCmd, sizeof(nmCmd), "map %s\n", argv[1]); trap_SendConsoleCommand(EXEC_APPEND, nmCmd); }
        Out(ent, va("^xmap: ^9loading ^7%s\n", argv[1]));
        return 1;
    }
    for (i = 0; i < 5; ++i) {
        if (!Q_stricmp(name, botLevels[i].name)) {
            G_NITMOD_OmniBotCaptureDefaults();
            trap_SendConsoleCommand(EXEC_APPEND, va("cp %s ; bot difficulty %d ; bot moveskill %d\n", botLevels[i].message, botLevels[i].difficulty, botLevels[i].moveskill));
            return 1;
        }
    }
    if (!Q_stricmp(name, "axisflags") || !Q_stricmp(name, "alliesflags") ||
        !Q_stricmp(name, "axisflagsoff") || !Q_stricmp(name, "alliesflagsoff"))
        return FlagsCommand(ent, name, argc, argv);
    if (!Q_stricmp(name, "botwar")) {
        G_NITMOD_OmniBotCaptureBotwar(argc == 2 && atoi(argv[1]) == -1);
        if (argc == 2 && atoi(argv[1]) == -1) { trap_SendConsoleCommand(EXEC_APPEND, "bot botwar -1\n"); return 1; }
        if (argc < 4) { Out(ent, "^g!botwar ^9<botTeam> <humanTeam> <botsPerHuman> (1=Allies 2=Axis Usage: !botwar 1 2 3) <botwaroff = !botwar -1>^7\n"); return 1; }
        trap_SendConsoleCommand(EXEC_APPEND, va("bot botwar %d %d %d\n", atoi(argv[1]), atoi(argv[2]), atoi(argv[3])));
        return 1;
    }
    if (!Q_stricmp(name, "minbots") || !Q_stricmp(name, "maxbots")) {
        if (argc < 2) { Out(ent, va("^9usage: ^g!%s [number]^7\n", name)); return 1; }
        trap_SendConsoleCommand(EXEC_APPEND, va("bot %s %d\n", name, atoi(argv[1])));
        Out(ent, va("^x%s: ^9set to ^7%d\n", name, atoi(argv[1])));
        return 1;
    }
    if (!Q_stricmp(name, "ss")) {
        if (argc < 2) { Out(ent, "^9usage: ^g!ss [name|slot#]^7\n"); return 1; }
        target = VPN_GResolveTarget(argv[1]);
        if (target < 0) { Out(ent, "^1ss: ^9No unique player\n"); return 1; }
        if ((g_entities[target].r.svFlags & SVF_BOT) && CCxAC_GFindSpectator(target) < 0) { Out(ent, "^1ss: ^9Nobody is spectating this bot, nothing captured\n"); return 1; }
        Com_sprintf(cmd, sizeof(cmd), "ccxac_ss %d", target);
        CCxAC_ServerConsoleCommand(cmd);
        Out(ent, va("^xss: ^9screenshot requested for ^7%s\n", g_entities[target].client->pers.netname));
        return 1;
    }
    return 0;
}
