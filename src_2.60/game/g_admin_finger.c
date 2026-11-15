/* G_shrubbot_finger (@001d6410), nitmod 2.3.5 x86_64. Pas de brouillon : ecrit depuis le decompile Ghidra (verifie).
   Deduit : "Slot" = numero de slot (aucun argument visible dans Ghidra) ; sess.playerType = client+0xbd0.
   Ecarts : guid/ip/mac via FillConnInfo (l'original lit client+0x620/+0x657/+0xafc ; l'IP perd ici son port).
   Le "%s" de "^1INVALID%s" reste litteral, comme dans l'original. */
#include <string.h>
#include "g_local.h"
#include "g_admin_types.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito);
void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac);
adminUser_t *GetUserPointer(gentity_t *ent);
const char *BG_TeamName(int team);

int G_shrubbot_finger(gentity_t *ent, int skiparg)
{
    char name[48], guid[0x21], ip[0x10], mac[0x12], ui[0x400], client[0x100], build[0x100];
    int matches[64], idx, level;
    gentity_t *t;
    adminUser_t *u;

    if (Q_SayArgc() != skiparg + 2) { G_shrubbot_print(ent, "^9usage: ^g!finger [name|slot#]\n"); return 0; }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) {
        char buf[1024];
        G_MatchOnePlayer(matches, buf, 0x400);
        G_shrubbot_print(ent, va("^1finger %s\n", buf));
        return 0;
    }
    idx = matches[0];
    t = &g_entities[idx];
    FillConnInfo(t, guid, ip, mac);
    level = nitrox_GetAdminLevel(t, 0);
    u = GetUserPointer(t);

    G_shrubbot_print(ent, va("^9Information about ^7%s\n", t->client->pers.netname));
    G_shrubbot_print(ent, va("^9Slot:   ^g%i\n", idx));
    if (t->client->sess.sessionTeam == TEAM_SPECTATOR)
        G_shrubbot_print(ent, va("^9Team:   ^7%s\n", BG_TeamName(TEAM_SPECTATOR)));
    else
        G_shrubbot_print(ent, va("^9Team:   ^7%s ^9(^7%s^9)\n", BG_TeamName(t->client->sess.sessionTeam),
                                 BG_ClassnameForNumber(t->client->sess.playerType)));
    if (strlen(guid) == 0x20) G_shrubbot_print(ent, va("^9NGUID:  ^g%s\n", guid));
    else                      G_shrubbot_print(ent, "^9NGUID:  ^1INVALID%s\n");
    G_shrubbot_print(ent, va("^9IP:     ^g%s\n", ip));
    G_shrubbot_print(ent, va("^9MAC:    ^g%s\n", mac));

    trap_GetUserinfo(idx, ui, sizeof(ui));
    Q_strncpyz(client, Info_ValueForKey(ui, "etVersion"), sizeof(client));
    if (client[0]) G_shrubbot_print(ent, va("^9Client: ^g%s\n", client));
    Q_strncpyz(build, Info_ValueForKey(ui, "build"), sizeof(build));
    if (build[0]) G_shrubbot_print(ent, va("^9Mod build: ^g%s\n", build));

    if (u) {
        G_shrubbot_print(ent, va("^9Level:  ^g%i^7\n", level));
        G_shrubbot_print(ent, va("^9GText:  ^g%s\n", u->gtext));
        G_shrubbot_print(ent, va("^9GAudio: ^g%s\n", u->gsound));
        if (u->login[0]) G_shrubbot_print(ent, va("^2Registered user\n^9Username: ^g%s\n", u->login));
        return 1;
    }
    G_shrubbot_print(ent, "Admin information temporarly unavailable.\n");
    return 1;
}
