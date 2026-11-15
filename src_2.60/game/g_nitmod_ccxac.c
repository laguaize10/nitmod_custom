/* Pont C <-> C++ du serveur CCxAC : implemente ccxac/ccxac_gbridge.h avec g_local.h. */

#include "g_local.h"
#include "g_nitmod_accounts.h"
#include "g_nitmod_database.h"
#include "nitmod_database.h"
#include "ccxac/ccxac_gbridge.h"
#ifndef __EMSCRIPTEN__
#include <sys/types.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define CCXAC_MKDIR(path) _mkdir(path)
#else
#include <unistd.h>
#define CCXAC_MKDIR(path) mkdir(path, 0700)
#endif
#endif

static int CCxACValid(int n) {
    return n >= 0 && n < MAX_CLIENTS && g_entities[n].client;
}

int CCxAC_GMilliseconds(void) { return trap_Milliseconds(); }
int CCxAC_GGameTime(void) { return level.time; }
int CCxAC_GMaxClients(void) { return level.maxclients; }

int CCxAC_GClientConnected(int n) {
    return CCxACValid(n) && g_entities[n].client->pers.connected == CON_CONNECTED;
}

int CCxAC_GClientIsBot(int n) {
    return CCxACValid(n) && (g_entities[n].r.svFlags & SVF_BOT) != 0;
}

/* Humain connecte, en spectateur, qui suit le bot botNum (sinon -1). */
int CCxAC_GFindSpectator(int botNum) {
    int i;
    if (!CCxACValid(botNum)) return -1;
    for (i = 0; i < level.maxclients; ++i) {
        if (i == botNum || !CCxACValid(i)) continue;
        if (g_entities[i].r.svFlags & SVF_BOT) continue;
        if (g_entities[i].client->pers.connected != CON_CONNECTED) continue;
        if (g_entities[i].client->sess.sessionTeam != TEAM_SPECTATOR) continue;
        if (g_entities[i].client->sess.spectatorState != SPECTATOR_FOLLOW) continue;
        if (g_entities[i].client->sess.spectatorClient == botNum) return i;
    }
    return -1;
}

void CCxAC_GClientName(int n, char *buf, int size) {
    if (size <= 0) return;
    buf[0] = '\0';
    if (CCxACValid(n)) Q_strncpyz(buf, g_entities[n].client->pers.netname, size);
}

void CCxAC_GClientGuid(int n, char *buf, int size) {
    nitmodDatabaseAccount_t account;
    if (size <= 0) return;
    buf[0] = '\0';
    if (CCxACValid(n) && G_NITMOD_ClientAccount(n, &account))
        Q_strncpyz(buf, account.user.guid, size);
}

void CCxAC_GClientIp(int n, char *buf, int size) {
    nitmodDatabaseAccount_t account;
    if (size <= 0) return;
    buf[0] = '\0';
    if (CCxACValid(n) && G_NITMOD_ClientAccount(n, &account))
        Q_strncpyz(buf, account.ip, size);
}

void CCxAC_GClientMac(int n, char *buf, int size) {
    nitmodDatabaseAccount_t account;
    if (size <= 0) return;
    buf[0] = '\0';
    if (CCxACValid(n) && G_NITMOD_ClientAccount(n, &account))
        Q_strncpyz(buf, account.mac, size);
}

void CCxAC_GClientInfoValue(int n, const char *key, char *buf, int size) {
    char info[MAX_INFO_STRING];
    if (size <= 0) return;
    buf[0] = '\0';
    if (!CCxACValid(n)) return;
    trap_GetUserinfo(n, info, sizeof(info));
    Q_strncpyz(buf, Info_ValueForKey(info, key), size);
}

int CCxAC_GMessageStatus(int n) {
    return CCxACValid(n) ? (int)trap_MessageStatus(n) : 0;
}

void CCxAC_GSendMessage(int n, const char *data, int len) {
    static char message[MAX_BINARY_MESSAGE];
    if (!CCxACValid(n) || !data || len <= 0 || len > (int)sizeof(message)) return;
    memcpy(message, data, len);
    trap_SendMessage(n, message, len);
}

