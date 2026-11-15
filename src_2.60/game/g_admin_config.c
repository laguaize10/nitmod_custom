/* Reconstruit depuis G_shrubbot_readconfig_int (@001cf7e0), _string (@001cf620), _string_nico (@001cf720),
   G_shrubbot_writeconfig_int (@001cf590) et _string (@001cf500), nitmod 2.3.5 x86_64. */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"


char *COM_ParseExt_nico(char **data_p, qboolean allowLineBreaks);
int   COM_GetCurrentParseLine(void);

/* formats à vérifier dans le binaire : DAT_003248f1, DAT_0033fa32 */
#define INT_FMT   "%d"
#define TOKEN_SEP " "

/* ---- lecture des fichiers .db : "clé = valeur" ---- */
static void WarnMissingEquals(const char *tok)
{
    G_Printf("^3readconfig: ^9warning missing ^g= ^9before \"^g%s\" ^9on line ^g%d\n", tok, COM_GetCurrentParseLine());
}

void G_shrubbot_readconfig_int(char **cnf, int *out)
{
    char *t = COM_ParseExt(cnf, 0);

    if (t[0] == '=' && t[1] == '\0') t = COM_ParseExt(cnf, 0);
    else WarnMissingEquals(t);
    *out = (int)strtol(t, NULL, 10);
}

/* lit le reste de la ligne : mots séparés par une espace, dans la limite de size */
static void JoinTokens(char **cnf, char *s, int size, char *(*next)(char **, qboolean), char *first)
{
    char *t = first;
    size_t n;

    s[0] = '\0';
    while (t[0]) {
        if (s[0] == '\0' ? (strlen(t) <= (size_t)size) : (strlen(t) + strlen(s) < (size_t)size)) {
            Q_strcat(s, size, t);
            Q_strcat(s, size, TOKEN_SEP);
        }
        t = next(cnf, 0);
    }
    n = strlen(s);
    if (n && s[n - 1] == ' ') s[n - 1] = '\0';
}

void G_shrubbot_readconfig_string(char **cnf, char *s, int size)
{
    char *t = COM_ParseExt(cnf, 0);

    if (t[0] == '=' && t[1] == '\0') t = COM_ParseExt(cnf, 0);
    else WarnMissingEquals(t);
    JoinTokens(cnf, s, size, COM_ParseExt, t);
}

/* variante sans "=" (analyseur COM_ParseExt_nico) */
void G_shrubbot_readconfig_string_nico(char **cnf, char *s, int size)
{
    JoinTokens(cnf, s, size, COM_ParseExt_nico, COM_ParseExt_nico(cnf, 0));
}

/* ---- écriture : une ligne par valeur ---- */
void G_shrubbot_writeconfig_int(int value, fileHandle_t f)
{
    char buf[0x20];

    Com_sprintf(buf, sizeof(buf), INT_FMT, value);
    if (buf[0]) trap_FS_Write(buf, (int)strlen(buf), f);
    trap_FS_Write("\n", 1, f);
}

void G_shrubbot_writeconfig_string(char *s, fileHandle_t f)
{
    char buf[0x400];

    if (s[0]) {
        Q_strncpyz(buf, s, sizeof(buf));
        trap_FS_Write(buf, (int)strlen(buf), f);
    }
    trap_FS_Write("\n", 1, f);
}
