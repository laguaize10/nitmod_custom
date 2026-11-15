/* Reconstruit depuis G_shrubbot_print (@001d10a0), G_shrubbot_print.part.8 (@001cc190), G_shrubbot_print_chat (@001d0d00),
   G_shrubbot_buffer_begin/print/end (@001dcb20, @001dd500 + part.15 @001cc510, @001dcb30),
   G_shrubbot_level (@001dd670) et G_shrubbot_cleanup (@001dd530), nitmod 2.3.5 x86_64. */
#include <stdlib.h>
#include <string.h>
#include "g_local.h"
#include "g_admin_types.h"
#include "g_admin_ban.h"
#include "g_admin_custom.h"

extern int   adminSystemEnabled;
void  nitrox_bigBufferPrint(gentity_t *ent);                  /* non lu : envoi des gros tampons */
adminUser_t *GetUserPointer(gentity_t *ent);                  /* g_admin_check.c */

#define CLIENTNUM(e)   ((int)((e) - g_entities))
/* format à vérifier dans le binaire : DAT_0034ec58 */
#define CONSOLE_CHAT_FMT "%s\n"

/* DecolorString (g_local.h) prend (char *, char *) : copie du texte avant appel */
static void Decolor(const char *in, char *out)
{
    char tmp[1024];
    Q_strncpyz(tmp, in, sizeof(tmp));
    DecolorString(tmp, out);
}

/* ---- affichage ---- */
static void PrintConsole(const char *msg)
{
    char buf[1024];
    Decolor(msg, buf);
    G_Printf("%s", buf);                    /* l'original passe buf comme format : un '%' dans un nom pouvait planter le serveur */
}

/* console (ent == NULL) : sans couleurs ; joueur : commande "print" */
void G_shrubbot_print(gentity_t *ent, const char *msg)
{
    if (ent) trap_SendServerCommand(CLIENTNUM(ent), va("print \"%s\"", msg));
    else     PrintConsole(msg);
}

/* comme print, mais en lignes de chat ("chat "texte" -2"), une par retour à la ligne */
void G_shrubbot_print_chat(gentity_t *ent, const char *msg)
{
    char buf[1024], *p, *nl;
    int clientNum;

    if (!ent) {
        Decolor(msg, buf);
        G_Printf("%s", va(CONSOLE_CHAT_FMT, buf));
        return;
    }
    Q_strncpyz(buf, msg, sizeof(buf));
    clientNum = CLIENTNUM(ent);
    for (p = buf; *p; p = nl + 1) {
        nl = strchr(p, '\n');
        if (!nl) break;
        *nl = '\0';
        trap_SendServerCommand(clientNum, va("chat \"%s\" -2", p));
    }
    trap_SendServerCommand(clientNum, va("chat \"%s\" -2", p));   /* dernier morceau, même vide */
}

/* ---- tampon de sortie (gros affichages en plusieurs messages) ---- */
extern char bigTextBuffer[100000];   /* défini dans g_admin_globals.c */

void G_shrubbot_buffer_begin(void) { bigTextBuffer[0] = '\0'; }

/* joueur : on accumule ; console : on accumule jusqu'à 239 caractères puis on affiche */
void G_shrubbot_buffer_print(gentity_t *ent, const char *msg)
{
    char tmp[1024];

    if (ent) { Q_strcat(bigTextBuffer, sizeof(bigTextBuffer), msg); return; }
    Decolor(msg, tmp);
    if (strlen(tmp) + strlen(bigTextBuffer) > 0xef) {
        PrintConsole(bigTextBuffer);
        bigTextBuffer[0] = '\0';
    }
    Q_strcat(bigTextBuffer, sizeof(bigTextBuffer), tmp);
}

void G_shrubbot_buffer_end(gentity_t *ent)
{
    if (!ent) { PrintConsole(bigTextBuffer); return; }
    if (strlen(bigTextBuffer) < 0x3e9) trap_SendServerCommand(CLIENTNUM(ent), va("print \"%s\"", bigTextBuffer));
    else                               nitrox_bigBufferPrint(ent);
}

/* ---- niveau et nettoyage ---- */
/* niveau du joueur ; INT_MAX pour la console ; 0 si le système est désactivé ou si le joueur n'a pas de fiche */
int G_shrubbot_level(gentity_t *ent)
{
    adminUser_t *u;

    if (!adminSystemEnabled) return 0;
    if (!ent) return 0x7fffffff;
    if (!ent->client) return 0;
    if (!ent->nitmodAdminUser) return 0;
    u = GetUserPointer(ent);
    return u->level ? u->level->level : 0;                  /* l'original déréférence sans test */
}

extern adminUser_t  *Users[];
extern adminLevel_t *Levels[];
extern banEntry_t   *Bans[], *Mutes[];
extern void         *CustomCommands[], *CustomVotes[];

static void FreeList(void **list)
{
    int i;
    for (i = 0; list[i]; i++) { free(list[i]); list[i] = NULL; }
}

/* libère toutes les listes d'administration et désactive le système */
void G_shrubbot_cleanup(void)
{
    FreeList((void **)Levels);
    FreeList((void **)Users);
    FreeList((void **)Bans);
    FreeList((void **)Mutes);
    FreeList(CustomCommands);
    FreeList(CustomVotes);
    adminSystemEnabled = 0;
}


/* nitrox_bigBufferPrint (@001d9290, vérifié Ghidra) : envoie bigTextBuffer au joueur par messages print "..." de 0x3fe
   caractères au plus. Reste < 1000 caractères : envoyé en entier, fin. Sinon : début du reste (tronqué, guillemet final
   perdu), mais la lecture n'avance que de strnlen(bigTextBuffer, 1000) - 2 : les morceaux se chevauchent (reproduit tel quel). */
void nitrox_bigBufferPrint(gentity_t *ent)
{
    char out[0x400];
    int len = (int)strlen(bigTextBuffer), pos = 0, n, slot;
    size_t bl;

    if (len <= 0) return;
    slot = CLIENTNUM(ent);
    do {
        const char *s = bigTextBuffer + pos;
        if (strlen(s) < 1000) {
            Q_strncpyz(out, va("print \"%s\"", s), 0x3fe);
            pos += (int)strlen(s);
            trap_SendServerCommand(slot, out);
            if (len <= pos) return;
        } else {
            Q_strncpyz(out, va("print \"%s\"", s), 0x3fe);
            bl = strlen(bigTextBuffer);
            n = (int)(bl > 1000 ? 1000 : bl);
            pos += n - 2;
            trap_SendServerCommand(slot, out);
        }
    } while (pos < len);
}
