/*
 * En-tête d'intégration du sous-système admin/SQLite reconstruit (nitmod 2.3.5).
 *
 * Les fichiers g_admin_*.c sont écrits d'après le désassemblage : ils parlent
 * aux mêmes adresses globales que le binaire d'origine, dont les noms ont été
 * inventés par la reconstruction (le binaire n'a que DAT_xxx).  Ce fichier
 * fournit ces globaux, le SDK du jeu et SQLite, pour remplacer les blocs
 * NITMOD_REPRO_STANDALONE des brouillons.
 *
 * Correspondance avec le binaire d'origine (qagame.mp.x86_64.so) :
 *   adminSystemEnabled  DAT_030882f0
 *   db                  handle sqlite3 (global anonyme)
 *   SQLErrCode          code retour sqlite3
 *   DBVersion           PRAGMA user_version de la base
 *   Users[]/Bans[]/Mutes[]/Levels[]  tableaux de pointeurs terminés par NULL
 */
#ifndef G_ADMIN_SDK_H
#define G_ADMIN_SDK_H

#include "g_local.h"
#include "../sqlite/sqlite3.h"

#include "g_admin_types.h"
#include "g_admin_ban.h"
#include "g_admin_custom.h"

/* Base ouverte : la reconstruction passe le chemin absolu de n_SQLiteDBPath. */
extern sqlite3 *db;
extern int      SQLErrCode;
extern int      DBVersion;
extern int      userExistsSQL;
extern int      TableExists;

/* 1 tant que le système d'admin est utilisable pour la session courante. */
extern int      adminSystemEnabled;
void nitrox_user_login(gentity_t *ent);   /* g_admin_login.c, appelee par ClientCommand (original @0017a1b0 l.624) */

/* Compteurs de lignes chargées (mis à 0 par FatalError/close). */
extern int      numUsers;
extern int      numBans;
extern int      numMutes;

/* Arrêt du sous-système admin après une erreur SQLite irrécupérable (g_admin_sqlclose.c). */
void nitrox_SQLite_FatalError(void);

extern adminUser_t  *Users[];    /* MAX_USERS, terminé par NULL */
extern banEntry_t   *Bans[];     /* MAX_BANS, terminé par NULL */
extern banEntry_t   *Mutes[];    /* mêmes entrées, terminé par NULL */
extern adminLevel_t *Levels[];   /* terminé par NULL */

/* Fiche utilisateur ciblée par nitrox_SQLite_callback_loadsingleuser. */
extern adminUser_t  *SingleUser;

/* Cvars du sous-système admin, lues directement : n_SQLiteDBPath (chemin de la
 * base), n_userMail, n_mapRecords, n_UserDBSync. */
extern vmCvar_t n_SQLiteDBPath, n_userMail, n_mapRecords, n_UserDBSync;

/* Tampon partagé des commandes admin (grande taille, cf. binaire). */
extern char          bigTextBuffer[];

/* Records de la carte courante (g_admin_sqlrecords.c). */
extern int CurrentSpreeRecord, CurrentFragRecord, CurrentRSpreeRecord, RecordExists;

#endif
