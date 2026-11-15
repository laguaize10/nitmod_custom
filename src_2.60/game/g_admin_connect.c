/* Reconstruit depuis G_SetDefaultLevel (@00165850) et G_SetDefaultLevel.part.4 (@00162ec0), nitmod 2.3.5 x86_64.
   Appelée quand un joueur se connecte, et par nitrox_SQLite_LoadUsers pour les joueurs déjà connectés.
   noSave == 0 : un nouvel utilisateur est enregistré dans la base ; noSave != 0 : seulement en mémoire. */
#include <string.h>
#include "g_admin_sdk.h"
#include "g_nitmod_accounts.h"

#define CLIENT(e) ((e)->client)
int G_NITMOD_IsDemoClient(int clientNum, int demoState, int demoClients);

extern int           adminSystemEnabled;
extern adminUser_t  *Users[];                       /* terminé par NULL */

adminUser_t  *AllocUser(void);
adminLevel_t *nitrox_LevelPointer(int level);
void          nitrox_SaveSingleUser(adminUser_t *u, int mode);
void          nitrox_SetAdminPointers(gentity_t *ent, adminUser_t *user);

#define CL_NETNAME(c)  ((c)->pers.netname)   /* original : client+0x5fc */
#define CL_GUID(c)     guidbuf               /* original : client+0x620 */
#define CL_IP(c)       ipbuf                 /* original : client+0x657 (IP sans le port) */
#define CL_MAC(c)      macbuf                /* original : client+0xafc */
/* guid = compte nitmod, ip = clé userinfo "ip" sans le port (15 car. max, comme nitrox_CacheClientIP),
   mac = clé userinfo "x" (envoyée par le cgame d'origine), défaut "00-00-00-00-00-00" (ClientConnect @00169ff0). */
void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac)
{
    char ui[MAX_INFO_STRING], tmp[64], *p;
    const char *g = G_NITMOD_AccountGuid(ent->s.clientNum);

    Q_strncpyz(guid, g ? g : "", 0x21);
    trap_GetUserinfo(ent->s.clientNum, ui, sizeof(ui));
    Q_strncpyz(tmp, Info_ValueForKey(ui, "ip"), sizeof(tmp));
    p = strchr(tmp, ':');
    if (p) *p = 0;
    Q_strncpyz(ip, tmp, 0x10);
    Q_strncpyz(tmp, Info_ValueForKey(ui, "x"), sizeof(tmp));
    Q_strncpyz(mac, tmp[0] ? tmp : "00-00-00-00-00-00", 0x12);
}

void G_SetDefaultLevel(gentity_t *ent, int noSave)
{
    gclient_t *cl;
    char ipbuf[0x10], macbuf[0x12], guidbuf[0x21];
    adminUser_t *u;
    int i, found = 0, changed = 0;

    if (!ent || !adminSystemEnabled) return;
    cl = CLIENT(ent);
    if (!cl) return;
    if (G_NITMOD_IsDemoClient(ent->s.clientNum,
            trap_Cvar_VariableIntegerValue("sv_demoState"),
            trap_Cvar_VariableIntegerValue("sv_demoClients"))) return;
    FillConnInfo(ent, guidbuf, ipbuf, macbuf);

    /* utilisateur déjà connu : retrouvé par son guid, nom/ip/mac remis à jour */
    for (i = 0; Users[i]; i++) {
        u = Users[i];
        if (u->guid[0] && strcmp(u->guid, CL_GUID(cl)) == 0) {
            if (strcmp(u->name, CL_NETNAME(cl)) != 0) { Q_strncpyz(u->name, CL_NETNAME(cl), sizeof(u->name)); changed = 1; }
            if (strcmp(u->ip,   CL_IP(cl))     != 0) { Q_strncpyz(u->ip,   CL_IP(cl),     sizeof(u->ip));   changed = 1; }
            if (strcmp(u->mac,  CL_MAC(cl))    != 0) { Q_strncpyz(u->mac,  CL_MAC(cl),    sizeof(u->mac));  changed = 1; }
            found = 1;
            u->dirty = changed;       /* écrase aussi la marque posée au chargement si le niveau était inconnu */
            nitrox_SetAdminPointers(ent, u);
        }
    }
    if (found) return;

    /* nouveau joueur : fiche au niveau 0 */
    if (i >= MAX_USERS) return;       /* ajout : l'original n'a pas de limite ici */
    u = AllocUser();
    u->level = nitrox_LevelPointer(0);
    Q_strncpyz(u->name, CL_NETNAME(cl), sizeof(u->name));
    Q_strncpyz(u->guid, CL_GUID(cl),    sizeof(u->guid));
    Q_strncpyz(u->ip,   CL_IP(cl),      sizeof(u->ip));
    Q_strncpyz(u->mac,  CL_MAC(cl),     sizeof(u->mac));
    Users[i] = u;
    if (!noSave) {
        nitrox_SaveSingleUser(u, 1);
        u = Users[i];                 /* l'original relit le pointeur après l'enregistrement */
    }
    nitrox_SetAdminPointers(ent, u);
}
