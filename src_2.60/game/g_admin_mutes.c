void nitrox_SQLite_FatalError(void);
/* Reconstruit depuis AllocMute (@002e3860), nitrox_SQLite_InitMutesTable (@002e08b0), nitrox_SQLite_LoadMutes (@002e09c0),
   nitrox_SQLite_callback_mutes (@002df130), nitrox_SQLite_FindMute (@002e0ab0) et nitrox_SQLite_SaveMutes (@002e0b60),
   nitmod 2.3.5 x86_64. Un mute a la même structure qu'un ban : le champ "banner" contient ici la colonne "muter". */
#include <stdlib.h>
#include <string.h>
#include "g_admin_ban.h"
#include "../sqlite/sqlite3.h"
#include "g_local.h"

#ifndef SQLITE_ROW
#define SQLITE_ROW 100
#endif

#define MAX_MUTES 0x400
typedef banEntry_t muteEntry_t;

extern sqlite3      *db;
extern int           SQLErrCode, numMutes;
extern muteEntry_t  *Mutes[];               /* terminé par NULL, au plus MAX_MUTES */
void SQLiteFatal(int closeViaHelper);       /* g_admin_sql.c */

muteEntry_t *AllocMute(int arg)
{
    muteEntry_t *m = malloc(sizeof(muteEntry_t));
    if (!m) { G_Error("AllocMute() -- FAILED\n"); return NULL; }
    memset(m, 0, sizeof(*m));
    m->pendingAdd = arg;
    return m;
}

void nitrox_SQLite_InitMutesTable(void)
{
    static const char sql[] =
        "CREATE TABLE if not exists mutes (name char(64), guid char(34), ip char(18), mac char(18), "
        "reason varchar(128), made char(20), expires char(20), muter char(64));";

    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode == 0) return;
    G_LogPrintf("! [SQLite::InitMutesTable] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    nitrox_SQLite_FatalError();
}

static const char *Col(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

static int nitrox_SQLite_callback_mutes(void *unused, int argc, char **argv, char **cols)
{
    muteEntry_t *m;
    (void)unused; (void)argc; (void)cols;

    if (numMutes >= MAX_MUTES) {
        G_Error("| [SQLite::LoadMutes] ERROR: MAX_MUTES_EXCEEDED");
        return 0;
    }
    m = AllocMute(0);
    Q_strncpyz(m->name,   Col(argv, 0), sizeof(m->name));
    Q_strncpyz(m->guid,   Col(argv, 1), sizeof(m->guid));
    Q_strncpyz(m->ip,     Col(argv, 2), sizeof(m->ip));
    Q_strncpyz(m->mac,    Col(argv, 3), sizeof(m->mac));
    Q_strncpyz(m->reason, Col(argv, 4), sizeof(m->reason));
    Q_strncpyz(m->made,   Col(argv, 5), sizeof(m->made));
    m->expires = (int)strtol(Col(argv, 6), NULL, 10);
    Q_strncpyz(m->banner, Col(argv, 7), sizeof(m->banner));      /* colonne muter */
    Mutes[numMutes++] = m;
    return 0;
}

void nitrox_SQLite_LoadMutes(void)
{
    char query[0x40];
    int i;

    numMutes = 0;
    for (i = 0; Mutes[i]; i++) {         /* libère l'ancienne liste */
        free(Mutes[i]);
        Mutes[i] = NULL;
    }
    Com_sprintf(query, sizeof(query), "SELECT * FROM mutes;");
    SQLErrCode = sqlite3_exec(db, query, nitrox_SQLite_callback_mutes, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::LoadMutes] Query: \"%s\"\n! ERROR: %s\n", query, sqlite3_errmsg(db));
        return;
    }
    G_LogPrintf("| [SQLite::LoadMutes] Loaded %d mute%s\n", numMutes, (numMutes > 1) ? "s" : "");
}

/* 1 si un mute existe pour ce guid (comparaison sans casse), -1 sinon (y compris en cas d'erreur) */
int nitrox_SQLite_FindMute(const char *guid)
{
    sqlite3_stmt *st = NULL;
    const unsigned char *g;

    if (sqlite3_prepare_v2(db, "SELECT * FROM mutes", -1, &st, NULL) != 0 || !st) return -1;
    while (sqlite3_step(st) == SQLITE_ROW) {
        g = sqlite3_column_text(st, 1);
        if (g && !Q_stricmp(guid, (const char *)g)) { sqlite3_finalize(st); return 1; }
    }
    sqlite3_finalize(st);
    return -1;
}

