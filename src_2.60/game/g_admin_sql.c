/* Reconstruit depuis nitrox_SQLite_SaveUser (@002e3070) et nitrox_SQLite_CheckDBVersion (@002e0120),
   nitmod 2.3.5 x86_64. */
#include "g_admin_sdk.h"

int  nitrox_SQLite_callback_FindUserFast(void *, int, char **, char **);
int  nitrox_SQLite_callback_CheckDBVersion(void *, int, char **, char **);
void nitrox_SQLite_close(void);
void nitrox_SQLite_ReloadUser(adminUser_t *u);
adminLevel_t *nitrox_LevelPointer(int level);

#define SAVEUSER_DELETE 0     /* noms de moi : valeurs 0/1/2 du 2e paramètre de l'original */
#define SAVEUSER_SAVE   1     /* ajoute si absent (sans avertissement), sinon met à jour */
#define SAVEUSER_UPDATE 2     /* met à jour ; si absent : avertissement puis ajout */

/* exécute sql, journalise en cas d'erreur, libère sql ; renvoie 1 si OK */
static int ExecOrLog(char *sql, const char *errFmt)
{
    int ok;
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    ok = (SQLErrCode == 0);
    if (!ok) G_LogPrintf(errFmt, sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    return ok;
}

void nitrox_SQLite_SaveUser(adminUser_t *u, int mode)
{
    char *sql;
    int doInsert = 0, doUpdate = 0;
    int lvl = u->level ? u->level->level : 0;      /* ajout : l'original déréférence sans test */

    userExistsSQL = 0;
    sql = sqlite3_mprintf("SELECT COUNT(*) FROM users WHERE guid = %Q LIMIT 1;", u->guid);
    SQLErrCode = sqlite3_exec(db, sql, nitrox_SQLite_callback_FindUserFast, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::FindUserByGUID] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);

    if (mode == SAVEUSER_UPDATE) {
        if (!userExistsSQL) {
            G_LogPrintf("! [SQLite::SaveUser::Update] WARNING: Tried to update a non-existing user. Adding...\n");
            doInsert = 1;
        } else doUpdate = 1;
    } else if (mode == SAVEUSER_SAVE) {
        if (!userExistsSQL) doInsert = 1; else doUpdate = 1;
    } else if (mode == SAVEUSER_DELETE && userExistsSQL) {
        if (!ExecOrLog(sqlite3_mprintf("DELETE FROM users WHERE guid = %Q;\n", u->guid),
                       "! [SQLite::SaveUser::Delete] Query: \"%s\"\n! ERROR: %s\n"))
            return;
    }

    /* %Q met les valeurs entre quotes simples et les échappe ; l'original utilisait sprintf avec "%s" */
    if (doInsert) {
        if (!ExecOrLog(sqlite3_mprintf(
                "INSERT INTO users VALUES(NULL, %Q, %Q, %Q, %d, %Q, %Q, %Q, %Q, %Q, %d, %Q, %Q);\n",
                u->name, u->guid, u->ip, lvl, u->cmds, u->gtext, u->gsound, u->mac, u->xp,
                u->timestamp, u->login, u->password),
                "! [SQLite::SaveUser::Add] Query: \"%s\"\n! ERROR: %s\n"))
            return;
        nitrox_SQLite_ReloadUser(u);
    } else if (doUpdate) {
        if (!ExecOrLog(sqlite3_mprintf(
                /* cohabitation : le moteur NITMOD_DB possede xp, name, ip, mac, timestamp, login, password */
                "UPDATE users SET level = %d, flags = %Q, gtext = %Q, gsound = %Q WHERE guid = %Q;\n",
                lvl, u->cmds, u->gtext, u->gsound, u->guid),
                "! [SQLite::SaveUser::Update] Query: \"%s\"\n! ERROR: %s\n"))
            return;
    }

    u->toDelete = 0;
    u->dirty = 0;
}

/* ---- migration de la base : PRAGMA user_version 1 -> 2 ---- */

