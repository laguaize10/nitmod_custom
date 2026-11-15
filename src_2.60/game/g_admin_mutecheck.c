/* G_shrubbot_mute_check.part.6 (@001cbf00), nitmod 2.3.5 x86_64 : indique si (guid, mac) correspond a un mute actif.
   VERIFIE Ghidra : ordre des tests, conditions d'expiration, nettoyage d'un mute expire, message "pop".
   DEDUIT : level.numConnectedClients / level.sortedClients = DAT_00dfc820 / DAT_00dfc82c ;
            sess.nitmodCensorMuteTime = client+0xcac.
   Le wrapper original G_shrubbot_mute_check @001cff10 (adminSystemEnabled ? part6(guid, mac) : 0) est a fournir a
   l'integration finale (conflit avec G_shrubbot_mute_check(gentity_t *) du portage). */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_admin_sdk.h"
#include "g_admin_ban.h"

typedef banEntry_t muteEntry_t;
extern muteEntry_t *Mutes[];

void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac);
void nitrox_SaveMutes(gentity_t *ent);
void nitrox_LoadMutes(void);

/* mute expire : demute les joueurs connectes concernes, puis supprime l'entree (base + liste) */
static void ExpireMute(int idx, const char *mac)
{
    muteEntry_t *m = Mutes[idx];
    char cg[0x21], cip[0x10], cmac[0x12];
    gclient_t *cl;
    int i, n;

    for (i = 0; i < level.numConnectedClients; i++) {
        n = level.sortedClients[i];
        FillConnInfo(&g_entities[n], cg, cip, cmac);
        if (!Q_stricmp(m->guid, cg) || (mac[0] && !Q_stricmp(m->mac, cmac))) {
            cl = g_entities[n].client;
            cl->sess.muted = qfalse;
            cl->sess.nitmodCensorMuteTime = -1;
            trap_SendServerCommand(-1, va("pop \"^3Mute for player ^7%s ^3has expired\"", cl->pers.netname));
        }
    }
    m->pendingAdd = 0;
    m->pendingRemove = 1;
    nitrox_SaveMutes(NULL);
    free(m);
    Mutes[idx] = NULL;
    nitrox_LoadMutes();
}

int G_shrubbot_mute_check_part6(const char *guid, const char *mac)
{
    time_t t = time(NULL);
    long now;
    int i, e;

    if (t == 0 || !Mutes[0]) return 0;
    now = (long)t - NITMOD_TIME_EPOCH;
    for (i = 0; Mutes[i]; i++) {
        muteEntry_t *m = Mutes[i];

        if (!Q_stricmp(guid, m->guid)) {
            e = m->expires;
            if (e != 0 && e <= now) { ExpireMute(i, mac); return 0; }
        }
        if (strlen(guid) == 0x20 && !Q_stricmp(m->guid, guid)) return 1;
        if (mac[0]) {
            if (!Q_stricmp(mac, m->mac)) {
                e = m->expires;
                if (e != 0 && e <= now) { ExpireMute(i, mac); return 0; }
            }
            if (Q_stricmp(mac, "00-00-00-00-00-00") != 0 && !Q_stricmp(m->mac, mac)) return 1;
        }
    }
    return 0;
}
