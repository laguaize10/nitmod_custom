/* Reconstruit depuis nitrox_LevelExists (@002e3c00), nitrox_LevelPointer (@002e3c40),
   nitrox_CreateLevelZero (@0021cb30) et nitrox_SaveDBFile_levels (@0021c9b0), nitmod 2.3.5 x86_64. */
#include <string.h>
#include "g_admin_sdk.h"

adminLevel_t *AllocLevel(void);
void nitrox_SetLevelPermissions(void *level);
void nitrox_SetLevelCommandPermissions(void *level);
void G_shrubbot_writeconfig_int(int v, fileHandle_t f);
void G_shrubbot_writeconfig_string(char *s, fileHandle_t f);
void G_shrubbot_readconfig_int(char **cnf, int *v);
void G_shrubbot_readconfig_string(char **cnf, char *s, int size);


extern adminLevel_t *Levels[];        /* tableau de pointeurs terminé par NULL */
extern adminUser_t  *Users[];         /* tableau de pointeurs terminé par NULL */

int nitrox_LevelExists(int n)
{
    int i;
    for (i = 0; Levels[i]; i++)
        if (Levels[i]->level == n) return 1;
    return 0;
}

/* niveau n ; s'il n'existe pas : le niveau 0 ; s'il n'existe pas non plus : NULL */
adminLevel_t *nitrox_LevelPointer(int n)
{
    int i;
    for (i = 0; Levels[i]; i++)
        if (Levels[i]->level == n) return Levels[i];
    for (i = 0; Levels[i]; i++)
        if (Levels[i]->level == 0) return Levels[i];
    return NULL;
}

/* crée le niveau 0 par défaut (le même code est en ligne dans nitrox_LoadDBFiles) ; ne sauvegarde pas */
void nitrox_CreateLevelZero(void)
{
    int i;
    adminLevel_t *l;

    for (i = 0; Levels[i]; i++) ;                 /* première case libre, sans vérification de limite */
    l = AllocLevel();
    l->level = 0;
    Q_strncpyz(l->cmds, "help listplayers admintest time records gibme about stats spec", sizeof(l->cmds));
    Levels[i] = l;
    nitrox_SetLevelPermissions(l);
    nitrox_SetLevelCommandPermissions(l);
}

static void WriteStr(fileHandle_t f, const char *s) { trap_FS_Write(s, (int)strlen(s), f); }

void nitrox_SaveDBFile_levels(void)
{
    fileHandle_t f;
    int i;

    if (trap_FS_FOpenFile("levels.db", &f, FS_WRITE) < 0) {
        G_LogPrintf("| [Admin::SaveLevels] Couldn't open 'levels.db' file\n");
        return;
    }
    for (i = 0; Levels[i]; i++) {
        adminLevel_t *l = Levels[i];
        if (l->unk_c28 != 0) continue;            /* ces niveaux ne sont pas écrits dans levels.db */

        WriteStr(f, "**********\n\n");
        WriteStr(f, "level = ");   G_shrubbot_writeconfig_int(l->level, f);
        WriteStr(f, "name = ");    G_shrubbot_writeconfig_string(l->name, f);
        WriteStr(f, "flags = ");   G_shrubbot_writeconfig_string(l->cmds, f);
        WriteStr(f, "gtext = ");   G_shrubbot_writeconfig_string(l->gtext, f);
        WriteStr(f, "gsound = ");  G_shrubbot_writeconfig_string(l->gsound, f);
        WriteStr(f, "\n");
    }
    trap_FS_FCloseFile(f);
}

/* ---- chargement de levels.db ---- */
/* Reconstruit depuis nitrox_LoadDBFile_levels (@0021c4c0), nitmod 2.3.5 x86_64. */
#include <stdlib.h>

extern int adminSystemEnabled;

#define LEVEL_SEPARATOR "**********"
#define MAX_LEVELS      64

/* contenu de la levels.db créée par défaut ; les lignes gtext des niveaux 0 et 2 sont lues dans le binaire */
static void WriteDefaultLevels(fileHandle_t f)
{
    WriteStr(f, "**********\n\n");
    WriteStr(f, "level = 0\n");
    WriteStr(f, "name = Guest\n");
    WriteStr(f, "flags =  time listplayers records help gibme admintest news uptime about\n");
    WriteStr(f, "gtext = Welcome to the guest [n]\240!\n");
    WriteStr(f, "gsound = \n\n");
    WriteStr(f, "**********\n\n");
    WriteStr(f, "level = 1\n");
    WriteStr(f, "name = Server Moderator\n");
    WriteStr(f, "flags =  time listplayers records help gibme admintest spec999");
    WriteStr(f, " news pip pop pants uptime about stats put ban banguid\n");
    WriteStr(f, "gtext = Welcome to the administrator [n] !\n");
    WriteStr(f, "gsound = \n\n");
    WriteStr(f, "**********\n\n");
    WriteStr(f, "level = 2\n");
    WriteStr(f, "name = Server Master\n");
    WriteStr(f, "flags =  all\n");
    WriteStr(f, "gtext =  Welcome to the master\240: [n] !\n");
    WriteStr(f, "gsound = \n\n");
}

