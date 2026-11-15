/* G_shrubbot_showbans (@001dab10), nitmod 2.3.5 x86_64.
   !showbans [page|next|prev] | !showbans find|banner|reason <motif> [debut]. 30 bans par page.
   Signature : (ent, skiparg) ; ent == NULL pour la console ; renvoie 1 si la commande a abouti.
   VERIFIE Ghidra : logique, textes, pagination, largeurs de colonnes, ordre (lignes puis en-tete puis aide), lastViewed.
   DEDUIT : en-tete console via G_shrubbot_buffer_print.part.15 equivalent a BufAppend ; DAT_003286fe = "%s " ;
            garde sur l'entite : 0x1c4f7 / 0x6f8 -> indice <= 65.
   Particularites de l'original, reproduites :
   - un numero de page doit avoir au moins 2 caracteres ("12", "-1") : "2" seul donne le message d'usage ;
   - find/banner/reason passent le champ de chaque ban en minuscules DANS la liste (Q_strlwr modifie la fiche) ;
   - la position de lecture (next/prev) est memorisee par utilisateur (indice dans Users) ; la console partage l'indice 0 ;
   - un numero de page >= 0x400 vaut 0x3fe sans decrementation. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_admin_sdk.h"
#include "g_admin_ban.h"
#include "g_nitmod_accounts.h"

extern banEntry_t  *Bans[];
extern adminUser_t *Users[];
extern char bigTextBuffer[];       /* 100000 octets */

int  Q_SayArgc(void);
/* Q_SayArgv : prototype dans g_local.h */
void G_shrubbot_duration(unsigned int seconds, char *buf, int size);
void nitrox_bigBufferPrint(gentity_t *ent);
void G_shrubbot_print(gentity_t *ent, const char *msg);
void G_shrubbot_print_chat(gentity_t *ent, const char *msg);

#define SB_PAGE 30
static int lastViewed[0x10001];     /* dernier index vu, par utilisateur ; [0x10000] = emplacement console (ecrit, non lu) */
static int firstCall = 1;

/* ajoute au tampon ; console : texte sans couleurs, tampon vide des que la ligne ferait depasser 0xef caracteres */
static void BufAppend(gentity_t *ent, const char *msg)
{
    char tmp[1024];
    if (ent) { Q_strcat(bigTextBuffer, 100000, msg); return; }
    DecolorString((char *)msg, tmp);
    if (strlen(tmp) + strlen(bigTextBuffer) > 0xef) {
        G_shrubbot_print(NULL, bigTextBuffer);
        bigTextBuffer[0] = '\0';
    }
    Q_strcat(bigTextBuffer, 100000, tmp);
}

static int Active(banEntry_t *b, long now) { return b->expires == 0 || (long)b->expires > now; }

static int VisLen(const char *s) { char d[1024]; DecolorString((char *)s, d); return (int)strlen(d); }

/* une ligne de ban : "<n> | nom | guid court | date | banneur | duree | raison" */
static void BanLine(gentity_t *ent, int number, banEntry_t *b, long now, int wName, int wBan)
{
    char date[12], dur[0x400], reason[0x400], fmt[0x400];
    int n;

    for (n = 0; n < 10 && b->made[n] != '\0' && b->made[n] != ' '; n++) date[n] = b->made[n];   /* date seule, 10 caracteres au plus */
    date[n] = '\0';
    G_shrubbot_duration((unsigned)(b->expires - (int)now), dur, 0x400);
    DecolorString(b->reason, reason);
    Com_sprintf(fmt, 0x400, "^g%%i ^9| ^7%%-%ds ^9| ^g%%-8s ^9| ^g%%-8s ^9| ^7%%-%ds ^9| ^g%%-9s ^9| ^g%%s\n",
                (int)strlen(b->name) + (wName - VisLen(b->name)), (int)strlen(b->banner) + (wBan - VisLen(b->banner)));
    BufAppend(ent, va(fmt, number, b->name, b->guid + 24, date, b->banner, dur, reason));
}

