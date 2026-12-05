#include "g_local.h"
#include "g_nitmod_legacy_cvars.h"
#include "g_nitmod_omnibot.h"
#include "g_nitmod_etbot_lifecycle.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

typedef int (*nitmodOmniBotExport_t)(void *functions, int size);

typedef struct {
	void *initialize;
	void *update;
	void *shutdown;
	void *consoleCommand;
	void *sendTrigger;
	void *addBlackboardRecord;
	void *sendEvent;
	void *sendGlobalEvent;
	void *addGoal;
	void *deleteGoal;
	void *updateEntity;
} nitmodOmniBotExports_t;

typedef enum {
	NITMOD_OMNIBOT_UNCHECKED,
	NITMOD_OMNIBOT_NOT_FOUND,
	NITMOD_OMNIBOT_NO_EXPORT,
	NITMOD_OMNIBOT_BAD_EXPORTS,
	NITMOD_OMNIBOT_PROBED
} nitmodOmniBotProbe_t;

static nitmodOmniBotProbe_t omniBotProbe;
static char omniBotProbeError[256];

/*
 * The original 2.3.5 qagame loads the base name "omnibot_et" and requests
 * ExportBotFunctionsFromDLL, interface version 17.  Emscripten's dlopen can
 * only see a side module that the browser preloaded under this exact name.
 *
 * The typed ETInterface adapter owns initialization and gameplay callbacks;
 * this helper only exposes the selected module/path for diagnostics.
 */
const char *G_NITMOD_OmniBotModuleName(void) {
#ifdef __EMSCRIPTEN__
	return "omnibot_et.wasm32.so";
#elif defined(_WIN32)
	return "omnibot_et.dll";
#elif defined(__APPLE__)
	return "omnibot_et_mac.so";
#else
	return "omnibot_et.so";
#endif
}

void G_NITMOD_OmniBotExpectedPath(char *buffer, int bufferSize) {
	char directory[MAX_OSPATH];
	int length;

	if (!buffer || bufferSize <= 0) {
		return;
	}
	trap_Cvar_VariableStringBuffer("omnibot_path", directory, sizeof(directory));
	if (!directory[0]) {
		Q_strncpyz(buffer, G_NITMOD_OmniBotModuleName(), bufferSize);
		return;
	}
	length = (int)strlen(directory);
	Com_sprintf(buffer, bufferSize, "%s%s%s", directory,
		(directory[length - 1] == '/' || directory[length - 1] == '\\') ? "" : "/",
		G_NITMOD_OmniBotModuleName());
}

int G_NITMOD_OmniBotProbe(void) {
	char path[MAX_OSPATH];
	nitmodOmniBotExports_t exports;
	nitmodOmniBotExport_t exportFunctions;
	int result;
#if defined(_WIN32)
	HMODULE library;
#else
	void *library;
#endif

	omniBotProbeError[0] = '\0';
	memset(&exports, 0, sizeof(exports));
	G_NITMOD_OmniBotExpectedPath(path, sizeof(path));
#if defined(_WIN32)
	library = LoadLibraryA(path);
#else
	dlerror();
	library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
	if (!library) {
#if defined(_WIN32)
		Com_sprintf(omniBotProbeError, sizeof(omniBotProbeError), "LoadLibrary error %lu", (unsigned long)GetLastError());
#else
		const char *error = dlerror();
		Q_strncpyz(omniBotProbeError, error ? error : "dlopen failed", sizeof(omniBotProbeError));
#endif
		omniBotProbe = NITMOD_OMNIBOT_NOT_FOUND;
		return 0;
	}

#if defined(_WIN32)
	exportFunctions = (nitmodOmniBotExport_t)GetProcAddress(library, "ExportBotFunctionsFromDLL");
#else
	exportFunctions = (nitmodOmniBotExport_t)dlsym(library, "ExportBotFunctionsFromDLL");
#endif
	if (!exportFunctions) {
		Q_strncpyz(omniBotProbeError, "ExportBotFunctionsFromDLL is missing", sizeof(omniBotProbeError));
		omniBotProbe = NITMOD_OMNIBOT_NO_EXPORT;
	} else {
		result = exportFunctions(&exports, sizeof(exports));
		if (result || !exports.initialize || !exports.update || !exports.shutdown) {
			Com_sprintf(omniBotProbeError, sizeof(omniBotProbeError), "export result=%i, required callbacks incomplete", result);
			omniBotProbe = NITMOD_OMNIBOT_BAD_EXPORTS;
		} else {
			omniBotProbe = NITMOD_OMNIBOT_PROBED;
		}
	}

#if defined(_WIN32)
	FreeLibrary(library);
#else
	dlclose(library);
#endif
	return omniBotProbe == NITMOD_OMNIBOT_PROBED;
}