/* ajout : l'original libère les niveaux au rechargement sans réattacher user->level (pointeurs invalides) ;
   on note le numéro de niveau de chaque utilisateur avant, et on réattache après. */
static int *SaveUserLevels(void)
{
    int n = 0, i;
    int *saved;
    while (Users[n]) n++;
    saved = malloc(sizeof(int) * (n + 1));
    for (i = 0; i < n; i++) saved[i] = Users[i]->level ? Users[i]->level->level : 0;
    return saved;
}

static void RestoreUserLevels(int *saved)
{
    int i;
    for (i = 0; Users[i]; i++) Users[i]->level = nitrox_LevelPointer(saved[i]);
    free(saved);
}

/* renvoie le nombre de niveaux chargés (0 en cas d'erreur) */
int nitrox_LoadDBFile_levels(void)
{
    int *savedLv;
    fileHandle_t f;
    char *buf, *cnf, *t;
    adminLevel_t *cur = NULL;
    int len, count = 0, i;

    len = trap_FS_FOpenFile("levels.db", &f, FS_READ);
    if (len < 0) {
        G_LogPrintf("! [Admin::LoadLevels] WARNING: Couldn't open 'levels.db' file, creating default one...\n");
        if (trap_FS_FOpenFile("levels.db", &f, FS_WRITE) < 0) {
            G_LogPrintf("! [Admin::LoadLevels] ERROR: Can not create default 'levels.db' file\n");
            return 0;
        }
        WriteDefaultLevels(f);
        G_LogPrintf("| [Admin::LoadLevels] Default 'levels.db' file created\n");
        trap_FS_FCloseFile(f);
        len = trap_FS_FOpenFile("levels.db", &f, FS_READ);
        if (len < 0) { adminSystemEnabled = 0; return 0; }
    }

    savedLv = SaveUserLevels();
    for (i = 0; Levels[i]; i++) {                 /* libère les anciens niveaux */
        free(Levels[i]);
        Levels[i] = NULL;
    }

    buf = malloc(len + 1);
    trap_FS_Read(buf, len, f);
    buf[len] = '\0';
    cnf = buf;

    t = COM_Parse(&cnf);
    while (*t) {
        if (!strcmp(t, LEVEL_SEPARATOR)) {
            if (cur) {                            /* ferme le niveau précédent */
                if (count >= MAX_LEVELS) goto tooMany;
                Levels[count++] = cur;
            }
            if (count >= MAX_LEVELS) goto tooMany;
            cur = AllocLevel();
        }
        else if (cur) {                           /* les mots avant le premier séparateur sont ignorés */
            if (!strcmp(t, "level")) {
                G_shrubbot_readconfig_int(&cnf, &cur->level);
            }
            else if (!strcmp(t, "name")) {
                G_shrubbot_readconfig_string(&cnf, cur->name, sizeof(cur->name));
            }
            else if (!strcmp(t, "flags")) {
                G_shrubbot_readconfig_string(&cnf, cur->cmds, sizeof(cur->cmds));
                nitrox_SetLevelPermissions(cur);
                nitrox_SetLevelCommandPermissions(cur);
            }
            else if (!strcmp(t, "gtext")) {
                G_shrubbot_readconfig_string(&cnf, cur->gtext, sizeof(cur->gtext));
            }
            else if (!Q_stricmp(t, "gsound")) {
                G_shrubbot_readconfig_string(&cnf, cur->gsound, sizeof(cur->gsound));
            }
            else {
                G_LogPrintf("! [Admin::LoadLevels] Parse error near '%s' (line %d)\n",
                            t, COM_GetCurrentParseLine());
            }
        }
        t = COM_Parse(&cnf);
    }
    if (cur) Levels[count++] = cur;               /* dernier niveau (sans test de limite dans l'original) */

    RestoreUserLevels(savedLv);
    free(buf);
    trap_FS_FCloseFile(f);
    return count;

tooMany:
    G_Error("! [Admin::LoadLevels] ERROR: MAX_LEVELS EXCEEDED");
    trap_FS_FCloseFile(f);
    return 0;
}
