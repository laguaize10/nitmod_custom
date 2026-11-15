/* Reconstruit depuis nitrox_SQLite_FindUserFast (@002e0fb0), nitrox_SQLite_FindUserFastIndex (@002e0f20) et
   nitrox_SQLite_LoadSingleUser (@002e2e40), nitmod 2.3.5 x86_64. */
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"

extern vmCvar_t n_UserDBSync;                    /* seul .integer est utilise */
int nitrox_SQLite_callback_FindUserFast(void *, int, char **, char **);
int nitrox_SQLite_callback_loadsingleuser(void *, int, char **, char **);

/* 1 si un utilisateur a ce GUID. L'original formate avec '%s' (tampon de 0x60) ; ici %Q (le GUID vient du client) */
int nitrox_SQLite_FindUserFast(const char *guid)
{
    char *sql;

    userExistsSQL = 0;
    sql = sqlite3_mprintf("SELECT COUNT(*) FROM users WHERE guid = %Q LIMIT 1;", guid);
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_FindUserFast, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::FindUserByGUID] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    return userExistsSQL;
}

/* 1 si un utilisateur a cet id ; l'original compare id = '%i' (texte), ici %d */
int nitrox_SQLite_FindUserFastIndex(int id)
{
    char *sql;

    userExistsSQL = 0;
    sql = sqlite3_mprintf("SELECT COUNT(*) FROM users WHERE id = %d;", id);
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_FindUserFast, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::FindUserByIndex] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    return userExistsSQL;
}

/* recharge depuis la base la fiche du joueur (synchronisation n_UserDBSync) ; ignore les bots (ent+0x128 & 8) */
void nitrox_SQLite_LoadSingleUser(gentity_t *ent)
{
    char *sql;
    const char *guid;
    int i;

    if (!adminSystemEnabled || !ent || n_UserDBSync.integer == 0) return;
    if (!ent->client || (ent->r.svFlags & SVF_BOT)) return;
    guid = G_NITMOD_AccountGuid(ent->s.clientNum);   /* original : client+0x620 */
    if (!guid) guid = "";

    for (i = 0; Users[i]; i++) {
        if (strcmp(Users[i]->guid, guid) == 0) {      /* strcmp, sensible a la casse, comme l'original */
            SingleUser = Users[i];
            sql = sqlite3_mprintf("SELECT * FROM users WHERE guid = %Q;", guid);
            SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_loadsingleuser, NULL, NULL) : 1;
            if (SQLErrCode != 0 && sql)
                G_LogPrintf("! [SQLite::LoadUser] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
            sqlite3_free(sql);
            break;
        }
    }
    SingleUser = NULL;      /* l'original sort sans le remettre a 0 si la requete echoue ; ici toujours remis a 0 */
}
