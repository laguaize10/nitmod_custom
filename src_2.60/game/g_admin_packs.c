/* G_shrubbot_ammopack (@001cbba0), G_shrubbot_medpack (@001cbaa0), nitmod 2.3.5 x86_64.
   Verifie Ghidra : les deux handlers sont identiques sauf l'appel final.
   - console (ent == NULL) : retour 0, rien d'autre.
   - vecteur : x = ((rand()&0x7fff)/32767.0f - 0.5) * 2 * 100.0f ; y idem ; z = (float)g_throwDistance.
     Constantes lues dans le binaire : 32767.0f (pas 32768), 0.5 (double), 100.0f.
   - origine = ent+0x168 = r.currentOrigin (verifie par _Static_assert ci-dessous).
   Ecart de forme (deduit) : l'original appelle Weapon_xxx_Ext(ent, org, org, vel) ; le projet a
   Weapon_MedicAdmin / Weapon_MagicAmmoAdmin(ent, org, vel) (g_weapon.c), qui utilisent l'origine
   fournie comme depart ET arrivee de la trace, ce qui correspond a org == org2.
   g_throwDistance lu comme g_weapon.c : G_NITMOD_LegacyCvarInteger("g_throwDistance", 75). */
#include <stddef.h>
#include <stdlib.h>
#include "g_local.h"
#include "g_nitmod_legacy_cvars.h"

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(gentity_t, r.currentOrigin) == 0x168, "r.currentOrigin != ent+0x168 de l'original");
#endif

static void ThrowPack(gentity_t *ent, int medic)
{
    vec3_t org, vel;
    float r;

    VectorCopy(ent->r.currentOrigin, org);
    r = (float)(rand() & 0x7fff) / 32767.0f;
    vel[0] = (float)(((double)r - 0.5) * 2.0) * 100.0f;
    r = (float)(rand() & 0x7fff) / 32767.0f;
    vel[1] = (float)(((double)r - 0.5) * 2.0) * 100.0f;
    vel[2] = (float)G_NITMOD_LegacyCvarInteger("g_throwDistance", 75);
    if (medic) Weapon_MedicAdmin(ent, org, vel);
    else       Weapon_MagicAmmoAdmin(ent, org, vel);
}

int G_shrubbot_ammopack(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (!ent) return 0;
    ThrowPack(ent, 0);
    return 1;
}

int G_shrubbot_medpack(gentity_t *ent, int skiparg)
{
    (void)skiparg;
    if (!ent) return 0;
    ThrowPack(ent, 1);
    return 1;
}
