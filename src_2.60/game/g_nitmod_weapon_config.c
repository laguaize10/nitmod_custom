#include "g_local.h"
#include "g_nitmod_restrictions.h"
#include "nitmod_protocol.h"
#include <limits.h>

enum { NITMOD_TRACKED_WEAPON_CVARS = 10 };
static vmCvar_t trackedWeaponCvars[NITMOD_TRACKED_WEAPON_CVARS];
static int weaponModificationCounts[NITMOD_TRACKED_WEAPON_CVARS];
static qboolean weaponCvarsRegistered;

int G_NITMOD_UpdateWeaponConfiguration(void) {
    int i, changed = 0;
    if(!weaponCvarsRegistered) return 0;
    for(i = 0; i < NITMOD_TRACKED_WEAPON_CVARS; ++i) {
        trap_Cvar_Update(&trackedWeaponCvars[i]);
        if(weaponModificationCounts[i] != trackedWeaponCvars[i].modificationCount) {
            weaponModificationCounts[i] = trackedWeaponCvars[i].modificationCount;
            changed = 1;
        }
    }
    return changed;
}

int G_NITMOD_ConfiguredWarMode(void) {
    /* g_war is the first registration below, initialized by the engine. */
    return weaponCvarsRegistered ? trackedWeaponCvars[0].integer : 0;
}

int G_NITMOD_ConfiguredWeaponFlags(void) {
    /* Third tracked registration is g_weapons; no per-usercmd engine query. */
    return weaponCvarsRegistered ? trackedWeaponCvars[2].integer : 0;
}

int G_NITMOD_ConfiguredNoReload(void) {
    return weaponCvarsRegistered ? trackedWeaponCvars[9].integer : 0;
}

unsigned int G_NITMOD_ConfiguredMedicOptions(void) {
    return weaponCvarsRegistered ? (unsigned int)trackedWeaponCvars[8].integer : 0;
}

int G_NITMOD_ReadMedicOptions( unsigned int *options ) {
    if( !options || !weaponCvarsRegistered ) return 0;
    *options = (unsigned int)trackedWeaponCvars[8].integer;
    return 1;
}

int G_NITMOD_RefreshWeaponSnapshot( nitmodGameState_t *state ) {
    nitmodWeaponPolicyInput_t input;
    nitmodGameState_t next;
    if( !state ) return 0;
    memset(&input, 0, sizeof(input));
    if( !G_NITMOD_ReadWeaponConfiguration(&input) ) return 0;
    next = *state;
    next.panzerRestriction = input.panzerPercent;
    next.maxPanzers = input.maxPanzers;
    next.maxMG42s = input.maxMG42s;
    next.maxFlamers = input.maxFlamers;
    next.maxMortars = input.maxMortars;
    next.maxRifleGrenades = input.maxRifleGrenades;
    next.weapons = input.weaponsOptions <= INT_MAX ? (int)input.weaponsOptions :
        -1 - (int)(UINT_MAX - input.weaponsOptions);
    *state = next;
    return 1;
}

void G_NITMOD_RegisterWeaponConfiguration( void ) {
    /* Original gameCvarTable entries, verified by extract_weapon_cvars.py.
     * Existing native sv_maxclients/heavy restriction/maxPanzers stay owned
     * by gameCvarTable. These flags are all zero (no latch/reset). */
    static const struct { const char *name; const char *value; int flags; } defaults[] = {
        { "g_war", "0", 0 },
        { "g_pickAnyWeapon", "0", 0 },
        { "g_weapons", "0", 0 },
        { "team_panzerRestriction", "0", 0 },
        { "team_maxFlamers", "-1", 0 },
        { "team_maxMG42s", "-1", 0 },
        { "team_maxMortars", "-1", 0 },
        { "team_maxriflegrenades", "-1", 0 },
        { "g_medics", "0", 0 },
        { "g_noReload", "0", 0 }
    };
    int i;
    typedef char trackedCountCheck[(sizeof(defaults) / sizeof(defaults[0]) == NITMOD_TRACKED_WEAPON_CVARS) ? 1 : -1];
    for( i = 0; i < sizeof(defaults) / sizeof(defaults[0]); i++ ) {
        trap_Cvar_Register(&trackedWeaponCvars[i], defaults[i].name, defaults[i].value, defaults[i].flags);
        weaponModificationCounts[i] = trackedWeaponCvars[i].modificationCount;
        /* Part of the original single cvar table: counted with the rest. */
        if(G_NITMOD_CountCvar(defaults[i].name)) nitmodCvarCount++;
    }
    weaponCvarsRegistered = qtrue;
    { extern void G_PanzerwarApplyPending(void); G_PanzerwarApplyPending(); }
}

int G_NITMOD_ReadWeaponConfiguration( nitmodWeaponPolicyInput_t *input ) {
    nitmodWeaponPolicyInput_t next;
    if( !input || !weaponCvarsRegistered ) return 0;
    /* Original G_IsWeaponDisabled/G_CanPickupWeapon/nitmod_SendNCS read
     * vmCvar.integer (+12). Use the same registered, frame-updated values
     * as movement and snapshots; Cvar text is not a network integer token. */
    next = *input;
    next.warMode = trackedWeaponCvars[0].integer;
    next.pickAnyWeapon = trackedWeaponCvars[1].integer;
    next.weaponsOptions = (unsigned int)trackedWeaponCvars[2].integer;
    next.heavyPercent = g_heavyWeaponRestriction.integer;
    next.maxClients = g_maxclients.integer;
    next.panzerPercent = trackedWeaponCvars[3].integer;
    next.maxPanzers = team_maxPanzers.integer;
    next.maxFlamers = trackedWeaponCvars[4].integer;
    next.maxMG42s = trackedWeaponCvars[5].integer;
    next.maxMortars = trackedWeaponCvars[6].integer;
    next.maxRifleGrenades = trackedWeaponCvars[7].integer;
    *input = next;
    return 1;
}

/* !panzerwar 2/3 : relire g_war tout de suite (sans attendre la mise a jour de la frame) */
void G_NITMOD_ForceWarModeRefresh(void) {
    if(weaponCvarsRegistered) trap_Cvar_Update(&trackedWeaponCvars[0]);
}
