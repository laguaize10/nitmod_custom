/*
 * g_vpn_bridge.c
 *
 * Pont entre le moteur de jeu (g_local.h) et le module vpnguard : implemente
 * les 13 fonctions VPN_G* declarees dans vpnguard/vpn_bridge.h.
 *
 * Ce fichier ne definit PAS VPN_Init, VPN_Shutdown, VPN_Frame,
 * VPN_ClientConnect, VPN_ClientDisconnect ni VPN_Command : elles sont dans
 * vpnguard/vpn_core.c et vpnguard/vpn_cmd.c.
 *
 * Toutes les fonctions sont appelees depuis le thread moteur uniquement.
 * Le comportement est celui de l'ancien g_nitmod_vpn.c, avec ces seuls
 * ecarts (tous plus stricts) :
 *   - VPN_LogRefusal neutralise les caracteres de controle dans TOUS les
 *     champs du journal (l'ancien code ne le faisait que pour le pseudo) ;
 *     n_guid et mac viennent du userinfo, donc du client ;
 *   - la ligne de journal se termine toujours par un retour a la ligne,
 *     meme si elle a ete tronquee ;
 *   - VPN_GReply et VPN_GAdminAllowed refusent un numero de slot hors plage ;
 *   - VPN_GPrint et VPN_GReply ignorent un message NULL.
 */
#include "g_local.h"
#include "g_nitmod_accounts.h"
#include "g_nitmod_config.h"
#include "g_admin_extra.h"
#include "vpnguard/vpn_bridge.h"

int G_NITMOD_ResolveTargets(const char *text, int *matches);

#define VPN_LOG_FILE "vpnguard.log"

static int VPNValid(int n)
{
    return n >= 0 && n < MAX_CLIENTS && g_entities[n].client;
}

/* Remplace les caracteres de controle (< 32 et 127) par '?'. */
static void VPNSanitize(char *text)
{
    for (; *text; ++text) {
        if ((unsigned char)*text < 32 || (unsigned char)*text == 127) {
            *text = '?';
        }
    }
}

int VPN_GMilliseconds(void)
{
    return trap_Milliseconds();
}

int VPN_GMaxClients(void)
{
    return level.maxclients;
}

/* 0 libre/deconnecte, 1 bot, 2 en connexion, 3 connecte. */
int VPN_GClientState(int n)
{
    if (!VPNValid(n)) return 0;
    if (g_entities[n].client->pers.connected == CON_DISCONNECTED) return 0;
    if (g_entities[n].r.svFlags & SVF_BOT) return 1;
    return g_entities[n].client->pers.connected == CON_CONNECTED ? 3 : 2;
}

int VPN_GClientIp(int n, char *buf, int size)
{
    char userinfo[MAX_INFO_STRING];
    const char *ip;

    if (size <= 0) return 0;
    buf[0] = '\0';
    if (!VPNValid(n)) return 0;
    trap_GetUserinfo(n, userinfo, sizeof(userinfo));
    ip = Info_ValueForKey(userinfo, "ip");
    if (!ip || !*ip) return 0;
    Q_strncpyz(buf, ip, size);
    return 1;
}

int VPN_GClientIdentity(int n, char *guid, int size, int *level)
{
    nitmodDatabaseAccount_t account;

    if (size <= 0) return 0;
    guid[0] = '\0';
    if (level) *level = 0;
    if (!VPNValid(n) || !G_NITMOD_ClientAccount(n, &account)) return 0;
    Q_strncpyz(guid, account.user.guid, size);
    if (level) *level = account.user.level;
    return guid[0] != '\0';
}

