/* Reconstruit depuis nitrox_user_login (@00219e00), nitmod 2.3.5 x86_64 (verifie Ghidra : conditions,
   messages, boucle sur Users). Ecarts : garde NULL sur le NGUID ; NITMOD_SHA1Text a la place de G_SHA1. */
#include "g_admin_sdk.h"
#include "g_local.h"
#include "g_nitmod_accounts.h"
#include "nitmod_sha1.h"
#include <string.h>

void nitrox_user_login(gentity_t *ent)
{
    char user[0x21], pass[0x21], hash[41];
    const char *guid;
    int i;

    if (!ent || n_userMail.integer == 0 || !ent->client || !adminSystemEnabled) return;
    guid = G_NITMOD_AccountGuid(ent->client->ps.clientNum);
    if (!guid || strlen(guid) != 0x20) {
        G_shrubbot_print(ent, "^1Login: ^gYou have an invalid NGUID.\n");
        return;
    }
    if (Q_SayArgc() < 3) {
        G_shrubbot_print(ent, "^9usage: ^glogin [username] [password]\n");
        return;
    }
    Q_SayArgv(1, user, sizeof(user));
    Q_SayArgv(2, pass, sizeof(pass));
    NITMOD_SHA1Text(pass, hash);
    for (i = 0; Users[i]; i++) {
        if (Q_stricmp(guid, Users[i]->guid) != 0) continue;
        if (strcmp(user, Users[i]->login) != 0) {
            G_shrubbot_print(ent, "^1Login: ^gUsername doesn't match your NGUID\n");
            return;
        }
        if (strcmp(hash, Users[i]->password) != 0) {
            G_shrubbot_print(ent, "^1Login: ^gInvalid password\n");
            return;
        }
        ent->client->sess.nitmodAcctLoggedIn = 1;
        Q_strncpyz(ent->client->sess.nitmodAcctLogin, Users[i]->login, sizeof(ent->client->sess.nitmodAcctLogin));
        G_shrubbot_print(ent, "^xLogin: ^gYou have successfully logged in to your account\n");
        return;
    }
}
