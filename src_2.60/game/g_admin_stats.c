/* G_shrubbot_stats (@001d9c20), nitmod 2.3.5 x86_64. Pas de brouillon : ecrit depuis le decompile Ghidra (logique verifiee,
   constantes lues dans le binaire : 100.0, 40.0f, 30.0f, 999.9, 12.5f, 7.5f).
   Deduit : level.maxclients = DAT_00dfc7e8 ; pers.connected = client+0x5b0 (== 2) ; aWeaponStats[WS_MP40/WS_THOMPSON] = +0xcf0/+0xd04
   (somme des deux armes, ordre sans importance ; paire confirmee par le texte "Thompson and MP40"). Les offsets de sess divergent
   de l'original au-dela de playerType : seuls connected/netname sont verifies par _Static_assert.
   Ecart volontaire : G_Printf("%s", ...) en console (l'original passe le texte comme format). Signature reelle (ent) seul. */
#include <stddef.h>
#include <string.h>
#include "g_local.h"
extern char bigTextBuffer[];      /* g_admin_globals.c */

void nitrox_bigBufferPrint(gentity_t *ent);

_Static_assert(CON_CONNECTED == 2, "CON_CONNECTED != 2");
#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(gclient_t, pers.connected) == 0x5b0, "pers.connected != +0x5b0");
_Static_assert(offsetof(gclient_t, pers.netname) == 0x5fc, "pers.netname != +0x5fc");
#endif

/* console : texte sans couleurs, tampon vide des qu'une ligne ferait depasser 0xef caracteres ; joueur : ajout brut */
static void BufAppend(gentity_t *ent, const char *msg)
{
    char in[1024], tmp[1024];
    if (ent) { Q_strcat(bigTextBuffer, 100000, msg); return; }
    Q_strncpyz(in, msg, sizeof(in));
    DecolorString(in, tmp);
    if (strlen(tmp) + strlen(bigTextBuffer) > 0xef) {
        G_shrubbot_print(NULL, bigTextBuffer);
        bigTextBuffer[0] = '\0';
    }
    Q_strcat(bigTextBuffer, 100000, tmp);
}

int G_shrubbot_stats(gentity_t *ent, int skiparg)
{
    char in[128], plain[128], fmt[16], hdrfmt[0x400], padded[0x24], tmp[1032];
    int i, w = 4;
    (void)skiparg;

    bigTextBuffer[0] = '\0';
    BufAppend(ent, "^xstats: ^9Showing ^gThompson^9 and ^gMP40 ^9stats of all connected players\n");

    for (i = 0; i < level.maxclients; i++) {                 /* largeur de la colonne des noms */
        gclient_t *c = &level.clients[i];
        int len;
        if (c->pers.connected != CON_CONNECTED) continue;
        Q_strncpyz(in, c->pers.netname, sizeof(in));
        DecolorString(in, plain);
        len = (int)strlen(plain);
        if (len > w) w = len;
    }
    Com_sprintf(hdrfmt, sizeof(hdrfmt), "^x%%%is SHOTS  HITS   ACC  HEAD    HR\n", w);
    BufAppend(ent, va(hdrfmt, "^gNAME"));

    for (i = 0; i < level.maxclients; i++) {
        gclient_t *c = &level.clients[i];
        int shots, hits, heads, accValid, hrValid, accC, hrC;
        float acc, hr;
        double accShow, hrShow;

        if (c->pers.connected != CON_CONNECTED) continue;
        shots = (int)(c->sess.aWeaponStats[WS_MP40].atts + c->sess.aWeaponStats[WS_THOMPSON].atts);
        heads = (int)(c->sess.aWeaponStats[WS_MP40].headshots + c->sess.aWeaponStats[WS_THOMPSON].headshots);
        hits  = (int)(c->sess.aWeaponStats[WS_MP40].hits + c->sess.aWeaponStats[WS_THOMPSON].hits);
        accValid = !(hits < 0 || shots < 1);
        hrValid  = !(heads < 0 || hits < 1);
        acc = accValid ? (float)(((double)hits * 100.0) / (double)shots) : 0.0f;
        hr  = hrValid  ? (float)(((double)heads * 100.0) / (double)hits) : 0.0f;
        accShow = ((double)acc > 999.9) ? (double)999.9f : (double)acc;
        hrShow  = ((double)hr  > 999.9) ? (double)999.9f : (double)hr;
        accC = (acc < 40.0f) ? ((acc < 30.0f) ? '2' : '3') : '1';
        hrC  = (hr >= 12.5f) ? '1' : ((hr < 7.5f) ? '2' : '3');

        Q_strncpyz(in, c->pers.netname, sizeof(in));
        DecolorString(in, plain);
        Com_sprintf(fmt, 5, "%%%is", (w - (int)strlen(plain)) + (int)strlen(c->pers.netname));
        Com_sprintf(padded, sizeof(padded), fmt, c->pers.netname);
        BufAppend(ent, va("^7%s ^2%5i %5i ^%c%5.1f ^2%5i ^%c%5.1f\n", padded, shots, hits, accC, accShow, heads, hrC, hrShow));
    }

    if (!ent) {
        DecolorString(bigTextBuffer, tmp);
        G_Printf("%s", tmp);
    } else if (strlen(bigTextBuffer) < 0x3e9) {
        trap_SendServerCommand((int)(ent - g_entities), va("print \"%s\"", bigTextBuffer));
    } else {
        nitrox_bigBufferPrint(ent);
    }
    return 1;
}
