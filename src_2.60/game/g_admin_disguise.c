/* Cmd_GiveDisguise_f (@0016de00), G_shrubbot_disguise (@001cc7a0) + part.12 (@001cc610), nitmod 2.3.5 x86_64.
   Verifie Ghidra : usage, tests d'equipe, messages. Signature (ent, skiparg) ; ent == NULL = console.
   Cmd_GiveDisguise_f : le graphe de sauts de Ghidra (tests "lettre OU numero" fusionnes par le compilateur) a ete
   recopie tel quel dans un banc d'essai puis compare a cette forme else-if sur 276 entrees (premiere lettre x suites
   numeriques) : aucune difference. Numero : strtol, borne a [-1, 4] ; seule la 1re lettre compte (Q_stricmpn(.., 1)).
   Correspondances : client+0x16c = powerups[7] de l'original = ps.powerups[PW_OPS_DISGUISED] du projet (numerotation
   differente en memoire, cf. nitmod_powerup_ids.h : la base 0x150 est verifiee par assertion), +0x170/174/178 =
   PW_OPS_CLASS_1/2/3 (bits 1, 2, 4 du numero de classe) ; +0x5360 = disguiseNetname (copie 0x24 de pers.netname),
   +0x5384 = disguiseRank (<- sess.rank, +0xc54) : correspondance deduite (noms du projet g_local.h:941-942).
   Chaines lues dans le binaire : "e" (DAT_0033e632), "s" (DAT_0032cdbe), "-1" (DAT_003390bd, compare sur 1 caractere).
   La classe vient de ConcatArgs(skiparg + 2) (tout le reste de la ligne). L'usage (classe vide) part vers la CIBLE. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "g_local.h"

int G_MatchOnePlayer(int *plist, char *out, int size);
char *ConcatArgs(int start);

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(gclient_t, ps.powerups) == 0x150, "ps.powerups (original : emplacement 7 = 0x16c = PW_OPS_DISGUISED, cf. nitmod_powerup_ids.h)");
#endif
_Static_assert(PW_OPS_CLASS_1 == PW_OPS_DISGUISED + 1 && PW_OPS_CLASS_2 == PW_OPS_DISGUISED + 2 &&
               PW_OPS_CLASS_3 == PW_OPS_DISGUISED + 3, "PW_OPS_CLASS_x");

#define L(c) (Q_stricmpn(arg, (c), 1) == 0)

void Cmd_GiveDisguise_f(gentity_t *ent, int skiparg)
{
    char *arg;
    int n, cls;
    const char *msg;
    int clientNum = (int)(ent - g_entities);

    arg = ConcatArgs(skiparg + 1);
    if (*arg == '\0') {
        trap_SendServerCommand(clientNum, "print \"^9usage : ^7givedisguise ^2<class>\n\"");
        trap_SendServerCommand(clientNum, "print \"^9        available choices are ^2s, m, e, f, ^9and ^2c^9, or the numbers ^20 ^9through ^24\n\"");
        trap_SendServerCommand(clientNum, "print \"^2        -1 ^9removes any current disguise.\n\"");
        return;
    }
    n = (int)strtol(arg, NULL, 10);
    if (n < -1) n = -1;
    if (n > 4) n = 4;
    /* ordre des tests = ordre du binaire : m/1, e/2, f/3, c/4, '-'/-1, sinon Soldat */
    if (L("m") || n == 1)      { cls = 1; msg = "^9givedisguise : ^7Medic\n"; }
    else if (L("e") || n == 2) { cls = 2; msg = "^9givedisguise : ^7Engineer\n"; }
    else if (L("f") || n == 3) { cls = 3; msg = "^9givedisguise : ^7Field Ops\n"; }
    else if (L("c") || n == 4) { cls = 4; msg = "^9givedisguise : ^7Covert Ops\n"; }
    else if (L("-") || n == -1) {
        trap_SendServerCommand(clientNum, "print \"^9givedisguise : ^7Removing disguise\n\"");
        ent->client->ps.powerups[PW_OPS_DISGUISED] = 0;
        return;
    } else                     { cls = 0; msg = "^9givedisguise : ^7Soldier\n"; }

    ent->client->ps.powerups[PW_OPS_DISGUISED] = 1;
    ent->client->ps.powerups[PW_OPS_CLASS_1] = cls & 1;
    ent->client->ps.powerups[PW_OPS_CLASS_2] = cls & 2;
    ent->client->ps.powerups[PW_OPS_CLASS_3] = cls & 4;
    Q_strncpyz(ent->client->disguiseNetname, ent->client->pers.netname, 0x24);
    ent->client->disguiseRank = ent->client->sess.rank;
    trap_SendServerCommand(clientNum, va("print \"%s\"", (char *)msg));
    ClientUserinfoChanged(ent->s.clientNum);
}

int G_shrubbot_disguise(gentity_t *ent, int skiparg)
{
    char name[48], buf[1024];
    int matches[64];
    gentity_t *t;

    if (skiparg + 2 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!disguise [name|slot#] [class]^7\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    if (ClientNumbersFromString(name, matches) == 1) {
        t = &g_entities[matches[0]];
        if (t->client->sess.sessionTeam == TEAM_AXIS || t->client->sess.sessionTeam == TEAM_ALLIES) {
            Cmd_GiveDisguise_f(t, skiparg + 1);
            return 1;
        }
        G_shrubbot_print(ent, "^1disguise error: ^9Player must be on a team.^7\n");
        return 0;
    }
    G_MatchOnePlayer(matches, buf, 0x400);
    G_shrubbot_print(ent, va("^1disguise %s\n", buf));
    return 0;
}
