/* Nit_GibAll (@001d08e0) et G_GentitiesAvailable (@001f4f40), nitmod 2.3.5 x86_64. Verifie Ghidra.
   Deduit : DAT_00dfc790 = level.num_entities, champ +0x198 = gentity_t.inuse ; 0x400 = MAX_GENTITIES, 0x40 = MAX_CLIENTS. */
#include "g_local.h"

void Nit_GibAll(void)
{
    int i;
    for (i = 0; i < level.numNonSpectatorClients; i++)
        G_Damage(&g_entities[level.sortedClients[i]], NULL, NULL, NULL, NULL, 0, 0x28, 0);
}

int G_GentitiesAvailable(void)
{
    int i, n = MAX_GENTITIES - level.num_entities;
    for (i = MAX_CLIENTS; i < level.num_entities; i++)
        if (!g_entities[i].inuse) n++;
    return n;
}

/* BG_TeamName (@0014e090) : verifie Ghidra. 1 = axis, 2 = allies, 3 = spectator, sinon "". */
const char *BG_TeamName(int team)
{
    switch (team) {
    case 1:  return "axis";
    case 2:  return "allies";
    case 3:  return "spectator";
    default: return "";
    }
}