void CCxAC_GKick(int n, const char *reason) {
    if (!CCxACValid(n)) return;
    trap_DropClient(n, reason ? reason : "^9CCxAC VIOLATION", 0);
}

/* Fichiers : renvoie les octets lus/ecrits, -1 erreur, -2 trop grand (lecture). */
int CCxAC_GFileRead(const char *path, char *buf, int size) {
    fileHandle_t f = 0;
    int len = trap_FS_FOpenFile(path, &f, FS_READ);
    if (len < 0 || !f) {
        if (f) trap_FS_FCloseFile(f);
        return -1;
    }
    if (len > size) {
        trap_FS_FCloseFile(f);
        return -2;
    }
    if (len > 0) trap_FS_Read(buf, len, f);
    trap_FS_FCloseFile(f);
    return len;
}

static int CCxACWrite(const char *path, const char *data, int len, fsMode_t mode) {
    fileHandle_t f = 0;
    int written;
    trap_FS_FOpenFile(path, &f, mode);
    if (!f) return -1;
    written = trap_FS_Write(data, len, f);
    trap_FS_FCloseFile(f);
    return written;
}

int CCxAC_GFileWrite(const char *path, const char *data, int len) {
    return CCxACWrite(path, data, len, FS_WRITE);
}

int CCxAC_GFileAppend(const char *path, const char *data, int len) {
    return CCxACWrite(path, data, len, FS_APPEND);
}

void CCxAC_GCvarGet(const char *name, char *buf, int size) {
    if (size <= 0) return;
    buf[0] = '\0';
    trap_Cvar_VariableStringBuffer(name, buf, size);
}

void CCxAC_GCvarSet(const char *name, const char *value) {
    trap_Cvar_Set(name, value);
}

void CCxAC_GPrint(const char *msg) {
    G_Printf("%s", msg);
}

void CCxAC_GPrintClient(int n, const char *msg) {
    char text[900];
    int i;
    if (!CCxACValid(n)) return;
    Q_strncpyz(text, msg, sizeof(text));
    for (i = 0; text[i]; ++i)
        if (text[i] == '"') text[i] = '\'';
    trap_SendServerCommand(n, va("print \"%s\"", text));
}

/* ---- Alerte admins : meme filtre que l'alerte admin d'origine (permission 0xd) ---- */
void CCxAC_GAlertAdmins(const char *msg) {
    char text[400], command[460];
    int n, i;
    Q_strncpyz(text, msg, sizeof(text));
    for (i = 0; text[i]; ++i)
        if (text[i] == '"' || text[i] == '\n' || text[i] == '\r') text[i] = ' ';
    Com_sprintf(command, sizeof(command), "lc \"%s\" -2", text);
    for (n = 0; n < level.maxclients && n < MAX_CLIENTS; ++n) {
        gentity_t *other = &g_entities[n];
        if ((other->r.svFlags & SVF_BOT) || !other->client) continue;
        if (other->client->pers.connected != CON_CONNECTED) continue;
        if (!nitrox_CheckPermission(other, 0xd)) continue;
        trap_SendServerCommand(n, command);
    }
}

/* Admin = meme permission (0xd) que l'alerte admin ci-dessus. Humains seulement. */
int CCxAC_GIsAdmin(int n) {
    if (!CCxACValid(n)) return 0;
    if (g_entities[n].r.svFlags & SVF_BOT) return 0;
    if (g_entities[n].client->pers.connected != CON_CONNECTED) return 0;
    return nitrox_CheckPermission(&g_entities[n], 0xd) ? 1 : 0;
}

void CCxAC_GLog(const char *line) {
    if (level.logFile && line) trap_FS_Write(line, (int)strlen(line), level.logFile);
}

/* ---- Ban permanent : sequence de ban d'origine, drop par callback ---- */
typedef struct {
    int client;
    unsigned int generation;
    char guid[34];
    char reason[256];
} ccxacBanCommit_t;

static char ccxacBanPending[MAX_CLIENTS];