int G_shrubbot_showbans(gentity_t *ent, int skiparg)
{
    char a1[16] = "", a2[24] = "", a3[16], hint1[32], hint2[40];
    int flags[0x400], nargs, viewer = 0, i, start = 0, nact = 0, pages, filter = 0, numeric = 0, skipAdjust = 0;
    int wName = 1, wBan = 1, printed, end;
    time_t t;
    long now;

    if (time(&t) == 0) return 0;
    if (firstCall) { memset(lastViewed, 0, sizeof lastViewed); firstCall = 0; }
    now = (long)t - NITMOD_TIME_EPOCH;
    memset(flags, 0, sizeof flags);
    nargs = Q_SayArgc() - skiparg;

    if (!ent) {
        lastViewed[0x10000] = 0x1e;
    } else {
        const char *cg;
        if (ent - g_entities > 65) return 0;
        cg = G_NITMOD_AccountGuid((int)(ent - g_entities));
        for (i = 0; Users[i]; i++)
            if (strcmp(Users[i]->guid, cg) == 0) { lastViewed[i] = 0x1e; break; }
        viewer = i;                              /* nombre d'utilisateurs si aucune fiche ne correspond */
    }

    if (nargs < 2) {                             /* pas d'argument (nargs < 1 inatteignable) */
        for (i = 0; Bans[i]; i++) if (Active(Bans[i], now)) nact++;
    } else {
        Q_SayArgv(skiparg + 1, a1, 0xb);
        if (nargs != 2) Q_SayArgv(skiparg + 2, a2, 0x10);
        if (nargs >= 4) { Q_SayArgv(skiparg + 3, a3, 0xb); start = (int)strtol(a3, NULL, 10); }

        if (((isdigit((unsigned char)a1[0]) || a1[0] == '-') && isdigit((unsigned char)a1[1])) ||
            Q_stricmp(a1, "next") == 0 || Q_stricmp(a1, "prev") == 0) {
            for (i = 0; Bans[i]; i++) if (Active(Bans[i], now)) nact++;
            if (Q_stricmp(a1, "next") == 0)      start = lastViewed[viewer] + 1;
            else if (Q_stricmp(a1, "prev") == 0) start = lastViewed[viewer] - SB_PAGE;
            else {
                start = (int)strtol(a1, NULL, 10);
                if (start >= 0x400) { start = 0x3fe; skipAdjust = 1; }
            }
            numeric = 1;
            if (!skipAdjust) {
                if (start < 1) {
                    if (start != 0) { int v = start + nact; start = (v >= 0) ? v : 0; }   /* negatif : compte depuis la fin */
                } else start--;
            }
            if (nact < start) {
                G_shrubbot_print_chat(ent, va("^xshowbans: ^9there are only ^g%d ^9active bans!\n", nact));
                return 0;
            }
        } else {
            if (Q_stricmp(a1, "find") == 0) {
                if (nargs == 2) { G_shrubbot_print_chat(ent, "^9usage : ^g!showbans find <match> ^7\n^9        (shows banned players matching <match>)\n"); return 0; }
                filter = 1;
            } else if (Q_stricmp(a1, "banner") == 0) {
                if (nargs == 2) { G_shrubbot_print_chat(ent, "^9usage : ^g!showbans ^9banner <match> [start]^7\n^9        (shows bans made by admins matching <match>)\n"); return 0; }
                filter = 2;
            } else if (Q_stricmp(a1, "reason") == 0) {
                if (nargs == 2) { G_shrubbot_print_chat(ent, "^9usage : ^g!showbans ^9reason <match>^7 \n^9        (shows bans with reasons matching <match>)\n"); return 0; }
                filter = 3;
            } else {
                G_shrubbot_print_chat(ent, "^9usage : ^g!showbans [start|find <match>|banner <match>|reason <match>]^7\n^9        (displays current list of active bans, filtered by argument criteria)\n");
                return 0;
            }
            for (i = 0; Bans[i] && i < 0x400; i++) {
                char *field;
                if (!Active(Bans[i], now)) continue;
                field = (filter == 1) ? Bans[i]->name : (filter == 2) ? Bans[i]->banner : Bans[i]->reason;
                if (strstr(Q_strlwr(field), Q_strlwr(a2))) { flags[i] = 1; nact++; }
            }
        }
    }
    pages = nact / SB_PAGE + 1;
    if (start < 0 || start >= 0x400) start = 0x3ff;              /* garde ajoutee : l'original lit Bans[start] sans controle */

    /* largeurs des colonnes nom et banneur : 30 premiers bans de la page (tous, sans filtre ; correspondants, avec filtre) */
    if (Bans[start]) {
        printed = 0;
        for (i = start; Bans[i]; i++) {
            if (!filter ? (i - start >= SB_PAGE) : (printed >= SB_PAGE)) break;
            if (!filter || flags[i]) {
                int w = VisLen(Bans[i]->name), wb = VisLen(Bans[i]->banner);
                if (wName < w) wName = w;
                if (wBan < wb) wBan = wb;
                printed++;
            }
        }
    }

    bigTextBuffer[0] = '\0';
    end = start;
    if (Bans[start]) {
        printed = 0;
        for (i = start; ; ) {
            banEntry_t *b = Bans[i];
            int next = i + 1;
            if (Active(b, now) && (filter == 0 || flags[i])) { BanLine(ent, i + 1, b, now, wName, wBan); printed++; }
            if (!Bans[next] || printed >= SB_PAGE) { end = next; break; }
            i = next;
        }
    }

    if (filter != 0) {
        const char *what = filter == 1 ? "for players" : filter == 2 ? "for admins" : "with reasons";
        BufAppend(ent, va("^xshowbans: ^g%i ^9bans found %s matching ^g%s ^9(%i Page%s)\n", nact, what, a2, pages,
                          pages != 1 ? "s" : ""));
    } else {
        int shownEnd = (nact <= start + SB_PAGE - 1) ? nact : start + SB_PAGE;
        BufAppend(ent, va("^xshowbans: ^9showing bans ^g%d ^9- ^g%d ^9of ^g%d ^9(Page ^g%i ^9of ^g%i^9)\n",
                          start + 1, shownEnd, nact, start / SB_PAGE + 1, pages));
    }

    if (start + SB_PAGE < nact) {
        hint2[0] = hint1[0] = '\0';
        if (nargs > 2) snprintf(hint2, sizeof hint2, "%s ", a2);
        if (!numeric && nargs > 1) snprintf(hint1, sizeof hint1, "%s ", a1);
        BufAppend(ent, va("\n          ^9(type !showbans ^g%s%s%s ^9to continue to page ^g%i)\n", hint1, hint2, "next", start / SB_PAGE + 2));
    }

    lastViewed[viewer] = filter ? end : start + SB_PAGE;
    if (!ent)                               G_shrubbot_print(NULL, bigTextBuffer);
    else if (strlen(bigTextBuffer) < 0x3e9) G_shrubbot_print(ent, bigTextBuffer);
    else                                    nitrox_bigBufferPrint(ent);
    return 1;
}
