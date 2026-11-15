/* G_shrubbot_userlist (@001dc0c0), nitmod 2.3.5 x86_64. Verifie Ghidra : arguments, pages de 20, filtres,
   formats, messages. Signature (ent, skiparg) ; ent == NULL = console.
   Syntaxe : !userlist [page] | !userlist <name|level|ip|mac> <valeur> [page]
   - un seul argument apres la commande = numero de page (meme "name" : strtol -> 0 -> "Invalid page") ;
   - champ inconnu (2 arguments ou plus) : AUCUN filtre, tous les joueurs, pagination par indice de fiche ;
   - "name" : SanitizeString(nom, minuscules) contient la valeur en minuscules ; "ip" / "mac" : strstr sur le champ ;
     "level" : u->level->level == strtol(valeur).
   Le 4e nom de champ (DAT_0033107c) n'est pas lu en clair dans Ghidra : "mac" est DEDUIT (compare au champ +0xc58 = mac,
   format %17s) ; appliquer.sh le verifie dans le binaire (offset 0x23107c).
   Ecarts : (1) le tampon "field" n'est pas initialise dans l'original quand il y a un seul argument (valeur de pile
   indefinie, traitee comme "aucun filtre") : ici initialise a "" ; (2) garde ajoutee si u->level == NULL (l'original
   le dereferencerait) : niveau 0 ; (3) la sortie passe par G_shrubbot_buffer_print / buffer_end du projet, qui
   reproduisent le tampon inline de l'original (seuil 0xef en console, 0x3e9 pour un joueur -> nitrox_bigBufferPrint). */
#include <stdlib.h>
#include <string.h>
#include "g_admin_sdk.h"

void G_shrubbot_buffer_print(gentity_t *ent, const char *msg);
void G_shrubbot_buffer_end(gentity_t *ent);

#define PER_PAGE 20

static int UserLevel(const adminUser_t *u) { return u->level ? u->level->level : 0; }

/* 1 si la fiche passe le filtre */
static int Matches(const adminUser_t *u, const char *field, const char *search, int levelWanted)
{
    char clean[48];

    if (Q_stricmp(field, "name") == 0) {
        SanitizeString((char *)u->name, clean, qtrue);
        return strstr(clean, search) != NULL;
    }
    if (Q_stricmp(field, "level") == 0) return UserLevel(u) == levelWanted;
    if (Q_stricmp(field, "ip") == 0)    return strstr(u->ip, search) != NULL;
    if (Q_stricmp(field, "mac") == 0)   return strstr(u->mac, search) != NULL;
    return 1;
}

int G_shrubbot_userlist(gentity_t *ent, int skiparg)
{
    char field[32], search[48], pagebuf[16], line[1024];
    int argc = Q_SayArgc();
    int first = skiparg + 1;
    int levelWanted = 0, page, pages, total, i, shown;
    int knownField = 0, filtered;
    const adminUser_t *u;

    field[0] = '\0';
    search[0] = '\0';

    if (argc == skiparg + 2) {
        Q_SayArgv(first, pagebuf, 0xb);
        page = (int)strtol(pagebuf, NULL, 10);
    } else if (argc <= first) {
        page = (argc == first) ? 1 : 0;
    } else {
        Q_SayArgv(first, field, 0x14);
        Q_strlwr(field);
        knownField = !Q_stricmp(field, "name") || !Q_stricmp(field, "level") ||
                     !Q_stricmp(field, "ip") || !Q_stricmp(field, "mac");
        if (knownField) {
            if (Q_SayArgv(skiparg + 2, search, 0x28) == 0) {
                G_shrubbot_print(ent, "^1userlist error: ^9Missing argument\n");
                return 0;
            }
        }
        levelWanted = (int)strtol(search, NULL, 10);
        page = 1;
        if (skiparg + 3 < argc && Q_SayArgv(skiparg + 3, pagebuf, 0xb) != 0)
            page = (int)strtol(pagebuf, NULL, 10);
        else if (!Users[0]) {
            G_shrubbot_print(ent, "^1userlist error: ^9Invalid page\n");
            return 0;
        }
    }
    Q_strlwr(search);
    filtered = knownField;   /* champ inconnu ou absent : pas de filtre */

    total = 0;
    for (i = 0; Users[i]; i++)
        if (!filtered || Matches(Users[i], field, search, levelWanted)) total++;
    pages = (total + PER_PAGE - 1) / PER_PAGE;

    if (page > pages || page < 1) {
        G_shrubbot_print(ent, "^1userlist error: ^9Invalid page\n");
        return 0;
    }
    G_shrubbot_print(ent, va("^xpage %d/%d (%d matches)\n", page, pages, total));
    bigTextBuffer[0] = '\0';

    shown = 0;   /* rang parmi les fiches retenues (champ connu) ; sinon l'indice de fiche */
    for (i = 0; Users[i]; i++) {
        u = Users[i];
        if (filtered) {
            if (!Matches(u, field, search, levelWanted)) continue;
            if (shown++ / PER_PAGE + 1 != (unsigned)page) continue;
        } else {
            if (i / PER_PAGE + 1 != (unsigned)page) continue;
        }
        if (filtered && Q_stricmp(field, "ip") == 0)
            Com_sprintf(line, sizeof(line), "^g%s ^x%3i %15s ^7%s\n", u->guid + 24, UserLevel(u), u->ip, u->name);
        else if (filtered && Q_stricmp(field, "mac") == 0)
            Com_sprintf(line, sizeof(line), "^g%s ^x%3i %17s ^7%s\n", u->guid + 24, UserLevel(u), u->mac, u->name);
        else
            Com_sprintf(line, sizeof(line), "^g%s ^x%3i ^7%s\n", u->guid + 24, UserLevel(u), u->name);
        G_shrubbot_buffer_print(ent, line);
    }
    G_shrubbot_buffer_end(ent);
    return 1;
}
