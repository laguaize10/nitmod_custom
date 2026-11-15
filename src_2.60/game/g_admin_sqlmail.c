/* Reconstruit depuis nitrox_SQLite_InitMailsTable (@002e1050), nitmod 2.3.5 x86_64. */
#include "g_admin_sdk.h"
#include "g_local.h"
#include "g_nitmod_accounts.h"

extern vmCvar_t n_userMail;                      /* seul .integer est utilisé */

void nitrox_SQLite_InitMailsTable(void)
{
    char sql[0x200];

    memset(sql, 0, sizeof(sql));
    if (n_userMail.integer == 0) return;         /* courrier désactivé : aucune table */
    Com_sprintf(sql, sizeof(sql),
                "CREATE TABLE if not exists mails (id INTEGER PRIMARY KEY, sent_by char(32), "
                "sent_to char(32), message varchar(1022));");
    SQLErrCode = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (SQLErrCode != 0)
        G_LogPrintf("! [SQLite::InitMailsTable] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
}

/* ---- envoi d'un courrier ---- */
/* Reconstruit depuis nitrox_SQLite_MailTo (@002e10f0), nitmod 2.3.5 x86_64. */
void G_shrubbot_print(gentity_t *ent, const char *msg);
void Q_strncpyz(char *dest, const char *src, int destsize);
int  Q_stricmp(const char *a, const char *b);
int   Q_SayArgc(void);
char *Q_SayConcatArgs(int start);

#define CL_GUID(c)     ((char *)G_NITMOD_AccountGuid(((gclient_t *)(c))->ps.clientNum))
#define CL_LOGGEDIN(c) (((gclient_t *)(c))->sess.nitmodAcctLoggedIn)   /* 0 = pas identifié */

void nitrox_SQLite_MailTo(gentity_t *ent)
{
    char target[48], message[1024];
    char *client = ent ? (char *)ent->client : NULL;
    adminUser_t *sender;
    char *sql;
    int i;

    if (n_userMail.integer == 0) return;
    if (client && CL_LOGGEDIN(client) == 0) {
        G_shrubbot_print(ent, "^1MailTo: ^gYou have to login first.\n");
        return;
    }
    if (Q_SayArgc() < 3) {
        G_shrubbot_print(ent, "^9usage: ^gmailto [username] [message]\n");
        return;
    }
    Q_SayArgv(1, target, 0x21);
    Q_strncpyz(message, Q_SayConcatArgs(2), 0x3fe);

    for (i = 0; Users[i]; i++)                    /* destinataire = identifiant (login) */
        if (strcmp(target, Users[i]->login) == 0) break;
    if (!Users[i]) {
        G_shrubbot_print(ent, va("^1MailTo: ^gUnknown user: '^7%s^g'.\n", target));
        return;
    }

    sender = Users[0];                            /* original : repli sur le premier utilisateur (console ou expéditeur introuvable) */
    if (client)
        for (i = 0; Users[i]; i++)
            if (Q_stricmp(Users[i]->guid, CL_GUID(client)) == 0) { sender = Users[i]; break; }

    /* l'original formate avec \"%s\" dans un tampon de 0x4b0 octets : un guillemet dans le texte ou un
       message long casse la requête ; ici sqlite3_mprintf avec %Q */
    sql = sqlite3_mprintf("INSERT INTO mails VALUES(NULL, %Q, %Q, %Q);\n", sender->login, target, message);
    SQLErrCode = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : 1;   /* ajout : test de sql NULL */
    if (SQLErrCode != 0) {
        if (sql) G_LogPrintf("! [SQLite::MailTo] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
        sqlite3_free(sql);
        G_shrubbot_print(ent, "^xMail: ^1Internal SQLite error. Message could not be sent.\n");
        return;
    }
    sqlite3_free(sql);
    SQLErrCode = 0;
    G_shrubbot_print(ent, va("^xMail: ^gYour message has been sent to user ^7%s^g.\n", target));
}

/* ---- consultation du courrier ---- */
/* Reconstruit depuis nitrox_SQLite_FindMails (@002e1320) et nitrox_SQLite_callback_mails (@002dec70),
   nitmod 2.3.5 x86_64 ; chaines relevees dans le binaire (0x24a100 : 159 octets, 0x24a1a0 : 79 octets). */
int checkmails_found, headerPrinted;
gentity_t *currentUser;
#define CL_LOGIN(c) (((gclient_t *)(c))->sess.nitmodAcctLogin)

static const char *MailCol(char **argv, int i) { return argv[i] ? argv[i] : ""; }   /* ajout : colonne NULL */

int nitrox_SQLite_callback_mails(void *unused, int argc, char **argv, char **cols)
{
    (void)unused; (void)argc; (void)cols;
    if (headerPrinted == 0) {
        G_shrubbot_print(currentUser, "^7N^1!^7tmod ^xMailer\n");
        G_shrubbot_print(currentUser, "^9-----------------------------------------------\n ^xID ^9| ^xFROM                             ^9| ^xMESSAGE\n^9-----------------------------------------------\n");
        headerPrinted = 1;
    }
    checkmails_found = 1;
    G_shrubbot_print(currentUser, va(" ^x%-2i ^9| ^7%-32s ^9| ^7%s\n^9-----------------------------------------------\n", (int)strtol(MailCol(argv, 0), NULL, 10),
                                     MailCol(argv, 1), MailCol(argv, 3)));
    return 0;
}

void nitrox_SQLite_FindMails(gentity_t *ent)
{
    char *client, *sql;

    checkmails_found = 0;
    if (!ent || n_userMail.integer == 0) return;
    client = (char *)ent->client;
    if (!client) return;                          /* ajout : l'original deréference sans test */
    if (CL_LOGGEDIN(client) == 0) {
        G_shrubbot_print(ent, "^1Mail: ^gYou have to login first.\n");
        return;
    }
    currentUser = ent;
    /* l'original formate avec \"%s\" (Com_sprintf, 0x200 octets) ; ici %Q */
    sql = sqlite3_mprintf("SELECT * FROM mails WHERE sent_to = %Q;", CL_LOGIN(client));
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_mails, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::FindMails] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    currentUser = NULL;
    if (checkmails_found == 0)                    /* meme apres une erreur SQL, comme l'original */
        G_shrubbot_print(ent, "^xMail: ^gEmpty mailbox.\n");
    headerPrinted = 0;
    checkmails_found = 0;
}

/* ---- suppression d'un courrier ---- */
/* Reconstruit depuis nitrox_SQLite_DeleteMail (@002e1450) et nitrox_SQLite_callback_deletemail (@002dea30),
   nitmod 2.3.5 x86_64. */
int deletemail_found;

int nitrox_SQLite_callback_deletemail(void *unused, int argc, char **argv, char **cols)
{
    char *sql;
    (void)unused; (void)argc; (void)cols;

    deletemail_found = 1;
    /* l'original formate avec \"%i\" / \"%s\" (Com_sprintf, 0x200 octets) ; ici %d et %Q ;
       colonne 2 = sent_to de la ligne trouvee */
    sql = sqlite3_mprintf("DELETE FROM mails WHERE id = %d AND sent_to = %Q;",
                          (int)strtol(MailCol(argv, 0), NULL, 10), MailCol(argv, 2));
    SQLErrCode = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::DeleteMail2] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    return 0;
}

void nitrox_SQLite_DeleteMail(gentity_t *ent, int id)
{
    char *client, *sql;

    if (n_userMail.integer == 0) return;
    client = ent ? (char *)ent->client : NULL;
    if (!client) return;                          /* ajout : l'original deréference sans test */
    if (CL_LOGGEDIN(client) == 0) {
        G_shrubbot_print(ent, "^1Deletemail: ^gYou have to login first.\n");
        return;
    }
    sql = sqlite3_mprintf("SELECT * FROM mails WHERE id = %d AND sent_to = %Q;", id, CL_LOGIN(client));
    SQLErrCode = sql ? sqlite3_exec(db, sql, nitrox_SQLite_callback_deletemail, NULL, NULL) : 1;
    if (SQLErrCode != 0 && sql)
        G_LogPrintf("! [SQLite::DeleteMail] Query: \"%s\"\n! ERROR: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_free(sql);
    if (deletemail_found == 0)
        G_shrubbot_print(ent, "^1Deletemail: ^gNo such mail\n");
    else
        G_shrubbot_print(ent, va("^xDeletemail: ^gSucessfully deleted message #%i\n", id));
    deletemail_found = 0;
}
