/* G_MatchOnePlayer (@0016cb10), MuteNumbersFromString (@001d0620), G_MatchOneMute (@001d07a0), nitmod 2.3.5 x86_64.
   VERIFIE Ghidra : textes, structure, 0x2e, arret a 62 resultats. ClientNumbersFromString reste celle de g_cmds.c.
   ECART VOLONTAIRE : G_MatchOneMute affiche la position (i+1) et non l'indice dans Mutes[] (coherent avec !unmute). */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_admin_sdk.h"
#include "g_admin_ban.h"

typedef banEntry_t muteEntry_t;
extern muteEntry_t *Mutes[];

int MuteNumbersFromString(char *s, int *plist)
{
    char s2[1024], n2[1024];
    time_t t = time(NULL);
    long now, slot;
    int i, n = 0, e;
    size_t k;

    if (t == 0) return 0;
    plist[0] = -1;
    now = (long)t - NITMOD_TIME_EPOCH;
    for (k = 0; s[k] >= '0' && s[k] <= '9'; k++) ;
    if (s[k] == '\0') {
        slot = strtol(s, NULL, 10);
        if (slot < 0 || slot >= level.maxclients) return 0;      /* ajout : l'original ne borne pas le slot */
        if (level.clients[slot].pers.connected == CON_DISCONNECTED) return 0;
        SanitizeString(level.clients[slot].pers.netname, s2, qtrue);
    } else {
        SanitizeString(s, s2, qtrue);
    }
    if (!s2[0]) return 0;
    for (i = 0; Mutes[i]; i++) {
        e = Mutes[i]->expires;
        if (e == 0 || e > now) {
            SanitizeString(Mutes[i]->name, n2, qtrue);
            if (strstr(n2, s2)) { *plist++ = i; n++; }
            if (n > 62) break;
        }
    }
    *plist = -1;
    return n;
}

int G_MatchOnePlayer(int *plist, char *out, int size)
{
    char line[48];
    int i;

    out[0] = '\0';
    if (plist[0] == -1) { Q_strcat(out, size, "^1error: ^9Player not found.^7"); return 0; }
    if (plist[1] == -1) return 1;
    Q_strcat(out, size, "^1error: ^9more than one player name matches. be more specific or use the slot #:");
    for (i = 0; plist[i] != -1; i++) {
        if (level.clients[plist[i]].pers.connected != CON_CONNECTED) continue;
        Com_sprintf(line, 0x2e, "^9%2i ^7- %s^7", plist[i], level.clients[plist[i]].pers.netname);
        if ((size_t)size < strlen(out) + strlen(line)) break;     /* deduit du decompile (strlen inline) */
        Q_strcat(out, size, line);
    }
    return 0;
}

int G_MatchOneMute(int *plist, char *out, int size)
{
    char line[48];
    int i;

    out[0] = '\0';
    if (plist[0] == -1) { Q_strcat(out, size, "^9no player by that name or slot # is muted"); return 0; }
    if (plist[1] == -1) return 1;
    Q_strcat(out, size, "^9more than one player name matches. be more specific or use the slot #:\n");
    for (i = 0; plist[i] != -1; i++) {
        Com_sprintf(line, 0x2e, "^9%2i ^7- %s^7 %s\n", i + 1, Mutes[plist[i]]->name,
                    va("^9for ^x%s^7", Mutes[plist[i]]->reason));
        if ((size_t)size < strlen(out) + strlen(line)) break;
        Q_strcat(out, size, line);
    }
    return 0;
}
