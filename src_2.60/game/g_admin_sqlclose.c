/* Reconstruit depuis nitrox_SQLite_close (@002e00a0) et nitrox_SQLite_FatalError (@002df230), nitmod 2.3.5 x86_64.
   FatalError recopie le corps de close (sans l'appeler) puis desactive le systeme d'admin.
   Equivalent de SQLiteFatal(0) de g_admin_sql.c, a remplacer par nitrox_SQLite_FatalError a l'integration. */
#include "g_admin_sdk.h"

/* ajout : db remis a NULL apres une fermeture reussie (l'original laisse le pointeur libere, un 2e appel le refermerait) */
static void CloseDatabase(void)
{
    SQLErrCode = sqlite3_close(db);
    if (SQLErrCode == 0) {
        G_LogPrintf("| [SQLite::CloseDatabase] Done\n");
        db = NULL;
    } else {
        G_LogPrintf("! [SQLite::CloseDatabase] ERROR: %s\n", sqlite3_errmsg(db));
    }
}

void nitrox_SQLite_close(void)
{
    numUsers = numBans = numMutes = 0;
    if (db == NULL) return;
    CloseDatabase();
}

void nitrox_SQLite_FatalError(void)
{
    G_LogPrintf("! [SQLite::FatalError] Unrecoverable error! Admin system disabled for the current game session!\n");
    numUsers = numBans = numMutes = 0;
    if (db != NULL) CloseDatabase();
    adminSystemEnabled = 0;
}
