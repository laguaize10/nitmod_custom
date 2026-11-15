/* Reconstruit depuis AllocUser (@002e38e0), AllocLevel (@002e39a0),
   nitrox_SQLite_LoadUsers (@002df3d0) et nitrox_SQLite_callback_users (@002dee90),
   nitmod 2.3.5 x86_64. */
#include <stdlib.h>
#include <string.h>
#include "g_admin_types.h"
#include "g_admin_sdk.h"


int nitrox_LevelExists(int level);
adminLevel_t *nitrox_LevelPointer(int level);
void G_SetDefaultLevel(gentity_t *ent, int noSave);
extern sqlite3      *db;
extern int           SQLErrCode;
extern int           numUsers;
extern adminUser_t  *Users[];          /* terminé par NULL */

adminLevel_t *AllocLevel(void)
{
    adminLevel_t *l = malloc(sizeof(adminLevel_t));
    if (!l) { G_Error("AllocLevel() -- FAILED\n"); return NULL; }
    memset(l, 0, sizeof(*l));          /* l'original met à 0 chaque champ et le tableau cmdPerm */
    return l;
}

adminUser_t *AllocUser(void)
{
    adminUser_t *u = malloc(sizeof(adminUser_t));
    if (!u) { G_Error("AllocUser() -- FAILED\n"); return NULL; }
    memset(u, 0, sizeof(*u));          /* ajout : l'original ne met pas u->level à NULL */
    u->id = -1;
    return u;
}

