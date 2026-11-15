/* Commande d'admin : G_shrubbot_help (@001dcbb0), nitmod 2.3.5 x86_64.
   Signature : (ent, skiparg) ; ent == NULL pour la console.
   !help : liste, par lignes de 6 colonnes de 12 caractères, les commandes que l'appelant peut utiliser (table de commandes
   puis commandes personnalisées) ; !help [commande] : fonction et syntaxe de la commande. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"
#include "g_admin_custom.h"
#include "g_admin_extra.h"

extern void *CustomCommands[];                     /* g_admin_check.c, customCommand_t*, terminé par NULL */
#define CC(i) ((customCommand_t *)CustomCommands[i])
extern char bigTextBuffer[];                       /* 100000 octets, g_admin_globals.c */

int  nitrox_CheckCommandPermission(gentity_t *ent, int cmdIdx);   /* g_admin_check.c */
adminUser_t *GetUserPointer(gentity_t *ent);                      /* g_admin_check.c */
void nitrox_bigBufferPrint(gentity_t *ent);                       /* g_admin_print.c */
void G_shrubbot_buffer_print(gentity_t *ent, const char *msg);    /* g_admin_print.c (même logique que BufAppend du brouillon) */
void G_shrubbot_buffer_end(gentity_t *ent);                       /* g_admin_print.c */
void G_shrubbot_print(gentity_t *ent, const char *msg);           /* g_admin_print.c */

#define BufAppend G_shrubbot_buffer_print

/* envoie le tampon : console directement, joueur par G_shrubbot_print (ou par blocs si plus de 0x3e8 caractères) */
static void FinishPrint(gentity_t *ent)
{
    if (!ent)                               G_shrubbot_print(NULL, bigTextBuffer);
    else if (strlen(bigTextBuffer) < 0x3e9) G_shrubbot_print(ent, bigTextBuffer);
    else                                    nitrox_bigBufferPrint(ent);
}

static void Row(char *line, size_t size, const char *word)       /* "%s%-12s" */
{
    char t[40];
    snprintf(t, sizeof t, "%-14s", word);
    strncat(line, t, size - strlen(line) - 1);
}

/* une commande personnalisée est utilisable si le niveau de l'appelant figure dans sa liste de niveaux (terminée par -1) ;
   la console y a toujours droit ; système d'admin inactif : niveau 0 */
static int CustomAllowed(gentity_t *ent, customCommand_t *cmd)
{
    int level = 0, i, j;
    if (!ent) return 1;
    if (adminSystemEnabled && ent->nitmodAdminUser != NULL) level = GetUserPointer(ent)->level->level;
    for (i = 0; CustomCommands[i]; i++) {                         /* l'original parcourt aussi les homonymes */
        customCommand_t *c = CC(i);
        if (Q_stricmp(cmd->name, c->name) != 0) continue;
        if (c->levels[0] == -1) continue;
        if (c->levels[0] == level) return 1;
        for (j = 1; c->levels[j] != -1; j++)
            if (c->levels[j] == level) return 1;
    }
    return 0;
}

/* ---- !help : affichage par categories colorees ---- */
typedef struct { const char *title; const char *color; const char *names; } helpCat_t;
static const helpCat_t helpCats[] = {
    {"INFO",             "^5", " help about time uptime stats news seen userinfo userlist listplayers finger records admintest "},
    {"SANCTIONS",        "^1", " kick warn ban banguid unban showbans mute unmute "},
    {"ADMIN & LEVELS",   "^3", " readconfig setlevel levlist levinfo levedit levadd levdelete useredit userdelete delrecords dbsave "},
    {"MAP & MATCH",      "^2", " map maplist nextmap restart reset shuffle swap swap_restart pause unpause passvote cancelvote lock unlock put spec spec999 rename "},
    {"PLAYER ACTIONS",   "^6", " slap burn splat splata nade pip pop fling throw launch disorient orient poison freeze unfreeze blind unblind glow crazygravity gibme pants "},
    {"XP & ITEMS",       "^8", " resetxp resetmyxp revive ammopack medpack give disguise panzerwar sniperwar "},
    {"BOTS",             "^4", " maxbots minbots botwar botsveryeasy botseasy botsmed botshard botsultra axisflags alliesflags axisflagsoff alliesflagsoff "},
    {"VPN & ANTI-CHEAT", "^1", " vpn whitelist blacklist nguidlist vpn-check ss "}
};
#define HELP_NCATS ((int)(sizeof helpCats / sizeof helpCats[0]))
#define HELP_OTHER  HELP_NCATS          /* commande connue de personne */
#define HELP_CUSTOM (HELP_NCATS + 1)    /* commande personnalisee (CustomCommands) */
#define HELP_MAXCMD 512
#define HELP_COLS   4                   /* colonnes du tableau (4 -> 69 caracteres de large) */
#define HELP_CELLW  14                  /* largeur utile d'une case ("alliesflagsoff" = 14) */

