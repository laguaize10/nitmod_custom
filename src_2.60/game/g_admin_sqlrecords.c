/* Reconstruit depuis nitrox_SQLite_GetMapRecords (@002e2ba0) et nitrox_SQLite_callback_GetMapRecords
   (@002de980), nitmod 2.3.5 x86_64. Colonnes de records : 0 map, 2 maxspree, 5 maxfrags, 8 maxrspree. */
#include "g_admin_sdk.h"

int CurrentSpreeRecord, CurrentFragRecord, CurrentRSpreeRecord, RecordExists;

static const char *RecCol(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

int nitrox_SQLite_callback_GetMapRecords(void *unused, int argc, char **argv, char **cols)
{
    long v;
    (void)unused; (void)argc; (void)cols;

    CurrentSpreeRecord = 0;
    CurrentFragRecord = 0;
    CurrentRSpreeRecord = 0;
    RecordExists = 1;
    v = strtol(RecCol(argv, 2), NULL, 10);  if ((int)v > 0) CurrentSpreeRecord = (int)v;
    v = strtol(RecCol(argv, 5), NULL, 10);  if ((int)v > 0) CurrentFragRecord = (int)v;
    v = strtol(RecCol(argv, 8), NULL, 10);  if ((int)v > 0) CurrentRSpreeRecord = (int)v;
    return 0;
}

void nitrox_SQLite_GetMapRecords(const char *map)
{
    char *sql;

    if (!adminSystemEnabled) return;
    /* l'original formate avec \"%s\" dans un tampon de 0x100 octets (requete tronquee si le nom est long) ; ici %Q */
    sql = sqlite3_mprintf("SELECT * FROM records WHERE map = %Q;", map);
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_GetMapRecords, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::GetMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

/* ---- mise a jour des records ---- */
/* Reconstruit depuis nitrox_SQLite_UpdateMapFragsRecords (@002e1e10), ...ReviveSpreeRecords (@002e1f20) et
   ...SpreeRecords (@002e2030), nitmod 2.3.5 x86_64. Les trois sont identiques (colonnes differentes).
   Le 4e argument du format, perdu par Ghidra, est level+0x28 (nom de la map), lu au desassemblage. */
#include <time.h>
#include "g_local.h"
/* nom de la carte courante : level+0x28 dans le binaire = level.rawmapname du SDK */
#define LEVEL_MAPNAME (level.rawmapname)

/* col = prefixe de colonne (maxspree, maxfrags, maxrspree), name = nom de fonction pour le journal */
static void UpdateMapRecord(const char *col, const char *name, int count, const char *holder)
{
    char date[32], *sql;
    time_t now;
    struct tm *tmv;

    if (!adminSystemEnabled) return;
    if (time(&now) == 0) return;
    tmv = localtime(&now);
    date[0] = 0;
    if (tmv) strftime(date, sizeof(date), "%d %B %Y %H:%M", tmv);   /* ajout : localtime NULL */
    /* l'original formate avec \"%s\" / \"%d\" dans un tampon de 0x400 octets ; ici %Q et %d */
    sql = sqlite3_mprintf("UPDATE records SET %sholder = %Q, %s = %d, %sdate = %Q WHERE map = %Q;\n",
                          col, holder, col, count, col, date, LEVEL_MAPNAME);
    SQLErrCode = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::%s] Query: \"%s\"\n! ERROR: %s\n", name, sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

void nitrox_SQLite_UpdateMapFragsRecords(int count, const char *holder)
{ UpdateMapRecord("maxfrags", "UpdateMapFragsRecords", count, holder); }

void nitrox_SQLite_UpdateMapReviveSpreeRecords(int count, const char *holder)
{ UpdateMapRecord("maxrspree", "UpdateMapReviveSpreeRecords", count, holder); }

void nitrox_SQLite_UpdateMapSpreeRecords(int count, const char *holder)
{ UpdateMapRecord("maxspree", "UpdateMapSpreeRecords", count, holder); }

/* ---- affichage des records ---- */
/* Reconstruit depuis nitrox_SQLite_callback_PrintMapRecords (@002ded00), nitmod 2.3.5 x86_64.
   PrintRecordsFlags : 1 = serie, 2 = frags, 4 = serie de reanimations, 8 = libelle "Previous" au lieu de "Map".
   Colonnes de records : 1/2/3 serie (titulaire, valeur, date), 4/5/6 frags, 7/8/9 reanimations.
   Les deux premiers appels de trap_SendServerCommand ont perdu leur 2e argument dans le decompile ;
   le 3e bloc montre trap_SendServerCommand(-1, va(...)), le meme appel est suppose pour les deux premiers. */
void trap_SendServerCommand(int clientNum, const char *text);

int PrintRecordsFlags;

static void PrintOneRecord(int flag, const char *label, int valueCol, char **argv)
{
    int v;
    if (!(PrintRecordsFlags & flag)) return;
    v = (int)strtol(RecCol(argv, valueCol), NULL, 10);
    if (v <= 0) return;
    trap_SendServerCommand(-1, va("chat \"^g%s %s record: ^x%d ^gby ^7%s ^g(^x%s^g)\" -2",
                                  (PrintRecordsFlags & 8) ? "Previous" : "Map", label, v,
                                  RecCol(argv, valueCol - 1), RecCol(argv, valueCol + 1)));
}

int nitrox_SQLite_callback_PrintMapRecords(void *unused, int argc, char **argv, char **cols)
{
    (void)unused; (void)argc; (void)cols;
    PrintOneRecord(1, "Spree", 2, argv);
    PrintOneRecord(2, "Frag", 5, argv);
    PrintOneRecord(4, "Revive Spree", 8, argv);
    return 0;
}

/* ---- sauvegarde des records en fin de map ---- */
/* Reconstruit depuis nitrox_SQLite_SaveMapRecords (@002e2140), nitmod 2.3.5 x86_64.
   level+0xa4 = numNonSpectatorClients, level+0xac = sortedClients[], clients de 0x5500 octets (voir check/level_compat.h).
   gclient : +0x5fc nom, +0xc84 frags et +0xba0 serie de reanimations (noms deduits des messages), meilleure serie par
   BG_GetStatBestSpree (ignoree sous 5). En cas d'egalite le premier joueur de sortedClients l'emporte. */
extern vmCvar_t n_mapRecords;                    /* seul .integer est utilise */
#include "g_local.h"
/* Original BG_GetStatBestSpree @0014ff50 : renvoie *(int *)(ps + 0x148), 0 si ps est NULL.
   Ici le champ de la reconstruction (nitmodLuaPersistant[14], cf. g_stats.c) : offset non verifie. */
int BG_GetStatBestSpree(const void *ps) { return ps ? (int)((const gclient_t *)ps)->nitmodLuaPersistant[14] : 0; }

#define LV_CLIENTS   ((char *)(level.clients))
#define LV_NONSPEC   (level.numNonSpectatorClients)
#define LV_SORTED    (level.sortedClients)
/* CLIENT_SIZE retire : le projet utilise level.clients[] (sizeof(gclient_t)=0x4f00) */
#define CL_INT(c, o) (*(int *)((char *)(c) + (o)))
#define CL_NAME(c)   (((gclient_t *)(c))->pers.netname)

static void AnnounceRecord(const char *label, int n, const char *name)
{
    trap_SendServerCommand(-1, va("chat \"^2New Map %s record: ^x%d ^gby ^7%s\" -2", label, n, name));
}

/* l'original repete ce bloc en ligne ; PrintRecordsFlags : 9/10/0xc = ancien record (avant mise a jour), 1/2/4 = record en place */
static void PrintRecords(int flags)
{
    char *sql;
    if (!adminSystemEnabled || n_mapRecords.integer == 0) return;
    PrintRecordsFlags = flags;
    sql = sqlite3_mprintf("SELECT * FROM records WHERE map = %Q;", LEVEL_MAPNAME);
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_PrintMapRecords, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::FindMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

void nitrox_SQLite_SaveMapRecords(void)
{
    time_t now;
    struct tm *tmv;
    char date[32], *sql, *clients = LV_CLIENTS, *best, *c;
    int n = LV_NONSPEC, *sorted = LV_SORTED, i, spree = 0, frags = 0, revive = 0;
    const char *spreeName = "", *fragName = "", *reviveName = "";

    if (n_mapRecords.integer == 0) return;
    if (time(&now) == 0) return;

#define CLI(i) ((char *)&level.clients[sorted[i]])
    if (n >= 1) {
        best = CLI(0);                               /* frags : maximum strict, le premier gagne */
        for (i = 1; i < n; i++) { c = CLI(i); if (((gclient_t *)best)->sess.kills < ((gclient_t *)c)->sess.kills) best = c; }
        frags = ((gclient_t *)best)->sess.kills;
        if (frags < 1) frags = 0; else fragName = CL_NAME(best);

        best = CLI(0);                               /* serie : ignoree sous 5 */
        for (i = 1; i < n; i++) { c = CLI(i); if (BG_GetStatBestSpree(best) < BG_GetStatBestSpree(c)) best = c; }
        if (BG_GetStatBestSpree(best) >= 5) { spree = BG_GetStatBestSpree(best); spreeName = CL_NAME(best); }

        best = CLI(0);                               /* serie de reanimations */
        for (i = 1; i < n; i++) { c = CLI(i); if (((gclient_t *)best)->nitmodBestReviveSpree < ((gclient_t *)c)->nitmodBestReviveSpree) best = c; }
        revive = ((gclient_t *)best)->nitmodBestReviveSpree;
        if (revive > 0) reviveName = CL_NAME(best); else revive = 0;
    }
#undef CLI

    nitrox_SQLite_GetMapRecords(LEVEL_MAPNAME);      /* l'original reprend la requete en ligne */

    if (RecordExists == 0) {
        date[0] = 0;
        tmv = localtime(&now);
        if (tmv) strftime(date, sizeof(date), "%d %B %Y %H:%M", tmv);      /* ajout : localtime NULL */
        if (spree > 4) AnnounceRecord("Spree", spree, spreeName);
        if (frags != 0) AnnounceRecord("Frag", frags, fragName);
        if (revive != 0) AnnounceRecord("Revive Spree", revive, reviveName);
        /* l'original execute l'INSERT meme si l'admin est desactive (base deja fermee) : ici saute dans ce cas ;
           %Q et %d au lieu de \"%s\" / \"%d\" dans un tampon de 0x400 octets */
        if (adminSystemEnabled) {
            sql = sqlite3_mprintf("INSERT INTO records VALUES(%Q, %Q, %d, %Q, %Q, %d, %Q, %Q, %d, %Q);\n",
                                  LEVEL_MAPNAME, spreeName, spree, date, fragName, frags, date,
                                  reviveName, revive, date);
            SQLErrCode = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : 1;
            if (SQLErrCode != 0 && sql)
                G_LogPrintf("! [SQLite::SaveMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
            sqlite3_free(sql);
        }
    } else {
        if (CurrentSpreeRecord < spree) {
            AnnounceRecord("Spree", spree, spreeName);
            PrintRecords(9);
            nitrox_SQLite_UpdateMapSpreeRecords(spree, spreeName);
        } else PrintRecords(1);
        if (CurrentFragRecord < frags) {
            AnnounceRecord("Frag", frags, fragName);
            PrintRecords(10);
            nitrox_SQLite_UpdateMapFragsRecords(frags, fragName);
        } else PrintRecords(2);
        if (CurrentRSpreeRecord < revive) {
            AnnounceRecord("Revive Spree", revive, reviveName);
            PrintRecords(0xc);
            nitrox_SQLite_UpdateMapReviveSpreeRecords(revive, reviveName);
        } else PrintRecords(4);
    }
    RecordExists = 0;
}

/* ---- affichage et suppression des records ---- */
/* Reconstruit depuis nitrox_SQLite_FindMapRecords (@002e2ae0), nitrox_SQLite_ClearMapRecords (@002e2c50) et
   nitrox_SQLite_ClearAllMapRecords (@002e2db0), nitmod 2.3.5 x86_64. */

/* flags = masque de PrintRecordsFlags (1 serie, 2 frags, 4 reanimations, 8 libelle "Previous") ; 7 pour !records */
void nitrox_SQLite_FindMapRecords(int flags)
{
    char *sql;
    if (!adminSystemEnabled || n_mapRecords.integer == 0) return;
    PrintRecordsFlags = flags;
    sql = sqlite3_mprintf("SELECT * FROM records WHERE map = %Q;", LEVEL_MAPNAME);
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_PrintMapRecords, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::FindMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

/* renvoie 1 si une ligne a ete supprimee. Particularite de l'original, reproduite : l'existence est testee pour la
   map COURANTE (level+0x28) et non pour "map" ; RecordExists n'est pas remis a 0 avant la lecture. */
int nitrox_SQLite_ClearMapRecords(const char *map)
{
    char *sql;

    if (!adminSystemEnabled) return 0;
    nitrox_SQLite_GetMapRecords(LEVEL_MAPNAME);
    if (RecordExists != 0) {
        sql = sqlite3_mprintf("DELETE FROM records WHERE map = %Q;", map);
        SQLErrCode = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : 1;
        if (SQLErrCode == 0) {
            sqlite3_free(sql);
            RecordExists = 0;
            return 1;
        }
        if (sql) G_LogPrintf("! [SQLite::ClearMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
        sqlite3_free(sql);
    }
    return 0;
}

/* l'original n'a aucun test d'admin ici : apres une fermeture, db est NULL et sqlite3_exec renvoie une erreur */
void nitrox_SQLite_ClearAllMapRecords(void)
{
    static const char sql[] = "DELETE FROM records;";
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::ClearAllMapRecords] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
}