static const char *Col(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

static int nitrox_SQLite_callback_users(void *unused, int argc, char **argv, char **cols)
{
    adminUser_t *u;
    int lv, exists;

    (void)unused; (void)argc; (void)cols;

    if (numUsers >= MAX_USERS) {
        G_Error("| [SQLite::LoadUsers] ERROR: MAX_USERS_EXCEEDED");
        return 0;
    }
    u = AllocUser();

    lv     = (int)strtol(Col(argv, 4), NULL, 10);
    exists = nitrox_LevelExists(lv);

    u->id = (int)strtol(Col(argv, 0), NULL, 10);
    Q_strncpyz(u->name,  Col(argv, 1),  sizeof(u->name));
    Q_strncpyz(u->guid,  Col(argv, 2),  sizeof(u->guid));
    Q_strncpyz(u->ip,  Col(argv, 3),  sizeof(u->ip));
    u->level = nitrox_LevelPointer(exists ? lv : 0);      /* niveau inconnu -> niveau 0 */
    Q_strncpyz(u->cmds,  Col(argv, 5),  sizeof(u->cmds));
    Q_strncpyz(u->gtext,  Col(argv, 6),  sizeof(u->gtext));
    Q_strncpyz(u->gsound,  Col(argv, 7),  sizeof(u->gsound));
    Q_strncpyz(u->mac,  Col(argv, 8),  sizeof(u->mac));
    Q_strncpyz(u->xp,  Col(argv, 9),  sizeof(u->xp));
    u->timestamp = (int)strtol(Col(argv, 10), NULL, 10);
    Q_strncpyz(u->login, Col(argv, 11), sizeof(u->login));
    Q_strncpyz(u->password, Col(argv, 12), sizeof(u->password));
    u->dirty = (exists == 0);

    Users[numUsers++] = u;
    return 0;
}

void nitrox_SQLite_LoadUsers(void)
{
    char query[32];
    int i;

    numUsers = 0;
    for (i = 0; Users[i]; i++) {       /* libère l'ancienne liste */
        free(Users[i]);
        Users[i] = NULL;
    }

    Com_sprintf(query, sizeof(query), "SELECT * FROM users;");
    SQLErrCode = sqlite3_exec(db, query, nitrox_SQLite_callback_users, NULL, NULL);

    if (SQLErrCode == 0) {
        /* les fiches viennent d'être libérées : on réattache chaque joueur connecté */
        for (i = 0; i < level.numConnectedClients; i++)
            G_SetDefaultLevel(&g_entities[level.sortedClients[i]], 1);
        G_LogPrintf("| [SQLite::LoadUsers] Loaded %d user%s\n", numUsers, (numUsers > 1) ? "s" : "");
        return;
    }
    G_LogPrintf("! [SQLite::LoadUsers] Query: \"%s\"\n! ERROR: %s\n", query, sqlite3_errmsg(db));
}

/* ---- emballage de chargement et nettoyage des fiches invalides ---- */
/* Reconstruit depuis nitrox_LoadUsers (@0021a070), nitrox_ClearInvalidUsers (@002e3be0) et
   nitrox_ClearInvalidUsers.part.0 (@002e3420), nitmod 2.3.5 x86_64. */
extern int adminSystemEnabled;
int  nitrox_AlphaNumValid(const char *s);                 /* défini plus bas */
void nitrox_SaveUsers(gentity_t *ent);                     /* défini plus bas */

void nitrox_LoadUsers(void) { if (adminSystemEnabled) nitrox_SQLite_LoadUsers(); }

/* marque (toDelete = 1) puis fait supprimer les fiches dont le guid, le MAC, le login ou le mot de passe
   sont invalides, et recharge la liste */
void nitrox_ClearInvalidUsers(void)
{
    adminUser_t *u;
    const char *why;
    int i, n = 0;

    if (!adminSystemEnabled) return;
    G_LogPrintf("| [Admin::ClearInvalidUsers] Looking for invalid users...\n");
    for (i = 0; Users[i]; i++) {
        u = Users[i];
        why = NULL;
        if (strlen(u->guid) != 0x20)                                    why = "Invalid NGUID";
        else if (strlen(u->mac) != 0x11)                                why = "Invalid MAC Address";
        else if (u->login[0] && !nitrox_AlphaNumValid(u->login))        why = "Login field contains invalid characters";
        else if (u->password[0] && !nitrox_AlphaNumValid(u->password))  why = "Password field contains invalid characters";
        if (why) {
            G_LogPrintf("| [Admin::ClearInvalidUsers] User '%s': %s\n", u->name, why);
            n++;
            u->toDelete = 1;
        }
    }
    if (n != 0) {
        nitrox_SaveUsers(NULL);
        G_LogPrintf("| [Admin::ClearInvalidUsers] Cleared %d invalid user%s.\nReloading...", n, (n == 1) ? "" : "s");
        nitrox_LoadUsers();
    }
}

/* ---- enregistrement de tous les utilisateurs ---- */
/* Reconstruit depuis nitrox_SQLite_SaveUsers (@002df520), nitrox_SaveUsers (@0021a0d0) et nitrox_AlphaNumValid (@00219ac0).
   dirty    : la fiche a changé -> UPDATE si le guid est dans la table, sinon INSERT.
   toDelete : (et pas dirty)      -> DELETE si le guid est dans la table. */
extern int userExistsSQL;
int nitrox_SQLite_callback_FindUserFast(void *, int, char **, char **);   /* g_admin_sql.c */

/* uniquement chiffres et lettres ASCII ; la chaîne vide est valide */
int nitrox_AlphaNumValid(const char *s)
{
    for (; *s; s++)
        if (!((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))) return 0;
    return 1;
}

static int UserInDb(const char *guid)
{
    char *q = sqlite3_mprintf("SELECT COUNT(*) FROM users WHERE guid = %Q LIMIT 1;", guid);
    userExistsSQL = 0;
    SQLErrCode = sqlite3_exec(db, q, nitrox_SQLite_callback_FindUserFast, NULL, NULL);
    if (SQLErrCode != 0) G_LogPrintf("! [SQLite::FindUserByGUID] Query: \"%s\"\n! ERROR: %s\n", q, sqlite3_errmsg(db));
    sqlite3_free(q);
    return userExistsSQL == 1;
}

/* exécute sql (libéré ensuite) ; renvoie 1 si OK, sinon journalise avec errFmt */
static int ExecUser(char *sql, const char *errFmt)
{
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0) G_LogPrintf(errFmt, sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    return SQLErrCode == 0;
}

void nitrox_SQLite_SaveUsers(gentity_t *ent)
{
    int i, total = 0, updated = 0, added = 0, removed = 0;
    adminUser_t *u;
    int lvl;

    SQLErrCode = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::SaveUsers::BEGIN TRANSACTION] ERROR: %s\n", sqlite3_errmsg(db));
        return;
    }
    SQLErrCode = 0;
    for (i = 0; Users[i]; i++) {
        u = Users[i];
        lvl = u->level ? u->level->level : 0;                      /* l'original déréférence sans test */
        if (!u->dirty) {
            if (!u->toDelete || !UserInDb(u->guid)) { total++; continue; }
            if (ExecUser(sqlite3_mprintf("DELETE FROM users WHERE guid = %Q;\n", u->guid),
                         "! [SQLite::SaveUsers::Delete] Query: \"%s\"\n! ERROR: %s\n")) {
                removed++;
                u->toDelete = u->dirty = 0;
                total++;
            }
        } else if (UserInDb(u->guid)) {
            ExecUser(sqlite3_mprintf(
                "UPDATE users SET name = %Q, ip = %Q, level = %d, flags = %Q, gtext = %Q, gsound = %Q, mac = %Q, "
                "xp = %Q, timestamp = %d, login = %Q, password = %Q WHERE guid = %Q;\n",
                u->name, u->ip, lvl, u->cmds, u->gtext, u->gsound, u->mac, u->xp, u->timestamp,
                u->login, u->password, u->guid),
                "! [SQLite::SaveUsers::Update] Query: \"%s\"\n! ERROR: %s\n");
            updated++;                                             /* compté même si la requête a échoué (comme l'original) */
            u->toDelete = u->dirty = 0;
            total++;
        } else if (ExecUser(sqlite3_mprintf(
                "INSERT INTO users VALUES(NULL, %Q, %Q, %Q, %d, %Q, %Q, %Q, %Q, %Q, %d, %Q, %Q);\n",
                u->name, u->guid, u->ip, lvl, u->cmds, u->gtext, u->gsound, u->mac, u->xp, u->timestamp,
                u->login, u->password),
                "! [SQLite::SaveUsers::Add] Query: \"%s\"\n! ERROR: %s\n")) {
            added++;
            u->toDelete = u->dirty = 0;
            total++;
        }
    }
    SQLErrCode = sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
    if (SQLErrCode == 0)
        G_shrubbot_print(ent, va("| Saved %i users (%i updated, %i added, %i removed)\n", total - removed, updated, added, removed));
    else
        G_LogPrintf("! [SQLite::SaveUsers::COMMIT] ERROR: %s\n", sqlite3_errmsg(db));
}

void nitrox_SaveUsers(gentity_t *ent) { if (adminSystemEnabled) nitrox_SQLite_SaveUsers(ent); }
