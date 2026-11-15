/* Reconstruit depuis nitrox_SetAdminPointers (@002e3cb0) et nitrox_InitAdminSystem (@002e3580),
   nitmod 2.3.5 x86_64. */

#include "g_admin_sdk.h"
void nitrox_SaveSingleBan(void *b, int mode);    /* g_admin_bansave.c */
void nitrox_SaveSingleMute(void *m, int mode);   /* g_admin_mutes.c */

#define NITMOD_TIME_EPOCH 946490400           /* 0x386a4c20 */
#define EXPIRY_OFFSET     0x48c               /* int, dans une entrée de ban ou de mute */

/* ent : gentity (+400 = client, +0x6d8 = user admin), user : fiche utilisateur ou NULL */
void nitrox_SetAdminPermissions(void *user);
void nitrox_SetAdminCommandPermissions(void *user);
int  G_NITMOD_IsDemoClient(int clientNum, int demoState, int demoClients);

/* Original @002e3cb0 : ent+0x6d8 = nitmodAdminUser ; test client+0x54fc == 0 = pas un client de demo. */
void nitrox_SetAdminPointers(gentity_t *ent, adminUser_t *user)
{
    if (!ent || !adminSystemEnabled) return;
    if (!ent->client) return;
    if (G_NITMOD_IsDemoClient(ent->s.clientNum,
            trap_Cvar_VariableIntegerValue("sv_demoState"),
            trap_Cvar_VariableIntegerValue("sv_demoClients"))) return;

    if (user)
        nitrox_SetAdminPermissions(user);
    nitrox_SetAdminCommandPermissions(user);
    ent->nitmodAdminUser = user;
}

/* Supprime les entrées expirées d'un tableau (bans ou mutes) ; renvoie le nombre supprimé */
static int ClearExpired(char **list, void (*saveSingle)(void *, int))
{
    time_t now;
    int expiry, count = 0, i;

    now = time(NULL);
    if (now == 0) return 0;
    now -= NITMOD_TIME_EPOCH;

    for (i = 0; list[i]; i++) {
        expiry = *(int *)(list[i] + EXPIRY_OFFSET);
        if (expiry != 0 && expiry <= (int)now) {
            count++;
            saveSingle(list[i], 0);
        }
    }
    return count;
}

void nitrox_InitAdminSystem(void)
{
    int n;

    adminSystemEnabled = 1;
    G_LogPrintf("-----------------------------------\n");
    G_LogPrintf("| [Admin::Initialize] Initializing Admin System...\n");

    nitrox_LoadDBFiles(0, 0xffffffff);
    nitrox_SQLite_init();
    nitrox_InitUsersTable();
    nitrox_InitBansTable();
    nitrox_InitMutesTable();
    nitrox_InitMailsTable();
    nitrox_LoadUsers();
    nitrox_LoadBans();
    nitrox_LoadMutes();

    if (adminSystemEnabled) {
        nitrox_ClearInvalidUsers();
        if (adminSystemEnabled) {
            G_LogPrintf("| [Admin::ClearExpiredBans] Looking for expired bans...\n");
            if (Bans[0] && (n = ClearExpired(Bans, (void (*)(void *, int))nitrox_SaveSingleBan)) != 0) {
                G_LogPrintf("| [Admin::ClearExpiredBans] Cleared %d expired ban%s. Reloading...\n",
                            n, (n == 1) ? "" : "s");
                nitrox_LoadBans();
            }
            if (adminSystemEnabled) {
                G_LogPrintf("| [Admin::ClearExpiredMutes] Looking for expired mutes...\n");
                if (Mutes[0] && (n = ClearExpired(Mutes, (void (*)(void *, int))nitrox_SaveSingleMute)) != 0) {
                    G_LogPrintf("| [Admin::ClearExpiredMutes] Cleared %d expired mute%s. Reloading...\n",
                                n, (n == 1) ? "" : "s");
                    nitrox_LoadMutes();
                }
                if (adminSystemEnabled) {
                    G_LogPrintf("| [Admin::Initialize] Done!\n");
                    G_LogPrintf("-----------------------------------\n");
                    return;
                }
            }
        }
    }
    G_LogPrintf("! [Admin::Initialize] Couldn't initialize Admin System!\n");
    G_shrubbot_cleanup();
    G_LogPrintf("-----------------------------------\n");
}
