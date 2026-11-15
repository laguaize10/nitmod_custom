/* Reconstruit depuis G_shrubbot_cmd_check (@001d10f0), nitmod 2.3.5 x86_64.
   Ecarts 1 et 2 du brouillon corriges (verifie Ghidra). Ecart 3 (refus d'un builtin a nom exact) : NON corrige. */
#include <string.h>
#include <stdio.h>
#include "g_admin_sdk.h"
#include "g_nitmod_legacy_cvars.h"
#include "g_admin_extra.h"

extern int       adminSystemEnabled;
extern void     *CustomCommands[];
extern void G_NITMOD_ExpandCommandShortcuts(gentity_t *ent, const char *input, char *output, int outputSize);

int   _shrubbot_command_permission(gentity_t *ent, const char *name);
void  _shrubbot_log(gentity_t *ent, const char *what, int logArg);


typedef struct { char name[64]; char exec[1024]; } customCmdView_t;
#define CUSTOM(i) ((customCmdView_t *)CustomCommands[i])

/* DEDUIT : remplace toutes les occurrences, insensible a la casse, resultat 0x3ff car. max, tampon statique 0x400 */
char *Q_StrReplace(const char *str, const char *find, const char *replace)
{
    static char out[0x400];
    char tmp[0x400];
    int flen = (int)strlen(find), rlen = (int)strlen(replace), n = 0;

    if (flen == 0) { Q_strncpyz(out, str, sizeof(out)); return out; }
    while (*str && n < 0x3ff) {
        if (!Q_stricmpn(str, find, flen)) {
            int k;
            for (k = 0; k < rlen && n < 0x3ff; k++) tmp[n++] = replace[k];
            str += flen;
        } else {
            tmp[n++] = *str++;
        }
    }
    tmp[n] = '\0';
    memcpy(out, tmp, n + 1);
    return out;
}

/* DEDUIT : retire toutes les occurrences de word dans s, en place (l'original n'est appele qu'avec ";") */
/* Nit_RemoveWordInString @00142340 (vérifié Ghidra) : les caractères de word sont comptés dans l'ordre, sans remise
   à zéro sur un caractère différent ; au compteur == strlen(word), les n caractères qui précèdent la position
   courante sont supprimés, puis la lecture reprend à cette position (le caractère suivant est donc sauté). */
int Nit_RemoveWordInString(char *s, const char *word)
{
    int wlen, i, n;
    char c;

    if (!s) return 0;
    wlen = (int)strlen(word);
    c = *s;
    for (;;) {
        i = 0;
        n = 0;
        for (;;) {
            if (c == '\0') return 1;
            s++;
            if (c == word[i]) { n++; i++; }
            if (n == wlen) break;
            c = *s;
        }
        memmove(s - n, s, strlen(s) + 1);
        c = *s;
    }
}

/* ECART CONNU : le projet filtre ; \n \r " \ dans les valeurs, l'original ne filtre rien. Tampon statique 150 comme l'original. */
static char *G_Shortcuts(gentity_t *ent, const char *text)
{
    static char buf[150];
    G_NITMOD_ExpandCommandShortcuts(ent, text, buf, sizeof(buf));
    return buf;
}

static int IsPrefix(const char *name, const char *needle)
{
    const char *p = strstr(name, needle);
    return p && !Q_stricmp(p, name);
}

static void Denied(gentity_t *ent, const char *name, int logMode)
{
    G_shrubbot_print(ent, va("^x%s: ^1Permission denied\n", name));
    _shrubbot_log(ent, "attempted", logMode);
}

static int RunBuiltin(gentity_t *ent, int i, int skiparg, int logMode, const char *needle)
{
    if (!nitrox_CheckCommandPermission(ent, g_shrubbot_cmds[i].idx)) {
        Denied(ent, g_shrubbot_cmds[i].keyword, logMode);
        return 0;
    }
    g_shrubbot_cmds[i].handler(ent, skiparg);
    _shrubbot_log(ent, needle, skiparg);
    return 1;
}

static int RunExtra(gentity_t *ent, int i, int skiparg, int logMode, const char *needle)
{
    if (!G_extra_allowed(ent, G_extra_name(i))) {
        Denied(ent, G_extra_name(i), logMode);
        return 0;
    }
    G_extra_run(ent, G_extra_name(i), skiparg);
    _shrubbot_log(ent, needle, skiparg);
    return 1;
}

