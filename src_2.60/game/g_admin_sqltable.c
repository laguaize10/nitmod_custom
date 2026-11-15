/* Reconstruit depuis nitrox_SQLite_TableExists (@002e18e0), nitmod 2.3.5 x86_64. */
#include "g_admin_sdk.h"

int  nitrox_SQLite_callback_TableExists(void *, int, char **, char **);

/* arrêt de l'original : SQLiteFatal(0) -> nitrox_SQLite_FatalError */
static void AbortDatabase(void) { nitrox_SQLite_FatalError(); }

/* 1 si la table existe, 0 sinon (et 0 après erreur SQL : le bloc d'arrêt de l'original est FatalError) */
int nitrox_SQLite_TableExists(const char *name)
{
    char sql[0x200];

    TableExists = 0;
    memset(sql, 0, sizeof(sql));
    Com_sprintf(sql, sizeof(sql),
                "SELECT count(*) FROM 'sqlite_master' WHERE type='table' AND name='%s';", name);
    SQLErrCode = sqlite3_exec(db, sql, nitrox_SQLite_callback_TableExists, NULL, NULL);
    if (SQLErrCode == 0) return TableExists;
    G_LogPrintf("! [SQLite::TableExists] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    AbortDatabase();
    return 0;
}