static void VPN_LogRefusal(int n, const char *reason)
{
    char userinfo[MAX_INFO_STRING];
    char line[1024];
    char chunk[1024];
    char ip[64], guid[64], mac[64], name[64];
    char reasonText[520];
    qtime_t t;
    fileHandle_t f;
    const char *v;
    int len, total = 0, done, part, i;

    trap_GetUserinfo(n, userinfo, sizeof(userinfo));
    v = Info_ValueForKey(userinfo, "ip");
    Q_strncpyz(ip, (v && *v) ? v : "unknown", sizeof(ip));
    v = Info_ValueForKey(userinfo, "nc_guid");
    Q_strncpyz(guid, (v && *v) ? v : "unknown", sizeof(guid));
    v = Info_ValueForKey(userinfo, "x");
    Q_strncpyz(mac, (v && *v) ? v : "00-00-00-00-00-00", sizeof(mac));
    Q_strncpyz(name, g_entities[n].client->pers.netname, sizeof(name));
    Q_strncpyz(reasonText, reason ? reason : "", sizeof(reasonText));
    VPNSanitize(ip);
    VPNSanitize(guid);
    VPNSanitize(mac);
    VPNSanitize(name);
    VPNSanitize(reasonText);

    /* Numero de ligne : nombre de lignes deja presentes + 1. */
    len = trap_FS_FOpenFile(VPN_LOG_FILE, &f, FS_READ);
    if (len >= 0) {
        done = 0;
        while (done < len) {
            part = len - done;
            if (part > (int)sizeof(chunk)) part = (int)sizeof(chunk);
            trap_FS_Read(chunk, part, f);
            for (i = 0; i < part; ++i) {
                if (chunk[i] == '\n') total++;
            }
            done += part;
        }
        trap_FS_FCloseFile(f);
    }

    trap_RealTime(&t);
    Com_sprintf(line, sizeof(line),
        "#%d %04d-%02d-%02d %02d:%02d:%02d name=%s ip=%s n_guid=%s mac=%s reason=%s\n",
        total + 1, 1900 + t.tm_year, t.tm_mon + 1, t.tm_mday,
        t.tm_hour, t.tm_min, t.tm_sec,
        name, ip, guid, mac, reasonText);

    len = (int)strlen(line);
    if (len <= 0) return;
    if (line[len - 1] != '\n') line[len - 1] = '\n';

    if (trap_FS_FOpenFile(VPN_LOG_FILE, &f, FS_APPEND) >= 0) {
        trap_FS_Write(line, len, f);
        trap_FS_FCloseFile(f);
    }
}

/* Rejet du client : kick sans ban (duree 0), avec ligne de journal. */
void VPN_GDrop(int n, const char *reason)
{
    if (!VPNValid(n)) return;
    VPN_LogRefusal(n, reason);
    trap_DropClient(n,
        reason ? reason : "VPN/proxy connections are not allowed on this server.",
        0);
}

void VPN_GPrint(const char *msg)
{
    if (!msg) return;
    G_Printf("%s", msg);
}

/* clientNum < 0 : console serveur. Sinon envoi decoupe en commandes print. */
void VPN_GReply(int n, const char *msg)
{
    if (!msg) return;
    if (n < 0) G_Printf("%s", msg);
    else if (VPNValid(n)) NITMOD_SendChunkedPrint(n, msg);
}

int VPN_GAdminAllowed(int n, const char *command)
{
    if (!command) return 0;
    if (n < 0) return G_extra_allowed(NULL, command);
    if (!VPNValid(n)) return 0;
    return G_extra_allowed(&g_entities[n], command);
}

void VPN_GCvarString(const char *name, char *buf, int size)
{
    if (size <= 0) return;
    buf[0] = '\0';
    trap_Cvar_VariableStringBuffer(name, buf, size);
}

void VPN_GCvarSet(const char *name, const char *value)
{
    trap_Cvar_Set(name, value);
}

/* Cible unique (nom ou numero de slot), -1 si absente ou ambigue. */
int VPN_GResolveTarget(const char *text)
{
    int matches[MAX_CLIENTS];

    if (!text || !*text) return -1;
    return G_NITMOD_ResolveTargets(text, matches) == 1 ? matches[0] : -1;
}

void VPN_GClientName(int n, char *buf, int size)
{
    if (size <= 0) return;
    buf[0] = '\0';
    if (VPNValid(n)) Q_strncpyz(buf, g_entities[n].client->pers.netname, size);
}