void G_NITMOD_OmniBotConsoleCommand(void) {
	char action[32];

	trap_Argv(1, action, sizeof(action));
	if (!action[0] || !Q_stricmp(action, "status")) {
		G_NITMOD_OmniBotReportStatus();
		return;
	}
	if (!Q_stricmp(action, "load") || !Q_stricmp(action, "reload")) {
		G_NITMOD_OmniBotProbe();
		G_NITMOD_OmniBotReportStatus();
		return;
	}
	if (!Q_stricmp(action, "unload")) {
		omniBotProbe = NITMOD_OMNIBOT_UNCHECKED;
		omniBotProbeError[0] = '\0';
		trap_Cvar_Set("omnibot_playing", "0");
		G_Printf("Omni-bot probe state cleared\n");
		return;
	}
	G_Printf("usage: omnibot [status|load|reload|unload]\n");
}

void G_NITMOD_OmniBotReportStatus(void) {
	char path[MAX_OSPATH];
	int enabled = G_NITMOD_LegacyCvarInteger("omnibot_enable", 0);
	qboolean loaded = Bot_Interface_IsLoaded();
	const char *loadedPath = Bot_Interface_LibraryPath();

	G_NITMOD_OmniBotExpectedPath(path, sizeof(path));
	G_Printf("Omni-bot status: enabled=%i loaded=%i interface=17 probe=%i\n",
		enabled, loaded, (int)omniBotProbe);
	G_Printf("Omni-bot module: %s\n",
		loadedPath && loadedPath[0] ? loadedPath : path);
	if (omniBotProbeError[0]) {
		G_Printf("Omni-bot probe error: %s\n", omniBotProbeError);
	}
	G_Printf("Omni-bot adapter: typed ETInterface active=%i\n", loaded);
}

/* Difficulte des bots : valeurs de omni-bot.cfg remises a chaque map
 * (annule !botsveryeasy / !botseasy / !botsmed / !botshard / !botsultra). */
static int OmniBotReadCfgValue(const char *section, const char *key, int *out) {
        char directory[MAX_OSPATH], cfgPath[MAX_OSPATH], line[256], cur[64];
        FILE *f;
        int len, found = 0;

        trap_Cvar_VariableStringBuffer("omnibot_path", directory, sizeof(directory));
        if (!directory[0]) {
                return 0;
        }
        len = (int)strlen(directory);
        Com_sprintf(cfgPath, sizeof(cfgPath), "%s%set/user/omni-bot.cfg", directory,
                (directory[len - 1] == '/' || directory[len - 1] == '\\') ? "" : "/");
        f = fopen(cfgPath, "r");
        if (!f) {
                return 0;
        }
        cur[0] = '\0';
        while (fgets(line, sizeof(line), f)) {
                char *p = line, *eq, *k;
                while (*p == ' ' || *p == '\t') {
                        p++;
                }
                if (*p == '[') {
                        char *e = strchr(p, ']');
                        if (e) {
                                *e = '\0';
                                Q_strncpyz(cur, p + 1, sizeof(cur));
                        }
                        continue;
                }
                if (Q_stricmp(cur, section)) {
                        continue;
                }
                eq = strchr(p, '=');
                if (!eq) {
                        continue;
                }
                *eq = '\0';
                k = p + strlen(p);
                while (k > p && (k[-1] == ' ' || k[-1] == '\t')) {
                        *--k = '\0';
                }
                if (!Q_stricmp(p, key)) {
                        *out = atoi(eq + 1);
                        found = 1;
                        break;
                }
        }
        fclose(f);
        return found;
}

/* Appelee par !botsveryeasy..!botsultra AVANT d'envoyer la commande : Omni-bot reecrit
 * omni-bot.cfg avec la nouvelle valeur, il faut donc memoriser l'originale avant. */
void G_NITMOD_OmniBotCaptureDefaults(void) {
        char saved[32];
        int d = 0, m = 0;

        trap_Cvar_VariableStringBuffer("nitmod_botdefaults", saved, sizeof(saved));
        if (saved[0]) {
                return;
        }
        if (OmniBotReadCfgValue("Difficulty", "CurrentDifficulty", &d) &&
            OmniBotReadCfgValue("CombatMovement", "moveskill", &m)) {
                trap_Cvar_Set("nitmod_botdefaults", va("%d %d", d, m));
                G_Printf("Omni-bot: original bot difficulty saved (difficulty %d, moveskill %d)\n", d, m);
        } else {
                G_Printf("^1Omni-bot: cannot read omni-bot.cfg (omnibot_path + /et/user/omni-bot.cfg), original difficulty not saved\n");
        }
}

