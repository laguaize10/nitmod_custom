/*
 * Globaux du sous-système admin/SQLite reconstruit (nitmod 2.3.5 x86_64).
 *
 * Le binaire d'origine n'a pas de noms pour ces objets : Ghidra les affiche
 * comme DAT_030882f0, db, SQLErrCode, Users, Bans, Mutes, Levels...
 * Les tailles viennent du code qui les parcourt (tableaux terminés par NULL).
 */
#include "g_admin_sdk.h"

sqlite3 *db;
int      SQLErrCode;
int      DBVersion;
int      userExistsSQL;
int      TableExists;

int      adminSystemEnabled;
int      numUsers;
int      numBans;
int      numMutes;

adminUser_t  *Users[MAX_USERS];
banEntry_t   *Bans[MAX_BANS];
banEntry_t   *Mutes[MAX_BANS];
adminLevel_t *Levels[64 + 1];

adminUser_t  *SingleUser;

/* Cvars lues directement par le sous-système admin (le binaire d'origine les a
 * comme vmCvar_t globaux nommés). Enregistrées par G_NITMOD_RegisterLegacyGameplayCvars. */
vmCvar_t n_SQLiteDBPath;
vmCvar_t n_userMail;
vmCvar_t n_mapRecords;
vmCvar_t n_UserDBSync;

/* 100000 octets, cf. g_admin_help.c / g_admin_info.c (débordement volontaire du
 * tampon de 0xef octets de G_shrubbot_print : la sortie est découpée). */
char bigTextBuffer[100000];

/* CurrentSpreeRecord, CurrentFragRecord, CurrentRSpreeRecord, RecordExists : définis dans g_admin_sqlrecords.c */

/* Pont provisoire : les votes personnalises sont deja charges par l'ancien G_NITMOD_AdminInit
   (appele avant nitrox_InitAdminSystem). L'original remplit CustomVotes[] depuis votes.db
   (G_customVoteLoad @001f7f20) : non reconstruit ici. */
void *CustomVotes[0x80];
void G_customVoteLoad(void) {}
