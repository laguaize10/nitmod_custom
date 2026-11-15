/* G_shrubbot_unban (@001cdcf0), unmute (@001d2970), kick (@001d0580 + part.9 @001d0310), mute (@001d23c0),
   ban (@001d1d40), tempban ; nitmod 2.3.5 x86_64. Signature : (ent, skiparg), renvoie 1 si abouti.
   VERIFIE Ghidra : mute, unban, unmute, kick, ban (logique, textes, ordre des tests). tempban verifie (@001d0170).
   DEDUIT : sess.muted = client+0xbf8 ; sess.nitmodCensorMuteTime = client+0xcac (offset a confirmer). */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "g_admin_sdk.h"
#include "g_admin_ban.h"
#include "g_nitmod_legacy_cvars.h"

typedef banEntry_t muteEntry_t;
#ifndef MAX_MUTES
#define MAX_MUTES 0x400
#endif

extern banEntry_t   *Bans[];
extern muteEntry_t  *Mutes[];
extern int           adminSystemEnabled;

void G_shrubbot_print(gentity_t *ent, const char *msg);
void FillConnInfo(gentity_t *ent, char *guid, char *ip, char *mac);
void nitrox_SaveBans(gentity_t *ent);
void nitrox_LoadBans(void);
void nitrox_SaveMutes(gentity_t *ent);
void nitrox_LoadMutes(void);
void nitrox_SaveSingleMute(muteEntry_t *m, int mode);
void nitrox_SaveSingleBan(banEntry_t *b, int mode);
muteEntry_t *AllocMute(int arg);
banEntry_t *AllocBan(int arg);
int  nitrox_CheckPermission(gentity_t *ent, int flagIdx);
int  nitrox_GetAdminLevel(gentity_t *ent, int hideIncognito);
int  Q_SayArgc(void);
/* Q_SayArgv : prototype dans g_local.h */
int  MuteNumbersFromString(char *s, int *plist);
int  G_MatchOnePlayer(int *plist, char *out, int size);
int  G_MatchOneMute(int *plist, char *out, int size);
/* original G_shrubbot_mute_check.part.6 @001cbf00 (guid, mac) : NON LU, a fournir a l'integration finale
   (ne pas confondre avec G_shrubbot_mute_check(gentity_t *) du portage) */
int  G_shrubbot_mute_check_part6(const char *guid, const char *mac);
int  G_shrubbot_tempban(int clientNum, const char *reason, int seconds);

#define MUTE_MAX_SECONDS 1000000000      /* ajout : l'original deborde (int) avec une grande duree */

