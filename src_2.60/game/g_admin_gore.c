/* G_shrubbot_gibme (@001d2fb0), G_shrubbot_splat (@001d2d20), G_shrubbot_splata (@001cc280), nitmod 2.3.5 x86_64.
   Verifie Ghidra : conditions, messages, appels G_Damage. Signature (ent, skiparg) ; ent == NULL pour la console.
   Ecarts / non verifie :
   - gibme : DAT_0302c4a8 = match en pause (ecrit par G_pause_cmd/G_refPause_cmd) ; repris via level.match_pause (correspondance deduite).
   - splat : le cpm part vers l'admin appelant seulement (deduit de l'arithmetique Ghidra) ; rien pour la console.
   - messages d'erreur via G_shrubbot_print (l'original : print "%s" vers le client, DecolorString+G_Printf console).
   - nitrox_GetAdminLevel : 2e argument perdu par Ghidra dans splata, mis a 0. */
#include "g_local.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
int nitrox_GetAdminLevel(gentity_t *ent, int arg);

#define NIT_PMF_LIMBO 0x4000   /* original client+0xd & 0x40 = bit 14 de ps.pm_flags (+0xc) */

int G_shrubbot_gibme(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (!ent) {
        G_shrubbot_print(NULL, "^1gibme error: ^9You are on the server console, you can't gib yourself^7\n");
        return 0;
    }
    if ((ent->client->ps.pm_flags & NIT_PMF_LIMBO) || ent->health < 1) {
        G_shrubbot_print(ent, "^1gibme error: ^9You must be alive to use this command^7\n");
        return 0;
    }
    if (level.match_pause != PAUSE_NONE) return 0;   /* original : DAT_0302c4a8 != 0 -> retour 0 sans message (sens verifie par ses ecrivains, champ projet deduit) */
    if (ent->client->sess.sessionTeam == TEAM_SPECTATOR) {
        G_shrubbot_print(ent, "^1gibme error: ^9You must be on a team to use ^g!gibme^7\n");
        return 0;
    }
    G_Damage(ent, ent, ent, NULL, NULL, 0, 0x28, 0x40);
    return 1;
}

int G_shrubbot_splat(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64];
    gentity_t *target;

    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!splat ^7[name|slot#]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) != 1) {
        G_MatchOnePlayer(matches, buf, 0x400);
        G_shrubbot_print(ent, va("^1splat %s\n", buf));
        return 0;
    }
    target = &g_entities[matches[0]];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(target, 0)) {
        G_shrubbot_print(ent, "^1splat error: ^9Specified player has a higher level admin than you.^7\n");
        return 0;
    }
    if ((unsigned)(target->client->sess.sessionTeam - 1) > 1) {
        G_shrubbot_print(ent, "^1splat error: ^9player isn't on a team^7\n");
        return 0;
    }
    G_Damage(target, NULL, NULL, NULL, NULL, 0, 0x28, 0);
    if (ent)
        trap_SendServerCommand((int)(ent - g_entities), va("cpm \"^xsplat: ^7%s ^9went splat^7\"", target->client->pers.netname));
    return 1;
}

int G_shrubbot_splata(gentity_t *ent, int skiparg)
{
    int i, count = 0;
    gentity_t *target;

    (void)skiparg;
    for (i = 0; i < level.numNonSpectatorClients; i++) {
        target = &g_entities[level.sortedClients[i]];
        if (!ent || nitrox_GetAdminLevel(target, 0) <= nitrox_GetAdminLevel(ent, 0)) {
            count++;
            G_Damage(target, NULL, NULL, NULL, NULL, 0, 0x28, 0);
        }
    }
    trap_SendServerCommand(-1, va("cpm \"^xsplata: ^7%d ^9players splattered^7\"", count));
    return 1;
}
