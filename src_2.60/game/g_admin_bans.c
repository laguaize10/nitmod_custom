void nitrox_SQLite_FatalError(void);
/* Reconstruit depuis AllocBan (@002e37e0), nitrox_SQLite_InitBansTable (@002dfa10), nitrox_SQLite_LoadBans (@002dfb20),
   nitrox_SQLite_callback_bans (@002df030) et nitrox_SQLite_FindBan (@002dfc20), nitmod 2.3.5 x86_64. */
#include <stdlib.h>
#include <string.h>
#include "g_admin_ban.h"
#include "../sqlite/sqlite3.h"
#include "g_local.h"

#ifndef SQLITE_ROW
#define SQLITE_ROW 100
#endif

extern sqlite3     *db;
extern int          SQLErrCode, numBans;
extern banEntry_t  *Bans[];                 /* terminé par NULL, au plus MAX_BANS */
void SQLiteFatal(int closeViaHelper);       /* g_admin_sql.c */

banEntry_t *AllocBan(int arg)
{
    banEntry_t *b = malloc(sizeof(banEntry_t));
    if (!b) { G_Error("AllocBan() -- FAILED\n"); return NULL; }
    memset(b, 0, sizeof(*b));
    b->pendingAdd = arg;
    return b;
}

void nitrox_SQLite_InitBansTable(void)
{
    static const char sql[] =
        "CREATE TABLE if not exists bans (name char(64), guid char(34), ip char(18), mac char(18), "
        "reason varchar(128), made char(20), expires char(20), banner char(64));";

    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode == 0) return;
    G_LogPrintf("! [SQLite::InitBansTable] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    nitrox_SQLite_FatalError();
}

static const char *Col(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

static int nitrox_SQLite_callback_bans(void *unused, int argc, char **argv, char **cols)
{
    banEntry_t *b;
    (void)unused; (void)argc; (void)cols;

    if (numBans >= MAX_BANS) {
        G_Error("| [SQLite::LoadBans] ERROR: MAX_BANS_EXCEEDED");
        return 0;
    }
    b = AllocBan(0);
    Q_strncpyz(b->name,   Col(argv, 0), sizeof(b->name));
    Q_strncpyz(b->guid,   Col(argv, 1), sizeof(b->guid));
    Q_strncpyz(b->ip,     Col(argv, 2), sizeof(b->ip));
    Q_strncpyz(b->mac,    Col(argv, 3), sizeof(b->mac));
    Q_strncpyz(b->reason, Col(argv, 4), sizeof(b->reason));
    Q_strncpyz(b->made,   Col(argv, 5), sizeof(b->made));
    b->expires = (int)strtol(Col(argv, 6), NULL, 10);
    Q_strncpyz(b->banner, Col(argv, 7), sizeof(b->banner));
    Bans[numBans++] = b;
    return 0;
}

void nitrox_SQLite_LoadBans(void)
{
    char query[32];
    int i;

    numBans = 0;
    for (i = 0; Bans[i]; i++) {          /* libère l'ancienne liste */
        free(Bans[i]);
        Bans[i] = NULL;
    }
    Com_sprintf(query, sizeof(query), "SELECT * FROM bans;");
    SQLErrCode = sqlite3_exec(db, query, nitrox_SQLite_callback_bans, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::LoadBans] Query: \"%s\"\n! ERROR: %s\n", query, sqlite3_errmsg(db));
        return;
    }
    G_LogPrintf("| [SQLite::LoadBans] Loaded %d ban%s\n", numBans, (numBans > 1) ? "s" : "");
}

/* 1 si un ban existe pour ce guid (comparaison sans casse), -1 sinon (y compris en cas d'erreur) */
int nitrox_SQLite_FindBan(const char *guid)
{
    sqlite3_stmt *st = NULL;
    const unsigned char *g;

    if (sqlite3_prepare_v2(db, "SELECT * FROM bans;", -1, &st, NULL) != 0 || !st) return -1;
    while (sqlite3_step(st) == SQLITE_ROW) {
        g = sqlite3_column_text(st, 1);
        if (g && !Q_stricmp(guid, (const char *)g)) { sqlite3_finalize(st); return 1; }
    }
    sqlite3_finalize(st);
    return -1;
}

/* nitrox_InitBansTable (@0021a010) : emballage */
extern int adminSystemEnabled;
void nitrox_InitBansTable(void) { if (adminSystemEnabled) nitrox_SQLite_InitBansTable(); }