static void CCxACBanCommitted(int success, const void *context) {
    const ccxacBanCommit_t *ban = (const ccxacBanCommit_t *)context;
    nitmodDatabaseAccount_t account;
    int n = ban->client;
    int same = CCxACValid(n) && ccxacBanPending[n] &&
        G_NITMOD_AccountConnectionGeneration(n) == ban->generation;
    if (same) ccxacBanPending[n] = 0;
    if (!success) {
        G_LogPrintf("[CCxAC] permanent ban could not be persisted for slot %i\n", n);
        return;
    }
    if (!same || g_entities[n].client->pers.connected != CON_CONNECTED ||
        !G_NITMOD_ClientAccount(n, &account) || Q_stricmp(account.user.guid, ban->guid)) {
        G_LogPrintf("[CCxAC] permanent ban persisted for disconnected account %s\n", ban->guid);
        return;
    }
    trap_DropClient(n, va("%s", ban->reason), 0);
}

int CCxAC_GBan(int n, const char *guid, const char *reason) {
    nitmodDatabaseAccount_t account;
    nitmodDatabasePenalty_t penalty;
    ccxacBanCommit_t commit;
    qtime_t now;
    int length;
    void *before;

    if (!CCxACValid(n) || !guid || !guid[0]) return 0;
    if (ccxacBanPending[n]) return 1;
    if (!G_NITMOD_ClientAccount(n, &account) || !trap_RealTime(&now)) return 0;
    if (Q_stricmp(account.user.guid, guid)) return 0; /* slot reutilise */

    memset(&penalty, 0, sizeof(penalty));
    Q_strncpyz(penalty.name, account.user.name, sizeof(penalty.name));
    Q_strncpyz(penalty.guid, account.user.guid, sizeof(penalty.guid));
    Q_strncpyz(penalty.ip, account.ip, sizeof(penalty.ip));
    Q_strncpyz(penalty.mac, account.mac, sizeof(penalty.mac));
    Q_strncpyz(penalty.actor, "CCxAC_AutoBan", sizeof(penalty.actor));
    Q_strncpyz(penalty.reason, reason ? reason : "^9CCxAC VIOLATION", sizeof(penalty.reason));
    Com_sprintf(penalty.made, sizeof(penalty.made), "%02d/%02d/%02d %02d:%02d:%02d",
        now.tm_mon + 1, now.tm_mday, (now.tm_year + 1900) % 100,
        now.tm_hour, now.tm_min, now.tm_sec);

    before = NITMOD_DBExport(&length);
    if (!before) return 0;
    if (NITMOD_DBPenaltySave(0, &penalty, 1) <= 0) {
        if (!NITMOD_DBInstallWorking(before, length))
            G_Error("SQLite cannot restore failed CCxAC ban preparation");
        NITMOD_DBFreeExport(before);
        return 0;
    }
    memset(&commit, 0, sizeof(commit));
    commit.client = n;
    commit.generation = G_NITMOD_AccountConnectionGeneration(n);
    Q_strncpyz(commit.guid, penalty.guid, sizeof(commit.guid));
    Q_strncpyz(commit.reason, penalty.reason, sizeof(commit.reason));
    /* La completion peut etre synchrone : marquer en attente d'abord. */
    ccxacBanPending[n] = 1;
    G_NITMOD_DatabaseCommit(before, length, CCxACBanCommitted, &commit, sizeof(commit));
    return 1;
}

void CCxAC_GBanReset(int n) {
    if (n >= 0 && n < MAX_CLIENTS) ccxacBanPending[n] = 0;
}

/* Cree fs_homepath/fs_game/CCxAC et CCxAC/screenshots (0700). 1 = les deux existent. */
static int CCxACMakeDir(const char *name) {
#ifndef __EMSCRIPTEN__
	char home[MAX_OSPATH], game[MAX_OSPATH], path[MAX_OSPATH];
	struct stat info;
	trap_Cvar_VariableStringBuffer("fs_homepath", home, sizeof(home));
	trap_Cvar_VariableStringBuffer("fs_game", game, sizeof(game));
	Com_sprintf(path, sizeof(path), "%s/%s/%s", home, game, name);
	if (stat(path, &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR) return 1;
	return CCXAC_MKDIR(path) == 0 ? 1 : 0;
#else
	(void)name;
	return 1;
#endif
}

int CCxAC_GCreateDirectories(void) {
	if (CCxACMakeDir("CCxAC") == 0) return 0;
	return CCxACMakeDir("CCxAC/screenshots");
}
