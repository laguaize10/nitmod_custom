#ifndef G_ADMIN_CUSTOM_H
#define G_ADMIN_CUSTOM_H
#include <stddef.h>

/* même disposition que customCommand_t de g_admin_cmds.c (malloc(0x944) dans LoadDBFile_commands) */
typedef struct {
    char name[64];       /* 0x000 */
    char exec[1024];     /* 0x040 */
    char desc[1024];     /* 0x440 */
    int  levels[65];     /* 0x840 niveaux autorisés, terminés par -1 */
} customCommand_t;

_Static_assert(offsetof(customCommand_t, exec)   == 0x040, "exec");
_Static_assert(offsetof(customCommand_t, desc)   == 0x440, "desc");
_Static_assert(offsetof(customCommand_t, levels) == 0x840, "levels");
_Static_assert(sizeof(customCommand_t)           == 0x944, "sizeof");
#endif
