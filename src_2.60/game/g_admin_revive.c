/* G_shrubbot_revive (@001cce30) + part.11 (@001ccc40), G_shrubbot_sniperwar (@001d35d0), nitmod 2.3.5 x86_64.
   Verifie Ghidra. Signature (ent, skiparg) ; ent == NULL pour la console.
   revive : le test d'argument de l'original est "skiparg < Q_SayArgc()" (et PAS skiparg+1 <), repris tel quel :
   sans nom, la branche "se reanimer soi-meme" n'est donc atteinte que si skiparg >= argc.
   Aucun controle de niveau dans revive (comme l'original). ReviveEntity(NULL, cible) = ReviveEntity(0, ...) de l'original.
   sniperwar : copie de panzerwar avec g_war = 2 ; la boucle G_Damage(..., 0x28, 0) sur les joueurs non-spectateurs
   est Nit_GibAll (meme choix que G_shrubbot_panzerwar du projet, g_admin_fun.c). "1"/"0" = DAT_00337663 / DAT_0032ab32 (deduit). */
#include <string.h>
#include "g_local.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
void Nit_GibAll(void);

#define OnTeam(t) ((t)->client->sess.sessionTeam == TEAM_AXIS || (t)->client->sess.sessionTeam == TEAM_ALLIES)

int G_shrubbot_revive(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64];
    gentity_t *t;

    if (skiparg < Q_SayArgc()) {
        Q_SayArgv(skiparg + 1, name, 0x24);
        if (ClientNumbersFromString(name, matches) != 1) {
            G_MatchOnePlayer(matches, buf, 0x400);
            G_shrubbot_print(ent, va("^1revive %s\n", buf));
            return 0;
        }
        t = &g_entities[matches[0]];
        if (OnTeam(t)) {
            if (t->health < 1) {
                ReviveEntity(NULL, t);
                return 1;
            }
            G_shrubbot_print(ent, va("^1revive error: ^7%s ^9is alive.^7\n\n", t->client->pers.netname));
        } else {
            G_shrubbot_print(ent, va("^1revive error: ^7%s ^9is not in a team.^7\n", t->client->pers.netname));
        }
        return 0;
    }
    if (ent) {
        const char *msg = "^1revive error: ^9You are not on a team.^7\n";
        if (OnTeam(ent)) {
            if (ent->health < 1) {
                ReviveEntity(NULL, ent);
                return 1;
            }
            msg = "^1revive error: ^9You are alive.^7\n";
        }
        G_shrubbot_print(ent, msg);
    }
    return 0;
}

int G_shrubbot_sniperwar(gentity_t *ent, int skiparg)
{
    char arg[56];
    const char *msg;

    if (skiparg + 1 >= Q_SayArgc()) { G_shrubbot_print(ent, "^9usage : ^g!sniperwar [1|on|0|off]^7\n"); return 0; }
    Q_SayArgv(skiparg + 1, arg, 0x24);
    if (Q_stricmp(arg, "1") == 0 || Q_stricmp(arg, "on") == 0) {
        if (trap_Cvar_VariableIntegerValue("g_war") == 2) { G_shrubbot_print(ent, "^1sniperwar error: ^9Sniperwar is already enabled.^7\n"); return 0; }
        trap_Cvar_Set("g_war", "2");
        Nit_GibAll();
        msg = "cpm \"^xsniperwar: ^2Enabled !\"";
    } else if (Q_stricmp(arg, "0") == 0 || Q_stricmp(arg, "off") == 0) {
        if (trap_Cvar_VariableIntegerValue("g_war") != 2) { G_shrubbot_print(ent, "^1sniperwar error: ^9Sniperwar is already disabled.^7\n"); return 0; }
        trap_Cvar_Set("g_war", "0");
        Nit_GibAll();
        msg = "cpm \"^xsniperwar: ^1Disabled !\"";
    } else {
        return 0;
    }
    trap_SendServerCommand(-1, msg);
    return 1;
}
