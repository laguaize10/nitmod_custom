/* Reconstruit depuis nitrox_user_register (@00219b10), nitrox_MailTo (@0021a130), nitrox_CheckMails (@0021a150),
   nitmod 2.3.5 x86_64. Verifie Ghidra : conditions, messages, boucle Users, validation alphanumerique.
   Ecarts : garde NULL sur le NGUID ; NITMOD_SHA1Text a la place de G_SHA1 ; le test client+0x54fc != 0 de
   repris via pers.nitmodDemoClient (client+0x54fc = client de demo, verifie Ghidra) ; wrappers : parametre ent deduit (perdu par Ghidra). */
#include "g_admin_sdk.h"
#include "g_local.h"
#include "g_nitmod_accounts.h"
#include "nitmod_sha1.h"
#include <string.h>

void nitrox_SQLite_MailTo(gentity_t *ent);
void nitrox_SQLite_FindMails(gentity_t *ent);
void nitrox_SQLite_DeleteMail(gentity_t *ent, int id);
void nitrox_SQLite_SaveUser(adminUser_t *u, int mode);   /* original @002e3070 ; defini dans g_admin_sql.c (verifie Ghidra : modes, colonnes, erreurs) */

static int AlnumOnly(const char *s)
{
    for (; *s; s++) {
        if (!((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))) return 0;
    }
    return 1;
}

void nitrox_user_register(gentity_t *ent)
{
    char user[0x21], pass[0x21], hash[41];
    const char *guid;
    int i;

    if (!ent || n_userMail.integer == 0 || !ent->client || !adminSystemEnabled) return;
    if (ent->client->pers.nitmodDemoClient) return; /* original client+0x54fc : client de demo serveur (verifie Ghidra) */
    guid = G_NITMOD_AccountGuid(ent->client->ps.clientNum);
    if (!guid || strlen(guid) != 0x20) {
        G_shrubbot_print(ent, "^1Register: ^gYou have an invalid NGUID.\n");
        return;
    }
    if (Q_SayArgc() < 3) {
        G_shrubbot_print(ent, "^9usage: ^gregister [username(32 char max)] [password(32 char max)]\n");
        return;
    }
    Q_SayArgv(1, user, sizeof(user));
    Q_SayArgv(2, pass, sizeof(pass));
    if (!AlnumOnly(user)) {
        G_shrubbot_print(ent, "^1Register: ^gUsername can only contain letters and numbers.\n");
        return;
    }
    if (!AlnumOnly(pass)) {
        G_shrubbot_print(ent, "^1Register: ^gPassword can only contain letters and numbers.\n");
        return;
    }
    NITMOD_SHA1Text(pass, hash);
    for (i = 0; Users[i]; i++) {
        if (Q_stricmp(guid, Users[i]->guid) != 0) continue;
        if (Users[i]->login[0] != '\0') {
            G_shrubbot_print(ent, va("^1Register: ^gYou are already registered as '^7%s^g' on this server.\n", Users[i]->login));
            return;
        }
        Q_strncpyz(Users[i]->login, user, sizeof(Users[i]->login));
        Q_strncpyz(Users[i]->password, hash, sizeof(Users[i]->password));
        if (adminSystemEnabled) nitrox_SQLite_SaveUser(Users[i], 2);
        G_shrubbot_print(ent, va("^xRegister: ^gYou are now registered on this server.\n^gYour username is: ^7%s\n^gYour password is: ^7%s\n", Users[i]->login, pass));
        nitrox_SetAdminPointers(ent, Users[i]);
        return;
    }
}

void nitrox_MailTo(gentity_t *ent)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_MailTo(ent);
}

void nitrox_CheckMails(gentity_t *ent)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_FindMails(ent);
}

/* verifie Ghidra @0021a170 : meme forme que MailTo/CheckMails (parametre ent deduit) */
void nitrox_DeleteMail(gentity_t *ent, int id)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_DeleteMail(ent, id);
}