/* Arrêt de l'original (CheckDBVersion @002e0120, vérifié contre Ghidra).
 * closeViaHelper != 0 : message FatalError, puis nitrox_SQLite_close(), puis drapeau admin à 0 ;
 * sinon nitrox_SQLite_FatalError() (message, compteurs à 0, fermeture de db, drapeau à 0). */
static void AbortDatabase(int closeViaHelper)
{
    if (closeViaHelper) {
        G_LogPrintf("! [SQLite::FatalError] Unrecoverable error! Admin system disabled for the current game session!\n");
        nitrox_SQLite_close();
        adminSystemEnabled = 0;
    } else {
        nitrox_SQLite_FatalError();
    }
}

typedef struct { const char *sql; const char *errFmt; int closeViaHelper; } migStep_t;

#define COPY_COLS \
    "(`flags`,`gsound`,`gtext`,`guid`,`ip`,`level`,`login`,`mac`,`name`,`password`,`timestamp`,`xp`) " \
    "SELECT `flags`,`gsound`,`gtext`,`guid`,`ip`,`level`,`login`,`mac`,`name`,`password`,`timestamp`,`xp` FROM `users`;"

static const migStep_t migSteps[] = {
  { "CREATE TABLE `users_tmp` (`id` INTEGER, `name` char(64), `guid` varchar(33), `ip` char(15), `level` INT, "
    "`flags` varchar(1024), `gtext` varchar(128), `gsound` varchar(64), `mac` char(17), `xp` varchar(1024), "
    "`timestamp` INT, `login` char(32), `password` char(40), PRIMARY KEY(`id` AUTOINCREMENT));",
    "! [SQLite::AlterUsersTable::CreateTempTable] ERROR: %s\n", 0 },
  { "INSERT INTO `users_tmp` " COPY_COLS,
    "! [SQLite::AlterUsersTable::DuplicateTable] ERROR: %s\n", 0 },
  /* NB : cette requête ne supprime qu'UNE ligne (id = sous-requête scalaire). Elle ne gère donc
     que le cas d'un seul guid en double, avec exactement 2 copies (testé sous SQLite). */
  { "DELETE FROM users_tmp WHERE id = (SELECT min(id) FROM users_tmp GROUP BY guid HAVING count(*) > 1);",
    "! [SQLite::AlterUsersTable::DeleteDuplicates] ERROR: %s\n", 0 },
  { "DROP TABLE `users`;",
    "! [SQLite::AlterUsersTable::DropTable] ERROR: %s\n", 1 },
  { "ALTER TABLE `users_tmp` RENAME TO `users`;",
    "! [SQLite::AlterUsersTable::RenameTable] ERROR: %s\n", 1 },
  { "CREATE TABLE `users_tmp2` (`id` INTEGER, `name` char(64), `guid` varchar(33) UNIQUE, `ip` char(15), "
    "`level` INT, `flags` varchar(1024), `gtext` varchar(128), `gsound` varchar(64), `mac` char(17), "
    "`xp` varchar(1024), `timestamp` INT, `login` char(32), `password` char(40), PRIMARY KEY(`id` AUTOINCREMENT));",
    "! [SQLite::AlterUsersTable::CreateTempTable2] ERROR: %s\n", 1 },
  { "INSERT INTO `users_tmp2` " COPY_COLS,
    "! [SQLite::AlterUsersTable::DuplicateTable2] ERROR: %s\n", 1 },
  { "DROP TABLE `users`;",
    "! [SQLite::AlterUsersTable::DropTable] ERROR: %s\n", 1 },
  { "ALTER TABLE `users_tmp2` RENAME TO `users`;",
    "! [SQLite::AlterUsersTable::RenameTable] ERROR: %s\n", 1 },
  { "CREATE INDEX `users_guid` ON `users` (`guid`);",
    "! [SQLite::AlterUsersTable::CreateIndex] ERROR: %s\n", 1 },
  { "PRAGMA user_version=2;",
    "! [SQLite::UpdateDatabase] ERROR: %s\n", 1 },
};

