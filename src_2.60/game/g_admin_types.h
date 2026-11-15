#ifndef G_ADMIN_TYPES_H
#define G_ADMIN_TYPES_H
#include <stddef.h>

#ifndef NUM_SHRUBBOT_CMDS
#define NUM_SHRUBBOT_CMDS 78
#endif
#define MAX_USERS 0x10000

/* Entrée de g_shrubbot_cmds (qagame @0x49adc0) : 40 octets, keyword en premier */
typedef struct {
    const char *keyword;
    int         idx;        /* indice de permission (= position dans la table) */
    int       (*handler)(void *ent, int skiparg);
    const char *desc;
    const char *syntax;
} shrubbotCmd_t;
#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(sizeof(shrubbotCmd_t) == 40, "sizeof shrubbotCmd_t");
#endif
extern shrubbotCmd_t g_shrubbot_cmds[];

/* Niveau : malloc(0xd68) dans AllocLevel */
typedef struct adminLevel_s {
    int  level;                          /* 0x000 numéro du niveau */
    char name[0x24];                     /* 0x004 (nom probable, 36 octets, hérité de shrubbot) */
    char cmds[0x400];                    /* 0x028 flags + noms de commandes, séparés par des espaces */
    char gtext[0x400];                    /* 0x428 chaîne, rôle non identifié */
    char gsound[0x400];                    /* 0x828 chaîne, rôle non identifié */
    int  unk_c28;                        /* 0xc28 */
    int  flags;                          /* 0xc2c masque ADMF_* */
    int  cmdPerm[NUM_SHRUBBOT_CMDS];     /* 0xc30 */
} adminLevel_t;

/* Utilisateur : malloc(0x1228) dans AllocUser. colN = indice de colonne dans "SELECT * FROM users" */
typedef struct adminUser_s {
    int   id;                            /* 0x000 colonne 0 (-1 par défaut) */
    char  guid[0x21];                    /* 0x004 colonne 2 */
    char  name[0x24];                    /* 0x025 colonne 1 */
    adminLevel_t *level;                 /* 0x050 colonne 4 -> pointeur vers le niveau */
    char  cmds[0x400];                   /* 0x058 colonne 5 : flags + commandes */
    char  gtext[0x400];                   /* 0x458 colonne 6 */
    char  gsound[0x400];                   /* 0x858 colonne 7 */
    char  mac[0x12];                    /* 0xc58 colonne 8 */
    char  ip[0x12];                    /* 0xc6a colonne 3 */
    int   timestamp;                         /* 0xc7c colonne 10 (entier) */
    char  xp[0x400];                   /* 0xc80 colonne 9 */
    char  login[0x21];                   /* 0x1080 colonne 11 */
    char  password[0x40];                   /* 0x10a1 colonne 12 */
    int   dirty;                  /* 0x10e4 1 = fiche modifiée, à sauvegarder (niveau inconnu au chargement, ou nom/ip/mac changés) */
    int   toDelete;                     /* 0x10e8 1 = à supprimer de la base (fiche invalide) */
    int   flags;                         /* 0x10ec masque ADMF_* */
    int   cmdPerm[NUM_SHRUBBOT_CMDS];    /* 0x10f0 */
} adminUser_t;

_Static_assert(offsetof(adminLevel_t, name)   == 0x004, "level.name");
_Static_assert(offsetof(adminLevel_t, cmds)   == 0x028, "level.cmds");
_Static_assert(offsetof(adminLevel_t, gtext)   == 0x428, "level.gtext");
_Static_assert(offsetof(adminLevel_t, gsound)   == 0x828, "level.gsound");
_Static_assert(offsetof(adminLevel_t, unk_c28)== 0xc28, "level.unk_c28");
_Static_assert(offsetof(adminLevel_t, flags)  == 0xc2c, "level.flags");
_Static_assert(offsetof(adminLevel_t, cmdPerm)== 0xc30, "level.cmdPerm");
_Static_assert(sizeof(adminLevel_t)           == 0xd68, "sizeof level");

_Static_assert(offsetof(adminUser_t, guid)    == 0x004, "user.guid");
_Static_assert(offsetof(adminUser_t, name)    == 0x025, "user.name");
#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFULL
_Static_assert(offsetof(adminUser_t, level)   == 0x050, "user.level");
_Static_assert(offsetof(adminUser_t, cmds)    == 0x058, "user.cmds");
_Static_assert(offsetof(adminUser_t, gtext)    == 0x458, "user.gtext");
_Static_assert(offsetof(adminUser_t, gsound)    == 0x858, "user.gsound");
_Static_assert(offsetof(adminUser_t, mac)    == 0xc58, "user.mac");
_Static_assert(offsetof(adminUser_t, ip)    == 0xc6a, "user.ip");
_Static_assert(offsetof(adminUser_t, timestamp)   == 0xc7c, "user.timestamp");
_Static_assert(offsetof(adminUser_t, xp)    == 0xc80, "user.xp");
_Static_assert(offsetof(adminUser_t, login)   == 0x1080,"user.login");
_Static_assert(offsetof(adminUser_t, password)   == 0x10a1,"user.password");
_Static_assert(offsetof(adminUser_t, dirty)== 0x10e4,"user.dirty");
_Static_assert(offsetof(adminUser_t, toDelete)== 0x10e8,"user.toDelete");
_Static_assert(offsetof(adminUser_t, flags)   == 0x10ec,"user.flags");
_Static_assert(offsetof(adminUser_t, cmdPerm) == 0x10f0,"user.cmdPerm");
_Static_assert(sizeof(adminUser_t)            == 0x1228,"sizeof user");
#endif
#endif
