/* Reconstruit depuis nitrox_SQLite_SaveBans (@002dfcd0), nitrox_SQLite_SaveBan (@002e1580), nitrox_SaveBans, nitrox_LoadBans,
   nitrox_SaveSingleBan, nitrox_ClearExpiredBans (@002e3a20), nitrox_SaveDB (@0021a1b0) et G_shrubbot_ban_check (@001cfc60),
   nitmod 2.3.5 x86_64. Les bans vivent en mémoire (Bans[]) ; pendingAdd / pendingRemove disent ce qu'il reste à écrire dans la base. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_admin_ban.h"
#include "../sqlite/sqlite3.h"
#include "g_local.h"


extern sqlite3     *db;
extern int          SQLErrCode, adminSystemEnabled;
extern banEntry_t  *Bans[];

int  nitrox_SQLite_FindBan(const char *guid);          /* g_admin_bans.c : 1 si présent, -1 sinon */
void nitrox_SQLite_LoadBans(void);
void nitrox_SQLite_SaveMutes(gentity_t *ent);                     /* g_admin_mutes.c */
void G_shrubbot_print(gentity_t *ent, const char *msg);
void G_shrubbot_duration(unsigned int seconds, char *buf, int size);      /* non lu */

static int BanExists(const char *guid) { return nitrox_SQLite_FindBan(guid) == 1; }

/* exécute sql (libéré ensuite) ; journalise l'erreur avec le libellé errFmt */
static void ExecLog(char *sql, const char *errFmt)
{
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0) G_LogPrintf(errFmt, sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
}

static char *InsertSql(const banEntry_t *b)
{
    /* %Q met les valeurs entre quotes simples en les échappant (l'original : sprintf avec des guillemets doubles) */
    return sqlite3_mprintf("INSERT INTO bans VALUES(%Q, %Q, %Q, %Q, %Q, %Q, %d, %Q);\n",
                           b->name, b->guid, b->ip, b->mac, b->reason, b->made, b->expires, b->banner);
}

/* synchronise la base avec Bans[] : insère les bans pendingAdd absents de la base, supprime les pendingRemove présents */
void nitrox_SQLite_SaveBans(gentity_t *ent)
{
    int i, total = 0, added = 0, removed = 0;
    banEntry_t *b;

    SQLErrCode = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
    if (SQLErrCode != 0) {
        G_LogPrintf("! [SQLite::SaveBans::BEGINTRANSACTION] ERROR: %s\n", sqlite3_errmsg(db));
        return;
    }
    SQLErrCode = 0;
    for (i = 0; Bans[i]; i++) {
        b = Bans[i];
        total++;
        if (!b->pendingAdd) {
            if (b->pendingRemove) {
                if (BanExists(b->guid)) {
                    ExecLog(sqlite3_mprintf("DELETE FROM bans WHERE guid = %Q;\n", b->guid),
                            "! [SQLite::SaveBans::Delete] Query: \"%s\"\n! ERROR: %s\n");
                    removed++;
                }
                b->pendingAdd = b->pendingRemove = 0;
            }
        } else if (!BanExists(b->guid)) {
            ExecLog(InsertSql(b), "! [SQLite::SaveBans::Add] Query: \"%s\"\n! ERROR: %s\n");
            added++;
            b->pendingAdd = b->pendingRemove = 0;
        }
        /* pendingAdd déjà présent dans la base : l'original ne touche à rien (les marques restent) */
    }
    SQLErrCode = sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
    if (SQLErrCode == 0)
        G_shrubbot_print(ent, va("| Saved %i bans (%i added, %i removed)\n", total - removed, added, removed));
    else
        G_LogPrintf("! [SQLite::SaveUsers::COMMIT] ERROR: %s\n", sqlite3_errmsg(db));
}

/* mode 1 : ajoute le ban à la base ; mode 0 : le supprime.
   CORRIGÉ : l'original ne fait le INSERT que si le guid est DÉJÀ dans la table (doublon) et ne fait rien pour un
   nouveau ban ; ici on insère quand il est absent. */
void nitrox_SQLite_SaveBan(banEntry_t *b, int mode)
{
    int exists = BanExists(b->guid);

    if (mode == 1) {
        if (!exists) ExecLog(InsertSql(b), "! [SQLite::SaveBan] Query: \"%s\"\n! ERROR: %s\n");
    } else if (mode == 0 && exists) {
        ExecLog(sqlite3_mprintf("DELETE FROM bans WHERE guid = %Q;\n", b->guid),
                "! [SQLite::SaveBan] Query: \"%s\"\n! ERROR: %s\n");
    }
    b->pendingAdd = 0;
    b->pendingRemove = 0;
}