void nitrox_SQLite_CheckDBVersion(void)
{
    size_t i;

    DBVersion = -1;
    SQLErrCode = sqlite3_exec(db, "PRAGMA user_version", nitrox_SQLite_callback_CheckDBVersion, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::CheckDBVersion] Query: \"%s\"\n! ERROR: %s\n", "PRAGMA user_version", sqlite3_errmsg(db));
        AbortDatabase(0);
        return;
    }
    G_LogPrintf("| [SQLite::CheckDBVersion] N!tmod SQLite DB version: %d\n", DBVersion);
    if (DBVersion == 2) return;

    /* l'original oublie l'argument de "%i" ; ici on passe DBVersion */
    G_LogPrintf("| [SQLite::CheckDBVersion] Updating N!tmod SQLite DB to version 2 (old: %i)\n", DBVersion);
    if (DBVersion != 1) return;       /* seule la migration 1 -> 2 existe ; toute autre version (0 compris) est laissée telle quelle */

    SQLErrCode = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::AlterUsersTable::BEGINTRANSACTION] ERROR: %s\n", sqlite3_errmsg(db));
        return;
    }
    for (i = 0; i < sizeof(migSteps) / sizeof(migSteps[0]); i++) {
        SQLErrCode = sqlite3_exec(db, migSteps[i].sql, NULL, NULL, NULL);
        if (SQLErrCode != 0) {
            G_LogPrintf(migSteps[i].errFmt, sqlite3_errmsg(db));
            AbortDatabase(migSteps[i].closeViaHelper);
            return;
        }
    }
    SQLErrCode = sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::SaveUsers::COMMIT] ERROR: %s\n", sqlite3_errmsg(db));
}

/* ---- ouverture de la base et création de la table users ---- */
/* Reconstruit depuis nitrox_SQLite_init (@002e0690), nitrox_InitUsersTable (@00219fe0),
   nitrox_SQLite_callback_CheckDBVersion (@002de8f0) et nitrox_SQLite_InitUsersTable (@002df2c0). */

extern vmCvar_t n_SQLiteDBPath;
void nitrox_SQLite_InitRecordsTable(void);

int nitrox_SQLite_callback_CheckDBVersion(void *unused, int argc, char **argv, char **cols)
{
    (void)unused; (void)argc; (void)cols;
    DBVersion = (int)strtol(argv[0], NULL, 10);
    return 0;
}

void nitrox_SQLite_init(void)
{
    char home[4096], game[4096];

    SQLErrCode = 0;
    numUsers = numBans = numMutes = 0;

    if (n_SQLiteDBPath.string[0] && Q_stricmp(n_SQLiteDBPath.string, "none") != 0) {
        if (!strstr(n_SQLiteDBPath.string, ".sqlite")) {
            G_LogPrintf("! [SQLite::OpenDatabase] Cvar \"n_SQLiteDBPath\" has invalid value!\n"
                        "! [SQLite::Init] Trying to use default folder and database!\n");
            trap_Cvar_VariableStringBuffer("fs_homepath", home, sizeof(home));
            trap_Cvar_VariableStringBuffer("fs_game", game, sizeof(game));
            G_LogPrintf("%s", va("| [SQLite::OpenDatabase] Default folder :\n%s/%s/NITMOD_DB.sqlite\n", home, game));
            trap_Cvar_Set("n_SQLiteDBPath", va("%s/%s/NITMOD_DB.sqlite", home, game));
            /* ajout : trap_Cvar_Set ne met pas à jour le vmCvar ; l'original ouvre donc (probablement)
               encore l'ancienne valeur invalide */
            trap_Cvar_Update(&n_SQLiteDBPath);
        }
        {   /* ajout : meme fichier que le moteur NITMOD_DB (chemin OS reel), sinon n_SQLiteDBPath */
            extern const char *G_NITMOD_DatabaseNativePath(void);
            const char *np = G_NITMOD_DatabaseNativePath();
            SQLErrCode = sqlite3_open((np && np[0]) ? np : n_SQLiteDBPath.string, &db);
        }
        if (SQLErrCode == 0) {
            G_LogPrintf("| [SQLite::OpenDatabase] Done!\n");
            nitrox_SQLite_CheckDBVersion();      /* appelé AVANT la création des tables */
            return;
        }
        G_LogPrintf("! [SQLite::OpenDatabase] ERROR: %s\n", sqlite3_errmsg(db));
        AbortDatabase(0);
        return;
    }
    adminSystemEnabled = 0;
    G_LogPrintf("! [SQLite::OpenDatabase] Cvar \"n_SQLiteDBPath\" has no or 'none' value.\n"
                "! [SQLite::Init] ADMIN SYSTEM DISABLED!\n");
}

