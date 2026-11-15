#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
/* Reconstruit depuis nitrox_LoadDBFile_commands (nitmod 2.3.5 x86_64) */
#define CMD_SEPARATOR       "**********"
#define MAX_CUSTOM_COMMANDS 127   /* 0x7f : le tableau du projet a 128 cases, NULL final compris */


extern void *CustomCommands[0x80];   /* defini dans g_admin_check.c */
void G_shrubbot_readconfig_string(char **cnf, char *s, int size);

static void WriteStr(fileHandle_t f, const char *s) {
    trap_FS_Write(s, strlen(s), f);
}

int nitrox_LoadDBFile_commands(void)
{
    fileHandle_t f;
    char *buf, *cnf, *t;
    customCommand_t *c = NULL;
    int len, count = 0, i;

    len = trap_FS_FOpenFile("commands.db", &f, FS_READ);
    if (len < 0) {
        G_LogPrintf("! [Admin::LoadCommands] WARNING: Couldn't open 'commands.db' file, creating default one...\n");
        if (trap_FS_FOpenFile("commands.db", &f, FS_WRITE) < 0) {
            G_LogPrintf("! [Admin::LoadCommands] ERROR: Can not create default 'commands.db' file\n");
            return 0;
        }
        WriteStr(f, "**********\n\n");
        WriteStr(f, "name = minbots\n");
        WriteStr(f, "exec = bot minbots [1]\n");
        WriteStr(f, "desc = Sets the minimum number of bots on the server\n");
        WriteStr(f, "levels = 1 2\n\n");
        WriteStr(f, "**********\n\n");
        WriteStr(f, "name = maxbots\n");
        WriteStr(f, "exec = bot maxbots [1]\n");
        WriteStr(f, "desc = Sets the maximum number of bots on the server\n");
        WriteStr(f, "levels = 1 2\n\n");
        trap_FS_FCloseFile(f);
        G_LogPrintf("| [Admin::LoadCommands] Default 'commands.db' file created\n");
        len = trap_FS_FOpenFile("commands.db", &f, FS_READ);
        if (len < 0) return 0;               /* ajout : l'original ne teste pas */
    }

    for (i = 0; CustomCommands[i]; i++) {    /* libère l'ancienne liste */
        free(CustomCommands[i]);
        CustomCommands[i] = NULL;
    }

    buf = malloc(len + 1);
    trap_FS_Read(buf, len, f);
    buf[len] = '\0';
    cnf = buf;

    t = COM_Parse(&cnf);
    while (*t) {
        if (!strcmp(t, CMD_SEPARATOR)) {
            if (c) {                         /* ferme la commande précédente */
                if (count >= MAX_CUSTOM_COMMANDS) {
                    G_Error("! [Admin::LoadCommands] ERROR: MAX_COMMANDS EXCEEDED");
                    return 0;
                }
                CustomCommands[count++] = c;
            }
            if (count >= MAX_CUSTOM_COMMANDS) {
                G_Error("| [Admin::LoadCommands] ERRROR: MAX_COMMANDS EXCEEDED");
                return 0;
            }
            c = malloc(sizeof(customCommand_t));
            c->name[0] = c->exec[0] = c->desc[0] = '\0';
            for (i = 0; i < 65; i++) c->levels[i] = -1;
        }
        else if (c) {
            if (!Q_stricmp(t, "command") || !Q_stricmp(t, "name")) {
                if (!Q_stricmp(t, "command"))
                    G_LogPrintf("! [Admin::LoadCommands] 'command' is deprecated (line %d), use 'name' instead.\n",
                                COM_GetCurrentParseLine());
                G_shrubbot_readconfig_string(&cnf, c->name, sizeof(c->name));
            }
            else if (!strcmp(t, "exec")) {
                G_shrubbot_readconfig_string(&cnf, c->exec, sizeof(c->exec));
            }
            else if (!strcmp(t, "desc")) {
                G_shrubbot_readconfig_string(&cnf, c->desc, sizeof(c->desc));
            }
            else if (!strcmp(t, "levels")) {
                char lv[1024], *p = lv, *sp;
                int n = 0;
                G_shrubbot_readconfig_string(&cnf, lv, sizeof(lv));
                while (*p && n < 64) {       /* ajout : l'original n'a pas de limite */
                    c->levels[n++] = (int)strtol(p, NULL, 10);
                    sp = strchr(p, ' ');
                    if (!sp) break;
                    p = sp + 1;
                }
                c->levels[64] = -1;
            }
            else {
                G_LogPrintf("! [Admin::LoadCommands] Parse error near '%s' (line %d)\n",
                            t, COM_GetCurrentParseLine());
            }
        }
        t = COM_Parse(&cnf);
    }

    if (c) {                                 /* dernière commande */
        if (count < MAX_CUSTOM_COMMANDS) CustomCommands[count++] = c;
        else free(c);
    }

    free(buf);
    trap_FS_FCloseFile(f);
    return count;
}