static int RunCustom(gentity_t *ent, int i, int skiparg, int logMode, const char *needle, int exact)
{
    customCmdView_t *c = CUSTOM(i);
    char arg[0x24];
    char *exec;
    int n;

    if (!_shrubbot_command_permission(ent, c->name)) {
        Denied(ent, c->name, logMode);
        return 0;
    }
    exec = G_NITMOD_LegacyCvarInteger("g_shortcuts", 1) ? G_Shortcuts(ent, c->exec) : c->exec;

    if (!exact && ent && ent->client)   /* prefixe seulement : [i] */
        exec = Q_StrReplace(exec, "[i]", va("%i", ent->client->ps.clientNum));
    for (n = 1; n < 10; n++) {
        Q_SayArgv(n + skiparg, arg, sizeof(arg));
        if (!exact && strchr(arg, ';'))  /* prefixe seulement : retrait de ';' uniquement */
            Nit_RemoveWordInString(arg, ";");
        exec = Q_StrReplace(exec, va("[%i]", n), arg);
    }
    trap_SendConsoleCommand(2, exec);
    _shrubbot_log(ent, needle, skiparg);
    return 1;
}

int G_shrubbot_cmd_check(gentity_t *ent)
{
    char cmd[32];
    char *needle;
    int skiparg, logMode, i;
    int exactBuiltin = -1, exactCustom = -1;
    int nBuiltin = 0, builtinIdx = 0, nCustom = 0, customIdx = 0;
    int exactExtra = -1, nExtra = 0, extraIdx = 0;

    if (!adminSystemEnabled) return 0;

    cmd[0] = '\0';
    Q_SayArgv(0, cmd, 0x11);
    if (!Q_stricmp(cmd, "say") ||
        (nitrox_CheckPermission(ent, 8) &&
         (!Q_stricmp(cmd, "say_team") || !Q_stricmp(cmd, "say_buddy")))) {
        Q_SayArgv(1, cmd, 0x11);
        logMode = 0;
        skiparg = 1;
    } else {
        logMode = -1;
        skiparg = 0;
    }

    if (cmd[0] == '\0') return 0;
    if (cmd[0] == '!') {
        needle = Q_strlwr(cmd + 1);
    } else {
        if (ent) return 0;
        needle = Q_strlwr(cmd);
    }

    for (i = 0; g_shrubbot_cmds[i].keyword[0]; i++) {
        if (!Q_stricmp(g_shrubbot_cmds[i].keyword, needle)) { exactBuiltin = i; break; }
        if (IsPrefix(g_shrubbot_cmds[i].keyword, needle)) { nBuiltin++; builtinIdx = i; }
    }
    for (i = 0; CustomCommands[i]; i++) {
        if (!Q_stricmp(CUSTOM(i)->name, needle)) { exactCustom = i; break; }
        if (exactBuiltin < 0 && IsPrefix(CUSTOM(i)->name, needle)) { nCustom++; customIdx = i; }
    }

    for (i = 0; i < G_extra_count(); i++) {
        if (!Q_stricmp(G_extra_name(i), needle)) { exactExtra = i; break; }
        if (exactBuiltin < 0 && IsPrefix(G_extra_name(i), needle)) { nExtra++; extraIdx = i; }
    }

    if (exactCustom >= 0)                return RunCustom(ent, exactCustom, skiparg, logMode, needle, 1);
    if (exactBuiltin >= 0)               return RunBuiltin(ent, exactBuiltin, skiparg, logMode, needle);
    if (exactExtra >= 0)                 return RunExtra(ent, exactExtra, skiparg, logMode, needle);
    if (nCustom == 0 && nExtra == 0 && nBuiltin == 1)   return RunBuiltin(ent, builtinIdx, skiparg, logMode, needle);
    if (nBuiltin == 0 && nCustom == 0 && nExtra == 1) return RunExtra(ent, extraIdx, skiparg, logMode, needle);
    if (nBuiltin == 0 && nCustom == 1 && nExtra == 0)   return RunCustom(ent, customIdx, skiparg, logMode, needle, 0);
    return 0;
}