static void OmniBotRestoreDifficulty(void) {
        char saved[32];
        char *sp;
        int d = 0, m = 0;

        trap_Cvar_VariableStringBuffer("nitmod_botdefaults", saved, sizeof(saved));
        sp = saved[0] ? strchr(saved, ' ') : NULL;
        if (sp) {
                d = atoi(saved);
                m = atoi(sp + 1);
        } else {
                if (!OmniBotReadCfgValue("Difficulty", "CurrentDifficulty", &d) ||
                    !OmniBotReadCfgValue("CombatMovement", "moveskill", &m)) {
                        return;
                }
                trap_Cvar_Set("nitmod_botdefaults", va("%d %d", d, m));
        }
        G_Printf("Omni-bot: bot difficulty restored (difficulty %d, moveskill %d)\n", d, m);
        trap_SendConsoleCommand(EXEC_APPEND, va("bot difficulty %d ; bot moveskill %d\n", d, m));
}

/* !botwar : Omni-bot reecrit [Versus] de omni-bot.cfg. A la premiere utilisation on memorise
 * les valeurs d'origine du proprietaire (cvar nitmod_botwardefaults), puis on les remet a chaque map. */
void G_NITMOD_OmniBotCaptureBotwar(int disabling) {
        char saved[48];
        int team = -1, human = 2, per = 10;

        /* "botwar -1" alors que botwar est deja coupe (cfg de map) : rien ne change,
         * donc rien a restaurer et pas de retrait des bots a la map suivante. */
        if (disabling) {
                int current = -1;
                OmniBotReadCfgValue("Versus", "BotTeam", &current);
                if (current == -1) {
                        return;
                }
        }

        {
                int mb;
                if (OmniBotReadCfgValue("ServerManager", "MaxBots", &mb)) {
                        trap_Cvar_Set("nitmod_maxbotsbackup", va("%d", mb));
                }
        }
        trap_Cvar_Set("nitmod_botwarpending", "1");
        trap_Cvar_VariableStringBuffer("nitmod_botwardefaults", saved, sizeof(saved));
        if (saved[0]) {
                return;
        }
        OmniBotReadCfgValue("Versus", "BotTeam", &team);
        OmniBotReadCfgValue("Versus", "HumanTeam", &human);
        OmniBotReadCfgValue("Versus", "BotsPerHuman", &per);
        trap_Cvar_Set("nitmod_botwardefaults", va("%d %d %d", team, human, per));
        G_Printf("Omni-bot: original botwar saved (BotTeam %d, HumanTeam %d, BotsPerHuman %d)\n", team, human, per);
}

static void OmniBotRestoreBotwar(void) {
        char saved[48];
        int team, human = 2, per = 10;
        char *sp;

        trap_Cvar_VariableStringBuffer("nitmod_botwardefaults", saved, sizeof(saved));
        if (!saved[0]) {
                return;
        }
        {
                char pend[8];
                trap_Cvar_VariableStringBuffer("nitmod_botwarpending", pend, sizeof(pend));
                if (pend[0] != '1') {
                        return;
                }
                trap_Cvar_Set("nitmod_botwarpending", "0");
        }
        team = atoi(saved);
        sp = strchr(saved, ' ');
        if (sp) {
                human = atoi(sp + 1);
                sp = strchr(sp + 1, ' ');
                if (sp) {
                        per = atoi(sp + 1);
                }
        }
        if (team == -1) {
                G_Printf("Omni-bot: botwar restored (off)\n");
                trap_SendConsoleCommand(EXEC_APPEND, "bot botwar -1\n");
        } else {
                G_Printf("Omni-bot: botwar restored (%d %d %d)\n", team, human, per);
                trap_SendConsoleCommand(EXEC_APPEND, va("bot botwar %d %d %d\n", team, human, per));
        }
        {
                char mb[16];
                trap_Cvar_VariableStringBuffer("nitmod_maxbotsbackup", mb, sizeof(mb));
                if (mb[0] && atoi(mb) > 0) {
                        G_Printf("Omni-bot: bots removed and re-added so their names match their team\n");
                        trap_SendConsoleCommand(EXEC_APPEND, va("bot maxbots 0 ; wait %d ; bot maxbots %d\n", 60 + 12 * atoi(mb), atoi(mb)));
                }
        }
}

/* Appelee par g_main.c apres Bot_Interface_Init(), a chaque map. */
void G_NITMOD_OmniBotRestoreDifficulty(void) {
        if (G_NITMOD_LegacyCvarInteger("omnibot_enable", 0)) {
                OmniBotRestoreDifficulty();
                OmniBotRestoreBotwar();
        }
}

void G_NITMOD_OmniBotStartup(void) {
	if (!G_NITMOD_LegacyCvarInteger("omnibot_enable", 0)) {
		trap_Cvar_Set("omnibot_playing", "0");
		return;
	}

	Bot_Interface_InitHandles();
	if (!Bot_Interface_Init()) {
		G_Printf("^1Omni-bot: typed ETInterface initialization failed.\n");
	}
	OmniBotRestoreDifficulty();
	G_NITMOD_OmniBotReportStatus();
}
