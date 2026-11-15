#ifndef G_ADMIN_BAN_H
#define G_ADMIN_BAN_H
#include <stddef.h>

#define MAX_BANS 0x400
#ifndef NITMOD_TIME_EPOCH
#define NITMOD_TIME_EPOCH 946490400   /* 0x386a4c20 : origine des dates d'expiration */
#endif

/* Ban : malloc(0x4d0) dans AllocBan. Les mutes utilisent le même décalage d'expiration (+0x48c) : même structure probable. */
typedef struct banEntry_s {
    char name[0x24];      /* 0x000 colonne 0 */
    char guid[0x21];      /* 0x024 colonne 1 */
    char ip[0x12];        /* 0x045 colonne 2 */
    char reason[0x400];   /* 0x057 colonne 4 */
    char made[0x32];      /* 0x457 colonne 5 (date de création) */
    int  expires;         /* 0x48c colonne 6 (0 = permanent) */
    char banner[0x24];    /* 0x490 colonne 7 */
    char mac[0x12];       /* 0x4b4 colonne 3 */
    int  pendingAdd;        /* 0x4c8 1 = à insérer dans la base (paramètre d'AllocBan) */
    int  pendingRemove;     /* 0x4cc 1 = à supprimer de la base */
} banEntry_t;

_Static_assert(offsetof(banEntry_t, guid)    == 0x024, "ban.guid");
_Static_assert(offsetof(banEntry_t, ip)      == 0x045, "ban.ip");
_Static_assert(offsetof(banEntry_t, reason)  == 0x057, "ban.reason");
_Static_assert(offsetof(banEntry_t, made)    == 0x457, "ban.made");
_Static_assert(offsetof(banEntry_t, expires) == 0x48c, "ban.expires");
_Static_assert(offsetof(banEntry_t, banner)  == 0x490, "ban.banner");
_Static_assert(offsetof(banEntry_t, mac)     == 0x4b4, "ban.mac");
_Static_assert(offsetof(banEntry_t, pendingAdd) == 0x4c8, "ban.pendingAdd");
_Static_assert(sizeof(banEntry_t)            == 0x4d0, "sizeof ban");
#endif