/* crée la table au format version 1 (sans colonne id) */
void nitrox_SQLite_InitUsersTable(void)
{
    static const char sql[] =
        "CREATE TABLE if not exists users (name char(64), guid varchar(33), ip char(15), level INT, "
        "flags varchar(1024), gtext varchar(128), gsound varchar(64), mac char(17), xp varchar(255), "
        "timestamp INT, login char(32), password char(40));";

    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode == 0) return;
    G_LogPrintf("! [SQLite::InitUsersTable] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    AbortDatabase(0);
}

void nitrox_InitUsersTable(void)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_InitUsersTable();
    nitrox_SQLite_InitRecordsTable();
}

/* ---- reload d'un utilisateur et renumérotation des niveaux ---- */
/* Reconstruit depuis nitrox_SQLite_ReloadUser (@002e2f70) et nitrox_SQLite_MigrateUsers (@002e3380). */

extern adminUser_t *SingleUser;                 /* fiche ciblée, lue par le callback loadsingleuser */
extern adminUser_t *Users[];
int nitrox_SQLite_callback_loadsingleuser(void *, int, char **, char **);   /* non lu */

void nitrox_SQLite_ReloadUser(adminUser_t *u)
{
    int i;
    char *sql;

    if (!u || !adminSystemEnabled) return;

    for (i = 0; Users[i]; i++) {
        if (strcmp(Users[i]->guid, u->guid) == 0) {      /* retrouve la fiche chargée par son guid */
            SingleUser = Users[i];
            sql = sqlite3_mprintf("SELECT * FROM users WHERE guid = %Q;", u->guid);
            SQLErrCode = sqlite3_exec(db, sql, nitrox_SQLite_callback_loadsingleuser, NULL, NULL);
            if (SQLErrCode != 0) {
                G_LogPrintf("! [SQLite::ReloadUser] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
                sqlite3_free(sql);
                return;     /* verifie Ghidra @002e2f70 : SingleUser reste positionne en cas d'erreur */
            }
            sqlite3_free(sql);
            break;
        }
    }
    SingleUser = NULL;
}

/* remplace le niveau oldLevel par newLevel pour tous les utilisateurs */
void nitrox_SQLite_MigrateUsers(int oldLevel, int newLevel)
{
    char *sql;

    if (!adminSystemEnabled) return;
    sql = sqlite3_mprintf("UPDATE users SET level = %d WHERE level = %d;", newLevel, oldLevel);
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::MigrateUsers] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

/* ---- table des records de map + versions de la base ---- */
/* Reconstruit depuis nitrox_SQLite_InitRecordsTable (@002e1a20), nitmod 2.3.5 x86_64.
   user_version : 0 = base d'origine, 1 = records avec colonnes rspree, 2 = users avec id (migration ci-dessus). */

extern vmCvar_t n_mapRecords;                    /* seul .integer est utilisé */
extern int      TableExists;
int nitrox_SQLite_callback_TableExists(void *, int, char **, char **);   /* non lu : renseigne TableExists */

void nitrox_SQLite_InitRecordsTable(void)
{
    static const char check[] =
        "SELECT count(*) FROM 'sqlite_master' WHERE type='table' AND name='records';";
    const char *sql = "";                        /* requête finale ; vide = rien à faire */

    if (!adminSystemEnabled) return;
    if (n_mapRecords.integer == 0) return;       /* records désactivés */

    TableExists = 0;
    SQLErrCode = sqlite3_exec(db, check, nitrox_SQLite_callback_TableExists, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::TableExists] Query: \"%s\"\n! ERROR: %s\n", check, sqlite3_errmsg(db));
        AbortDatabase(0);
        return;       /* l'original continue ici et exécute le CREATE sur la base déjà fermée */
    }

    if (TableExists) {
        if (DBVersion == 1) { SQLErrCode = 0; return; }
        if (DBVersion == 0)
            sql = "PRAGMA user_version = 1; ALTER TABLE records ADD COLUMN maxrspreeholder varchar(64); "
                  "ALTER TABLE records ADD COLUMN maxrspree INT DEFAULT 0; "
                  "ALTER TABLE records ADD COLUMN maxrspreedate varchar(32);";
        /* autre version (2...) : requête vide */
    } else {
        sql = "CREATE TABLE if not exists records (map varchar(64), maxspreeholder varchar(64), maxspree INT, "
              "maxspreedate varchar(32), maxfragsholder varchar(64), maxfrags INT, maxfragsdate varchar(32), "
              "maxrspreeholder varchar(64), maxrspree INT, maxrspreedate varchar(32)); PRAGMA user_version = 1;";
    }

    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::InitRecordsTable] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
}