static int HelpCatOf(const char *name)
{
    char key[48];
    int i, n = 0;
    key[n++] = ' ';
    for (i = 0; name[i] && n < (int)sizeof key - 2; i++)
        key[n++] = (name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i];
    key[n++] = ' ';
    key[n] = '\0';
    for (i = 0; i < HELP_NCATS; i++)
        if (strstr(helpCats[i].names, key)) return i;
    return -1;
}

static void HelpAdd(char names[][32], int *cats, int *n, const char *name, int custom)
{
    int i, c;
    if (*n >= HELP_MAXCMD || !name || !name[0]) return;
    for (i = 0; i < *n; i++)
        if (Q_stricmp(names[i], name) == 0) return;       /* pas de doublon */
    snprintf(names[*n], 32, "%s", name);
    c = HelpCatOf(name);
    if (c < 0) c = custom ? HELP_CUSTOM : HELP_OTHER;
    cats[*n] = c;
    (*n)++;
}


int G_shrubbot_help(gentity_t *ent, int skiparg)
{
    char name[24], line[4096];
    int i, count = 0, cmds = 0;

    bigTextBuffer[0] = '\0';
    if (skiparg + 1 < Q_SayArgc()) {
        Q_SayArgv(skiparg + 1, name, 0x14);
        for (i = 0; g_shrubbot_cmds[i].keyword[0]; i++) {
            shrubbotCmd_t *t = &g_shrubbot_cmds[i];
            if (Q_stricmp(name, t->keyword) != 0) continue;
            if (!nitrox_CheckCommandPermission(ent, t->idx)) {
                /* le message est ajouté au tampon mais jamais envoyé : comportement de l'original (selon le brouillon) */
                BufAppend(ent, va("^1help error: ^9You dont have the permission to use '^g%s^9'\n", t->keyword));
                return 0;
            }
            BufAppend(ent, va("^xhelp: ^9help for '^g%s^9':\n", t->keyword));
            BufAppend(ent, va("^xFunction: ^9%s\n", t->desc));
            BufAppend(ent, va("^xSyntax: ^g!%s %s\n", t->keyword, t->syntax));
            FinishPrint(ent);
            return 1;
        }
        for (i = 0; CustomCommands[i]; i++) {
            customCommand_t *cc = CC(i);
            if (Q_stricmp(name, cc->name) != 0) continue;
            if (!CustomAllowed(ent, cc)) {
                BufAppend(ent, va("^1help error: ^9you have no permission to use '^g%s^9'\n", cc->name));
                G_shrubbot_buffer_end(ent);
                return 0;
            }
            BufAppend(ent, va("^xhelp: ^9help for '^g%s^9':\n", cc->name));
            BufAppend(ent, va("^xDescription: ^9%s\n", cc->desc));
            BufAppend(ent, va("^xSyntax: ^g!%s\n", cc->name));
            G_shrubbot_buffer_end(ent);
            return 1;
        }
        for (i = 0; i < G_extra_count(); i++) {
            if (Q_stricmp(name, G_extra_name(i)) != 0) continue;
            if (!G_extra_allowed(ent, G_extra_name(i))) {
                BufAppend(ent, va("^1help error: ^9you have no permission to use '^g%s^9'\n", G_extra_name(i)));
                G_shrubbot_buffer_end(ent);
                return 0;
            }
            BufAppend(ent, va("^xhelp: ^9help for '^g%s^9':\n", G_extra_name(i)));
            BufAppend(ent, va("^xFunction: ^9%s\n", G_extra_desc(i)));
            BufAppend(ent, va("^xSyntax: ^g!%s %s\n", G_extra_name(i), G_extra_syntax(i)));
            FinishPrint(ent);
            return 1;
        }
        BufAppend(ent, va("^1help error: ^9no help found for '^g%s^9'^7\n", name));
        FinishPrint(ent);
        return 0;
    }

    /* liste : tableau par categories (HELP_COLS colonnes de HELP_CELLW caracteres), trie alphabetiquement */
    {
        static char names[HELP_MAXCMD][32];
        static int  cats[HELP_MAXCMD], order[HELP_MAXCMD];
        char border[HELP_COLS * (HELP_CELLW + 3) + 8];
        char cell[HELP_CELLW + 1], vis[64];
        int n = 0, c, j, k, num, p = 0;

        for (i = 0; g_shrubbot_cmds[i].keyword[0]; i++)
            if (nitrox_CheckCommandPermission(ent, g_shrubbot_cmds[i].idx))
                HelpAdd(names, cats, &n, g_shrubbot_cmds[i].keyword, 0);
        if (CustomCommands[0] && CC(0)->name[0])
            for (i = 0; CustomCommands[i]; i++)
                if (CustomAllowed(ent, CC(i)))
                    HelpAdd(names, cats, &n, CC(i)->name, 1);
        for (i = 0; i < G_extra_count(); i++)
            if (G_extra_allowed(ent, G_extra_name(i)))
                HelpAdd(names, cats, &n, G_extra_name(i), 0);

        for (i = 0; i < n; i++) {                           /* tri par insertion, alphabetique */
            for (j = i; j > 0 && Q_stricmp(names[order[j - 1]], names[i]) > 0; j--)
                order[j] = order[j - 1];
            order[j] = i;
        }
        cmds = n;

        /* ligne de separation : +--------------+--------------+ ... */
        border[p++] = '^'; border[p++] = '9'; border[p++] = '+';
        for (j = 0; j < HELP_COLS; j++) {
            for (k = 0; k < HELP_CELLW + 2; k++) border[p++] = '-';
            border[p++] = '+';
        }
        border[p++] = '\n'; border[p] = '\0';

        BufAppend(ent, "\n");
        BufAppend(ent, border);
        for (c = 0; c < HELP_NCATS + 2; c++) {
            const char *title = c < HELP_NCATS ? helpCats[c].title : (c == HELP_OTHER ? "OTHER" : "CUSTOM");
            const char *color = c < HELP_NCATS ? helpCats[c].color : (c == HELP_OTHER ? "^9" : "^7");
            num = 0;
            for (k = 0; k < n; k++) if (cats[order[k]] == c) num++;
            if (!num) continue;

            /* ligne de titre : une seule case sur toute la largeur du tableau */
            snprintf(vis, sizeof vis, "%s (%d)", title, num);
            snprintf(line, sizeof line, "^9| %s%-*s^9|\n", color, HELP_COLS * (HELP_CELLW + 3) - 2, vis);
            BufAppend(ent, line);
            BufAppend(ent, border);

            /* cases : | nom | nom | nom | nom | */
            line[0] = '\0';
            count = 0;
            for (k = 0; k < n; k++) {
                if (cats[order[k]] != c) continue;
                if (count == 0) snprintf(line, sizeof line, "^9|");
                snprintf(cell, sizeof cell, "%-*.*s", HELP_CELLW, HELP_CELLW, names[order[k]]);
                strncat(line, " ^7", sizeof line - strlen(line) - 1);
                Row(line, sizeof line, cell);
                strncat(line, " ^9|", sizeof line - strlen(line) - 1);
                if (++count == HELP_COLS) {
                    strncat(line, "\n", sizeof line - strlen(line) - 1);
                    BufAppend(ent, line);
                    line[0] = '\0';
                    count = 0;
                }
            }
            if (count) {                                    /* complete la derniere ligne avec des cases vides */
                while (count < HELP_COLS) {
                    memset(cell, ' ', HELP_CELLW);
                    cell[HELP_CELLW] = '\0';
                    strncat(line, " ^7", sizeof line - strlen(line) - 1);
                    Row(line, sizeof line, cell);
                    strncat(line, " ^9|", sizeof line - strlen(line) - 1);
                    count++;
                }
                strncat(line, "\n", sizeof line - strlen(line) - 1);
                BufAppend(ent, line);
            }
            BufAppend(ent, border);
        }
    }
    BufAppend(ent, va("^g%i ^9Commands available\n", cmds));
    BufAppend(ent, "^9Type !help [command] for help with a specific command.^7\n");
    FinishPrint(ent);
    return 1;
}
