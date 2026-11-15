#include "g_admin_sdk.h"
#include <stddef.h>
#ifndef qfalse
#define qfalse 0
#endif
/* Reconstruit depuis nitrox_SetAdminPermissions (@002e4000), nitmod 2.3.5 x86_64.
   Table originale : {nom*, token gperf, flag}, 16 entrées de 16 octets. */
#define ADMF_IMMUNITY        0x0001
#define ADMF_NOCENSORFLOOD   0x0002
#define ADMF_SILENTCMDS      0x0004
#define ADMF_SPECCHAT        0x0008
#define ADMF_BALANCEIMMUNITY 0x0010
#define ADMF_NOREASON        0x0020
#define ADMF_NOVOTELIMIT     0x0040
#define ADMF_PERMBAN         0x0080
#define ADMF_TEAMCMDS        0x0100
#define ADMF_INACTIVITY      0x0200
#define ADMF_INCOGNITO       0x0400
#define ADMF_NOVOTE          0x0800
#define ADMF_PMSPEC          0x1000
#define ADMF_ADMINCHAT       0x2000
#define ADMF_NOPM            0x4000
#define ADMF_ALL             0x8000

typedef struct { const char *name; int flag; } adminFlag_t;

static const adminFlag_t adminFlags[] = {
    { "immunity",        ADMF_IMMUNITY },
    { "nocensorflood",   ADMF_NOCENSORFLOOD },
    { "silentcmds",      ADMF_SILENTCMDS },
    { "specchat",        ADMF_SPECCHAT },
    { "balanceimmunity", ADMF_BALANCEIMMUNITY },
    { "noreason",        ADMF_NOREASON },
    { "novotelimit",     ADMF_NOVOTELIMIT },
    { "permban",         ADMF_PERMBAN },
    { "teamcmds",        ADMF_TEAMCMDS },
    { "inactivity",      ADMF_INACTIVITY },
    { "incognito",       ADMF_INCOGNITO },
    { "novote",          ADMF_NOVOTE },
    { "pmspec",          ADMF_PMSPEC },
    { "adminchat",       ADMF_ADMINCHAT },
    { "nopm",            ADMF_NOPM },
    { "all",             ADMF_ALL },
};
#define NUM_ADMIN_FLAGS (int)(sizeof(adminFlags) / sizeof(adminFlags[0]))

/* accès depuis g_admin_levedit.c : AdminPermissions de l'original (16 entrées de 16 octets) */
int AdminFlagCount(void) { return NUM_ADMIN_FLAGS; }
const char *AdminFlagName(int i) { return adminFlags[i].name; }

static int ParseAdminFlags(const char *str)
{
    char *p, *tok;
    int mask = 0, i;

    if (!str || !str[0]) return 0;
    p = (char *)str;
    while ((tok = COM_ParseExt(&p, qfalse)) != NULL && tok[0]) {
        for (i = 0; i < NUM_ADMIN_FLAGS; i++) {
            if (!strcmp(tok, adminFlags[i].name)) { mask |= adminFlags[i].flag; break; }
        }
    }
    return mask;
}

/* Utilisateur : chaîne à user+0x58, masque à user+0x10ec */
void nitrox_SetAdminPermissions(void *user)
{
    if (!user) return;
    *(int *)((char *)user + 0x10ec) = ParseAdminFlags((char *)user + 0x58);
}

/* Niveau : chaîne à level+0x28, masque à level+0xc2c
   (reconstruit depuis nitrox_SetLevelPermissions @002e4230, logique identique) */
void nitrox_SetLevelPermissions(void *level)
{
    if (!level) return;
    *(int *)((char *)level + 0xc2c) = ParseAdminFlags((char *)level + 0x28);
}