/* ---- callbacks sqlite3_exec ---- */
/* Reconstruit depuis nitrox_SQLite_callback_loadsingleuser (@002deae0),
   nitrox_SQLite_callback_FindUserFast (@002de920) et nitrox_SQLite_callback_TableExists (@002de950). */

static const char *ColS(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

/* recopie la ligne SQL dans SingleUser ; renvoie non-nul (= abandon de sqlite3_exec) si SingleUser est NULL.
   Différence avec callback_users : pas de repli sur le niveau 0 si le niveau n'existe pas,
   et dirty n'est pas touché. */
int nitrox_SQLite_callback_loadsingleuser(void *unused, int argc, char **argv, char **cols)
{
    adminUser_t *u = SingleUser;
    (void)unused; (void)argc; (void)cols;

    if (!u) return 1;

    u->id = (int)strtol(ColS(argv, 0), NULL, 10);
    Q_strncpyz(u->name,  ColS(argv, 1),  sizeof(u->name));
    Q_strncpyz(u->guid,  ColS(argv, 2),  sizeof(u->guid));
    Q_strncpyz(u->ip,    ColS(argv, 3),  sizeof(u->ip));
    u->level = nitrox_LevelPointer((int)strtol(ColS(argv, 4), NULL, 10));
    Q_strncpyz(u->cmds,  ColS(argv, 5),  sizeof(u->cmds));
    Q_strncpyz(u->gtext, ColS(argv, 6),  sizeof(u->gtext));
    Q_strncpyz(u->gsound,ColS(argv, 7),  sizeof(u->gsound));
    Q_strncpyz(u->mac,   ColS(argv, 8),  sizeof(u->mac));
    Q_strncpyz(u->xp,    ColS(argv, 9),  sizeof(u->xp));
    u->timestamp = (int)strtol(ColS(argv, 10), NULL, 10);
    Q_strncpyz(u->login, ColS(argv, 11), sizeof(u->login));
    Q_strncpyz(u->password, ColS(argv, 12), sizeof(u->password));
    return 0;
}

/* résultat de "SELECT COUNT(*) ..." : userExistsSQL = (compte != 0) */
int nitrox_SQLite_callback_FindUserFast(void *unused, int argc, char **argv, char **cols)
{
    (void)unused; (void)argc; (void)cols;
    userExistsSQL = (strtol(ColS(argv, 0), NULL, 10) != 0);
    return 0;
}

/* résultat de "SELECT count(*) FROM sqlite_master ..." : TableExists = (compte == 1) */
int nitrox_SQLite_callback_TableExists(void *unused, int argc, char **argv, char **cols)
{
    (void)unused; (void)argc; (void)cols;
    TableExists = (strtol(ColS(argv, 0), NULL, 10) == 1);
    return 0;
}