/* !unban [n° de ban] : position dans la liste de !showbans (a partir de 1) */
int G_shrubbot_unban(gentity_t *ent, int skiparg)
{
    char arg[16];
    time_t t;
    long n;

    t = time(NULL);
    if (t == 0) return 0;
    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!unban [ban #]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, arg, sizeof(arg));
    n = strtol(arg, NULL, 10);
    if (n > 0 && n <= MAX_BANS && Bans[n - 1]) {
        Bans[n - 1]->expires = (int)((long)t - NITMOD_TIME_EPOCH);
        G_shrubbot_print(ent, va("^xunban: ^9ban ^g#%d ^9removed\n", (int)n));
        Bans[n - 1]->pendingAdd = 0;
        Bans[n - 1]->pendingRemove = 1;
        nitrox_SaveBans(NULL);
        G_Printf("Reloading bans from database...\n");
        nitrox_LoadBans();
        return 1;
    }
    G_shrubbot_print(ent, "^1unban error: ^9invalid ban #\n");
    return 0;
}

/* !unmute [nom] [n° si plusieurs mutes enregistres correspondent] */
int G_shrubbot_unmute(gentity_t *ent, int skiparg)
{
    char name[48], list[1024], guid[0x21], ip[0x10], mac[0x12];
    int ids[64], n, m, k, j;
    gentity_t *tgt;
    gclient_t *cl;
    time_t t;

    t = time(NULL);
    if (t == 0) return 0;
    if (skiparg + 1 >= Q_SayArgc()) {
        G_shrubbot_print(ent, "^9usage: ^g!unmute [name]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    n = ClientNumbersFromString(name, ids);
    if (n != 1) {
        G_MatchOnePlayer(ids, list, sizeof(list));
        G_shrubbot_print(ent, va("^1unmute %s\n", list));
        return 0;
    }
    tgt = &g_entities[ids[0]];
    cl = tgt->client;

    if (!cl->sess.muted) {
        m = MuteNumbersFromString(name, ids);
        if (m != 1) {
            if (Q_SayArgc() != skiparg + 3) {
                G_MatchOneMute(ids, list, sizeof(list));
                G_shrubbot_print(ent, va("^1unmute %s\n", list));
                return 0;
            }
            Q_SayArgv(skiparg + 2, name, 0x24);
            k = (int)strtol(name, NULL, 10);
            if (k > m || k < 1) {
                G_shrubbot_print(ent, "^9invalid number\n");
                return 0;
            }
            ids[0] = ids[k - 1];
        }
        Mutes[ids[0]]->expires = (int)((long)t - NITMOD_TIME_EPOCH);
        trap_SendServerCommand(-1, va("cpm \"^xunmute: ^7%s ^9has been unmuted\"", Mutes[ids[0]]->name));
        Mutes[ids[0]]->pendingRemove = 1;
        Mutes[ids[0]]->pendingAdd = 0;
        nitrox_SaveMutes(NULL);
        nitrox_LoadMutes();
    } else {
        cl->sess.muted = qfalse;
        cl->sess.nitmodCensorMuteTime = -1;
        trap_SendServerCommand(-1, va("cpm \"^xunmute: ^7%s ^9has been unmuted\"", cl->pers.netname));
        FillConnInfo(tgt, guid, ip, mac);
        for (j = 0; Mutes[j]; j++) {
            if (!Q_stricmp(Mutes[j]->guid, guid)) {
                Mutes[j]->pendingRemove = 1;
                Mutes[j]->pendingAdd = 0;
                nitrox_SaveMutes(NULL);
                nitrox_LoadMutes();
                break;
            }
        }
    }
    return 1;
}

/* ---- !kick ---- */
static int KickPlayer(gentity_t *ent, int skiparg)
{
    char name[48], list[1024];
    int ids[64], target;
    const char *reason, *why;
    gclient_t *cl;

    Q_SayArgv(skiparg + 1, name, 0x24);
    reason = Q_SayConcatArgs(skiparg + 2);
    if (ClientNumbersFromString(name, ids) != 1) {
        G_MatchOnePlayer(ids, list, sizeof(list));
        G_shrubbot_print(ent, va("^1kick %s\n", list));
        return 0;
    }
    target = ids[0];
    cl = g_entities[target].client;
    if (ent && nitrox_GetAdminLevel(&g_entities[target], 0) > nitrox_GetAdminLevel(ent, 0)) {
        G_shrubbot_print(ent, va("^1kick error: ^7%s ^9is a higher level admin than you are.\n", cl->pers.netname));
        return 0;
    }
    /* VERIFIE Ghidra @001d0310 : refus si client+0x5ec != 0 ET ent+0x128 & 8 ; DEDUIT : +0x5ec = pers.localClient, ent+0x128 & 8 = r.svFlags & SVF_BOT */
    if (cl->pers.localClient && (g_entities[target].r.svFlags & SVF_BOT)) {
        G_shrubbot_print(ent, "^1kick error: ^9Can't kick server host.\n");
        return 0;
    }
    why = reason[0] ? reason : "^7kicked by admin^7";
    if (G_NITMOD_LegacyCvarInteger("g_autoTempBan", 0) != 0 && G_NITMOD_LegacyCvarInteger("g_autoTempBanTime", 1800) != 0)
        G_shrubbot_tempban(target, va("^7You have been kicked, Reason: %s^7", why), G_NITMOD_LegacyCvarInteger("g_autoTempBanTime", 1800));
    trap_DropClient(target, va("^7You have been kicked, Reason: %s^7", why), 0x78);
    return 1;
}

int G_shrubbot_kick(gentity_t *ent, int skiparg)
{
    int need = nitrox_CheckPermission(ent, 5) ? skiparg + 2 : skiparg + 3;

    if (need <= Q_SayArgc()) return KickPlayer(ent, skiparg);
    G_shrubbot_print(ent, "^9usage: ^g!kick [name] [reason]^7\n");
    return 0;
}

/* ---- !mute [nom] [duree] [raison] ; duree en secondes ou nombre + w/d/h/m ---- */
int G_shrubbot_mute(gentity_t *ent, int skiparg)
{
    char name[48], tstr[8], list[1024], span[64], guid[0x21], ip[0x10], mac[0x12];
    int ids[64], target, mult = 1, seconds, need, idx;
    long secs;
    const char *reason;
    size_t len;
    time_t t;
    gclient_t *cl;
    muteEntry_t *m;

    t = time(NULL);
    if (t == 0) return 0;
    need = nitrox_CheckPermission(ent, 5) ? skiparg + 2 : skiparg + 3;
    if (Q_SayArgc() < need) {
        G_shrubbot_print(ent, "^9usage: ^g!mute [name] [seconds] [reason]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    Q_SayArgv(skiparg + 2, tstr, 7);
    len = strlen(tstr);
    if (len && (tstr[len - 1] < '0' || tstr[len - 1] > '9')) {
        switch (tstr[len - 1]) {
            case 'w': mult = 604800; break;
            case 'd': mult = 86400;  break;
            case 'h': mult = 3600;   break;
            case 'm': mult = 60;     break;
            default:  mult = 1;      break;
        }
        tstr[len - 1] = '\0';
    }
    secs = strtol(tstr, NULL, 10);
    if ((int)secs < 1) {
        int dm = G_NITMOD_LegacyCvarInteger("g_defaultMute", 3600);
        seconds = (dm > 9) ? dm : 10;
        reason = Q_SayConcatArgs(skiparg + 2);
    } else {
        long total = (long)mult * secs;
        seconds = (total > MUTE_MAX_SECONDS) ? MUTE_MAX_SECONDS : (int)total;
        reason = Q_SayConcatArgs(skiparg + 3);
    }

    if (ClientNumbersFromString(name, ids) != 1) {
        G_MatchOnePlayer(ids, list, sizeof(list));
        G_shrubbot_print(ent, va("^1mute %s\n", list));
        return 0;
    }
    target = ids[0];
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(&g_entities[target], 0)) {
        G_shrubbot_print(ent, "^1mute error: ^9Specified player has a higher admin level than you.\n");
        return 0;
    }
    cl = g_entities[target].client;
    FillConnInfo(&g_entities[target], guid, ip, mac);
    if (adminSystemEnabled && G_shrubbot_mute_check_part6(guid, mac)) {
        G_shrubbot_print(ent, "^1mute error: ^9already muted\n");
        return 0;
    }
    if (strcmp(ip, "localhost") == 0) {
        G_shrubbot_print(ent, "^1mute error: ^9Cannot mute host players\n");
        return 0;
    }
    for (idx = 0; Mutes[idx]; idx++) ;
    if (idx >= MAX_MUTES) {                                   /* ajout : pas de limite dans l'original */
        G_shrubbot_print(ent, "^1mute error: ^9mute list is full\n");
        return 0;
    }
    m = AllocMute(1);
    if (!m) return 0;
    Q_strncpyz(m->name, cl->pers.netname, sizeof(m->name));
    Q_strncpyz(m->guid, guid, sizeof(m->guid));
    Q_strncpyz(m->mac,  mac,  sizeof(m->mac));
    Q_strncpyz(m->ip,   ip,   sizeof(m->ip));
    strftime(m->made, sizeof(m->made), "%m/%d/%y %H:%M:%S", localtime(&t));
    Q_strncpyz(m->banner, ent ? ent->client->pers.netname : "console", sizeof(m->banner));
    m->expires = seconds + (int)((long)t - NITMOD_TIME_EPOCH);
    Q_strncpyz(m->reason, reason[0] ? reason : "muted by admin", sizeof(m->reason));
    nitrox_SaveSingleMute(m, 1);
    Mutes[idx] = m;
    Com_sprintf(span, sizeof(span), "for ^x%i seconds", seconds);
    cl->sess.muted = qtrue;                                   /* original : client+0xbf8 = 1, pas de ClientUserinfoChanged */
    trap_SendServerCommand(-1, va("cpm \"^xmute: ^7%s ^9has been muted %s\"", cl->pers.netname, span));
    return 1;
}

/* ---- creation d'un ban a partir d'un joueur (!ban, tempban) ---- */
static banEntry_t *NewBan(gentity_t *tgt, const char *banner, int expires, const char *reason,
                          const char *defaultReason, time_t t)
{
    char guid[0x21], ip[0x10], mac[0x12];
    banEntry_t *b = AllocBan(1);

    if (!b) return NULL;
    FillConnInfo(tgt, guid, ip, mac);
    Q_strncpyz(b->name, tgt->client->pers.netname, sizeof(b->name));
    Q_strncpyz(b->guid, guid, sizeof(b->guid));
    Q_strncpyz(b->mac,  mac,  sizeof(b->mac));
    Q_strncpyz(b->ip,   ip,   sizeof(b->ip));
    strftime(b->made, sizeof(b->made), "%m/%d/%y %H:%M:%S", localtime(&t));
    Q_strncpyz(b->banner, banner, sizeof(b->banner));
    b->expires = expires;
    Q_strncpyz(b->reason, reason[0] ? reason : defaultReason, sizeof(b->reason));
    return b;
}

static int AppendBan(banEntry_t *b)
{
    int idx;

    for (idx = 0; Bans[idx]; idx++) ;
    if (idx >= MAX_BANS) { free(b); return 0; }               /* ajout : pas de limite dans l'original */
    nitrox_SaveSingleBan(b, 1);
    Bans[idx] = b;
    return 1;
}

int G_shrubbot_tempban(int clientNum, const char *reason, int seconds)
{
    time_t t = time(NULL);
    banEntry_t *b;

    if (t == 0) return 0;
    b = NewBan(&g_entities[clientNum], "Temp Ban System", seconds + (int)((long)t - NITMOD_TIME_EPOCH),
               reason, "banned by Temp Ban System", t);
    if (!b) return 0;
    return AppendBan(b);
}

/* ---- !ban [nom] [duree] [raison] ; avec permban : duree facultative (0 = permanent) ---- */
int G_shrubbot_ban(gentity_t *ent, int skiparg)
{
    char name[48], tstr[8], list[1024], when[64];
    int ids[64], target, mult = 1, seconds, need;
    long secs;
    const char *reason;
    size_t len;
    time_t t;
    gclient_t *cl;
    banEntry_t *b;
    int permban, noreason;

    t = time(NULL);
    if (t == 0) return 0;
    permban  = nitrox_CheckPermission(ent, 7);
    noreason = nitrox_CheckPermission(ent, 5);
    need = (permban && noreason) ? skiparg + 2 : (permban || noreason) ? skiparg + 3 : skiparg + 4;
    if (Q_SayArgc() < need) {
        G_shrubbot_print(ent, "^9usage: ^g!ban [name] [seconds] [reason]\n");
        return 0;
    }
    Q_SayArgv(skiparg + 1, name, 0x24);
    Q_SayArgv(skiparg + 2, tstr, 7);
    len = strlen(tstr);
    if (len && (tstr[len - 1] < '0' || tstr[len - 1] > '9')) {
        switch (tstr[len - 1]) {
            case 'w': mult = 604800; break;
            case 'd': mult = 86400;  break;
            case 'h': mult = 3600;   break;
            case 'm': mult = 60;     break;
            default:  mult = 1;      break;
        }
        tstr[len - 1] = '\0';
    }
    secs = strtol(tstr, NULL, 10);
    if ((int)secs < 1) {
        if (!permban) {
            G_shrubbot_print(ent, "^1ban error: ^9seconds must be a positive integer\n");
            return 0;
        }
        seconds = 0;
        reason = Q_SayConcatArgs(skiparg + 2);
    } else {
        long total = (long)mult * secs;
        seconds = (total > MUTE_MAX_SECONDS) ? MUTE_MAX_SECONDS : (int)total;
        reason = Q_SayConcatArgs(skiparg + 3);
    }

    if (ClientNumbersFromString(name, ids) != 1) {
        G_MatchOnePlayer(ids, list, sizeof(list));
        G_shrubbot_print(ent, va("^1ban %s\n", list));
        return 0;
    }
    target = ids[0];
    cl = g_entities[target].client;
    if (ent && nitrox_GetAdminLevel(ent, 0) < nitrox_GetAdminLevel(&g_entities[target], 0)) {
        G_shrubbot_print(ent, "^1ban error: ^9Specficied player has a higher admin level than you do.\n");   /* faute d'origine conservee */
        return 0;
    }
    if (cl->pers.localClient) {
        G_shrubbot_print(ent, "^1ban error: ^9Cannot ban server host.\n");
        return 0;
    }
    b = NewBan(&g_entities[target], ent ? ent->client->pers.netname : "console",
               seconds ? seconds + (int)((long)t - NITMOD_TIME_EPOCH) : 0, reason, "banned by admin", t);
    if (!b) return 0;
    if (!AppendBan(b)) {
        G_shrubbot_print(ent, "^1ban error: ^9ban list is full\n");
        return 0;
    }
    G_shrubbot_print(ent, va("^xban: ^7%s ^9is now banned\n", cl->pers.netname));
    if (seconds == 0) Q_strncpyz(when, "^1PERMANENTLY", sizeof(when));
    else              Com_sprintf(when, sizeof(when), "for %i seconds", seconds);
    trap_DropClient(target, va("You have been banned %s, Reason: %s", when, reason[0] ? reason : "banned by admin"), 0);
    return 1;
}