void nitrox_SaveBans(gentity_t *ent)      { if (adminSystemEnabled) nitrox_SQLite_SaveBans(ent); }
void nitrox_SaveSingleBan(banEntry_t *b, int mode) { if (adminSystemEnabled) nitrox_SQLite_SaveBan(b, mode); }
void nitrox_LoadBans(void)                { if (adminSystemEnabled) nitrox_SQLite_LoadBans(); }

/* enregistre les bans et les mutes ; renvoie 1 si le système d'admin est actif */
int nitrox_SaveDB(gentity_t *ent, int mode)
{
    (void)mode;   /* SaveMutes n'a qu'un paramètre ; l'appel d'origine en passait deux */
    if (!adminSystemEnabled) return 0;
    nitrox_SQLite_SaveBans(ent);
    if (adminSystemEnabled) nitrox_SQLite_SaveMutes(ent);
    return 1;
}

/* supprime de la base les bans expirés (expires != 0 et <= maintenant) puis recharge la liste */
void nitrox_ClearExpiredBans(void)
{
    time_t t;
    long now;
    int i, n = 0;

    if (!adminSystemEnabled) return;
    t = time(NULL);
    if (t == 0) return;
    G_LogPrintf("| [Admin::ClearExpiredBans] Looking for expired bans...\n");
    now = (long)t - NITMOD_TIME_EPOCH;
    if (!Bans[0]) return;
    for (i = 0; Bans[i]; i++) {
        if (Bans[i]->expires != 0 && Bans[i]->expires <= now) {
            n++;
            nitrox_SaveSingleBan(Bans[i], 0);
        }
    }
    if (n != 0) {
        G_LogPrintf("| [Admin::ClearExpiredBans] Cleared %d expired ban%s. Reloading...\n", n, (n == 1) ? "" : "s");
        nitrox_LoadBans();
    }
}

/* IP du ban valide (7 à 15 caractères, chiffres et points, 3 points) et égale à l'IP du joueur ("a.b.c.d" ou "a.b.c.d:port").
   CORRIGÉ : l'original fait strstr(ipJoueur, ipBan), donc "1.2.3.4" bloquait aussi "11.2.3.45". */
static int IpMatches(const char *ipStr, const char *banIp)
{
    size_t n = strlen(banIp), i;
    int dots = 0;

    if (n < 7 || n > 15) return 0;
    for (i = 0; i < n; i++) {
        if (banIp[i] == '.') dots++;
        else if (banIp[i] < '0' || banIp[i] > '9') return 0;
    }
    if (dots != 3) return 0;
    return strncmp(ipStr, banIp, n) == 0 && (ipStr[n] == '\0' || ipStr[n] == ':');
}

/* 1 si le joueur est banni (par guid, mac ou ip). Si outMsg != NULL : "Reason: ... / Expires in: ...".
   Les bans expirés rencontrés sont marqués puis supprimés de la base, et la liste est rechargée. */
int G_shrubbot_ban_check(const char *ipStr, const char *guid, char *outMsg, const char *mac)
{
    time_t t;
    long now;
    int i, match = -1, changed = 0, found = 0;
    banEntry_t *b;

    if (!adminSystemEnabled) return 0;
    t = time(NULL);
    if (t == 0) return 0;
    now = (long)t - NITMOD_TIME_EPOCH;
    if (!Bans[0]) return 0;

    for (i = 0; Bans[i]; i++) {
        b = Bans[i];
        if (b->expires != 0 && b->expires <= now) {      /* expiré : à supprimer de la base */
            b->pendingAdd = 0;
            b->pendingRemove = 1;
            changed = 1;
        }
        if (b->pendingRemove || found) continue;
        if (strlen(guid) == 0x20 && !Q_stricmp(b->guid, guid))                      { found = 1; match = i; }
        else if (mac[0] && Q_stricmp(mac, "00-00-00-00-00-00") && !Q_stricmp(b->mac, mac)) { found = 1; match = i; }
        else if (IpMatches(ipStr, b->ip))                                           { found = 1; match = i; }
    }

    if (found && outMsg) {
        char dur[0x80];
        G_shrubbot_duration(Bans[match]->expires - (int)now, dur, sizeof(dur));
        Com_sprintf(outMsg, 0x400, "^7Reason: %s\n^7Expires in: %s.^7", Bans[match]->reason, dur);
    }
    if (changed) {
        nitrox_SaveBans(NULL);
        nitrox_LoadBans();
    }
    return found;
}