static int MuteExists(const char *guid) { return nitrox_SQLite_FindMute(guid) == 1; }

static void ExecLog(char *sql, const char *errFmt)
{
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0) G_LogPrintf(errFmt, sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

/* synchronise la base avec Mutes[] (même principe que SaveBans). Différence avec les bans : un mute à supprimer
   introuvable dans la base garde ses marques pendingAdd / pendingRemove. */
void nitrox_SQLite_SaveMutes(gentity_t *ent)
{
    int i, total = 0, added = 0, removed = 0;
    muteEntry_t *m;

    SQLErrCode = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::SaveMutes::BEGINTRANSACTION] ERROR: %s\n", sqlite3_errmsg(db));
        return;
    }
    SQLErrCode = 0;
    for (i = 0; Mutes[i]; i++) {
        m = Mutes[i];
        total++;
        if (!m->pendingAdd) {
            if (m->pendingRemove && MuteExists(m->guid)) {
                ExecLog(sqlite3_mprintf("DELETE FROM mutes WHERE guid = %Q;\n", m->guid),
                        "! [SQLite::SaveMutes::Delete] Query: \"%s\"\n! ERROR: %s\n");
                removed++;
                m->pendingAdd = m->pendingRemove = 0;
            }
        } else if (!MuteExists(m->guid)) {
            ExecLog(sqlite3_mprintf("INSERT INTO mutes VALUES(%Q, %Q, %Q, %Q, %Q, %Q, %d, %Q);\n",
                                    m->name, m->guid, m->ip, m->mac, m->reason, m->made, m->expires, m->banner),
                    "! [SQLite::SaveMutes::Add] Query: \"%s\"\n! ERROR: %s\n");
            added++;
            m->pendingAdd = m->pendingRemove = 0;
        }
    }
    SQLErrCode = sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
    if (SQLErrCode == 0)
        G_shrubbot_print(ent, va("| Saved %i mutes (%i added, %i removed)\n", total - removed, added, removed));
    else
        G_LogPrintf("! [SQLite::SaveUsers::COMMIT] ERROR: %s\n", sqlite3_errmsg(db));
}

/* ---- enregistrement d'un seul mute et emballages ---- */
/* Reconstruit depuis nitrox_SQLite_SaveMute (@002e1730), nitrox_SaveSingleMute, nitrox_LoadMutes, nitrox_SaveMutes et
   nitrox_InitMutesTable (@0021a030..0021a290). Ici l'original est correct (contrairement à SaveBan) :
   mode 1 insère si le guid est absent de la table, mode 0 supprime s'il est présent. */
extern int adminSystemEnabled;

void nitrox_SQLite_SaveMute(muteEntry_t *m, int mode)
{
    int exists = MuteExists(m->guid);

    if (mode == 1 && !exists)
        ExecLog(sqlite3_mprintf("INSERT INTO mutes VALUES(%Q, %Q, %Q, %Q, %Q, %Q, %d, %Q);\n",
                                m->name, m->guid, m->ip, m->mac, m->reason, m->made, m->expires, m->banner),
                "! [SQLite::SaveMute] Query: \"%s\"\n! ERROR: %s\n");
    else if (mode == 0 && exists)
        ExecLog(sqlite3_mprintf("DELETE FROM mutes WHERE guid = %Q;\n", m->guid),
                "! [SQLite::SaveMute] Query: \"%s\"\n! ERROR: %s\n");
    m->pendingAdd = 0;
    m->pendingRemove = 0;
}

void nitrox_SaveSingleMute(muteEntry_t *m, int mode) { if (adminSystemEnabled) nitrox_SQLite_SaveMute(m, mode); }
void nitrox_LoadMutes(void)                          { if (adminSystemEnabled) nitrox_SQLite_LoadMutes(); }
void nitrox_SaveMutes(gentity_t *ent)                { if (adminSystemEnabled) nitrox_SQLite_SaveMutes(ent); }
void nitrox_InitMutesTable(void)                     { if (adminSystemEnabled) nitrox_SQLite_InitMutesTable(); }
