/*
 * vpnguard/vpn_core.c
 *
 * Coeur du blocage VPN : etat administratif, cycle de vie, decision par slot
 * et inspections !vpn-check. C90 strict, aucun acces direct au jeu en dehors
 * de vpn_bridge.h, aucune allocation dynamique.
 *
 * Thread : toutes les fonctions de ce fichier sont appelees depuis le thread
 * moteur, y compris VPN_Init, VPN_Shutdown et VPN_Frame. Seul vpn_net.c fait
 * tourner le worker reseau. Aucune fonction de ce fichier n'attend HTTP.
 *
 * Les durees sont des unsigned long en millisecondes, comparees en
 * arithmetique non signee via VpnUtil_MonotonicMs(). Aucune cle API n'est
 * journalisee ni exposee dans un message.
 */

#include "vpn_core.h"
#include "vpn_bridge.h"
#include "vpn_net.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

/* Chemin physique maximal construit par VpnCoreDatabasePath(). */
#define VPN_CORE_PATH_MAX 4096

/* Fenetre unsigned utilisee pour savoir si retryTime est encore dans le futur. */
#define VPN_CORE_RETRY_WINDOW ((unsigned long)0 - VPN_CORE_RETRY_MS)

/* Nombre de resultats traites par appel a VpnNet_Poll(). */
#define VPN_CORE_RESULT_BATCH 8

/* ------------------------------------------------------------------------
 * Etat par slot
 * ---------------------------------------------------------------------- */

typedef struct {
    unsigned long id;       /* identifiant unique envoye a VpnNet_Submit */
    unsigned long generation; /* generation du slot au moment de la requete */
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];
    int done;               /* verdict local ou resultat recu */
    int blocked;            /* verdict Blocked, local ou distant */
    int blacklist;          /* blocage par la liste noire locale */
    int exempt;             /* exemption appliquee sans requete */
    VpnVerdict verdict;
    int refresh;            /* force un appel API, ignore le cache */
    int began;              /* minuterie de grace armee */
    unsigned long beginTime;
    unsigned long retryTime;
    int retryPending;
} VpnCorePending;

typedef struct {
    unsigned long id;
    unsigned long generation;
    int requester;          /* slot joueur, ou negatif pour la console */
    char guid[VPNUTIL_NGUID_LEN + 1];
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];
    unsigned long began;
} VpnCoreInspection;

/*
 * Association resultat/slot :
 *   - g_nextId est monotone et n'est jamais remis a zero par VPN_Init ni
 *     VPN_Shutdown ; un identifiant n'est donc pas reutilise en pratique.
 *   - Un resultat n'est applique que si son id et son adresse canonique
 *     correspondent au pending courant, et si la generation memorisee dans
 *     ce pending est encore celle du slot.
 *   - Une deconnexion annule la requete, remet le pending a zero et incremente
 *     la generation du slot. Un ancien resultat ne peut donc pas etre attribue
 *     a un nouveau joueur qui reutilise le meme numero de slot.
 *   - Les inspections suivent le meme modele : id, generation, NGUID et IP
 *     sont verifies avant d'envoyer une reponse differee.
 */
static VpnCorePending g_pending[VPN_CORE_MAX_SLOTS];
static VpnCoreInspection g_inspections[VPN_CORE_INSPECTION_SLOTS];

static unsigned long g_slotGeneration[VPN_CORE_MAX_SLOTS];
static unsigned long g_consoleGeneration;
static unsigned long g_nextId;

static char g_key1[VPN_CORE_CVAR_MAX];
static char g_key2[VPN_CORE_CVAR_MAX];
static char g_policyPath[VPN_CORE_CVAR_MAX];
static char g_databaseError[VPN_CORE_ERROR_MAX];

static unsigned long g_policyGeneration;
static unsigned long g_lastConfigure;
static unsigned long g_lastSlotPass;
static int g_slotPassReady;
static int g_configured;
static int g_policyConfigured;
static int g_enabled;
static int g_maxLevel;
static int g_workerStarted;

/* ------------------------------------------------------------------------
 * Helpers de base
 * ---------------------------------------------------------------------- */

static unsigned long VpnCoreNextGeneration(unsigned long value)
{
    ++value;
    if (value == 0) ++value;
    return value;
}

static int VpnCoreValidSlot(int n)
{
    return n >= 0 && n < VPN_CORE_MAX_SLOTS;
}

static int VpnCoreState(int n)
{
    if (!VpnCoreValidSlot(n)) return 0;
    return VPN_GClientState(n);
}

static int VpnCoreActive(int n)
{
    return VpnCoreState(n) >= 2;
}

static int VpnCoreMaxSlots(void)
{
    int max = VPN_GMaxClients();
    if (max < 0) max = 0;
    if (max > VPN_CORE_MAX_SLOTS) max = VPN_CORE_MAX_SLOTS;
    return max;
}

static void VpnCoreCvarString(const char *name, char *buf, int size)
{
    if (!buf || size <= 0) return;
    buf[0] = 0;
    VPN_GCvarString(name, buf, size);
    buf[size - 1] = 0;
}

static int VpnCoreCvarInt(const char *name)
{
    char buf[VPN_CORE_CVAR_MAX];
    VpnCoreCvarString(name, buf, (int)sizeof(buf));
    return atoi(buf);
}

static int VpnCoreKeyUsable(const char *key)
{
    size_t length;
    if (!key || !key[0]) return 0;
    length = strlen(key);
    return length <= (size_t)VPNNET_KEY_MAX;
}

static int VpnCoreProvidersReady(void)
{
    return g_workerStarted && g_enabled &&
           (VpnCoreKeyUsable(g_key1) || VpnCoreKeyUsable(g_key2));
}

static void VpnCoreSetError(char *error, int errorSize, const char *message)
{
    VpnUtil_Copy(error, errorSize, message);
}

static int VpnCoreRawIp(int n, char *out, int outSize)
{
    if (!out || outSize <= 0) return 0;
    out[0] = 0;
    if (!VpnCoreValidSlot(n)) return 0;
    if (!VPN_GClientIp(n, out, outSize)) {
        out[0] = 0;
        return 0;
    }
    out[outSize - 1] = 0;
    return out[0] != 0;
}

static int VpnCoreClientIp(int n, char *out, int outSize)
{
    char raw[128];
    char canonical[VPNUTIL_ADDRESS_TEXT_MAX];

    if (!out || outSize <= 0) return 0;
    out[0] = 0;
    if (!VpnCoreRawIp(n, raw, (int)sizeof(raw))) return 0;
    if (!VpnUtil_NormalizeAddress(raw, canonical, (int)sizeof(canonical))) return 0;
    VpnUtil_Copy(out, outSize, canonical);
    return 1;
}

static int VpnCoreConfirmed(int n, char *guid, int guidSize, int *levelOut)
{
    char raw[64];
    char normalized[VPNUTIL_NGUID_LEN + 1];
    int level = 0;

    if (!VpnCoreActive(n)) return 0;
    raw[0] = 0;
    if (!VPN_GClientIdentity(n, raw, (int)sizeof(raw), &level)) return 0;
    raw[sizeof(raw) - 1] = 0;
    if (!VpnUtil_NormalizeNguid(raw, normalized, (int)sizeof(normalized))) return 0;
    if (guid && guidSize > 0) VpnUtil_Copy(guid, guidSize, normalized);
    if (levelOut) *levelOut = level;
    return 1;
}

static int VpnCoreExempt(int n)
{
    char guid[VPNUTIL_NGUID_LEN + 1];
    int level = 0;

    if (!VpnCoreConfirmed(n, guid, (int)sizeof(guid), &level)) return 0;
    return level > g_maxLevel || VpnDb_ContainsGuid(guid);
}

static VpnDbDecision VpnCoreLookupDecision(const char *ip)
{
    unsigned int address;
    if (!VpnUtil_ParseIpv4(ip, &address)) return VPN_DB_DECISION_NONE;
    return VpnDb_LookupIp(address);
}

static void VpnCoreForgetRequest(VpnCorePending *p)
{
    if (!p) return;
    if (p->id != 0) VpnNet_Cancel(p->id);
    p->id = 0;
}

static void VpnCoreResetInspection(VpnCoreInspection *request)
{
    if (request) memset(request, 0, sizeof(*request));
}

static void VpnCoreForgetInspection(VpnCoreInspection *request)
{
    if (!request) return;
    if (request->id != 0) VpnNet_Cancel(request->id);
    memset(request, 0, sizeof(*request));
}

static unsigned long VpnCoreNextId(void)
{
    ++g_nextId;
    if (g_nextId == 0) ++g_nextId;
    return g_nextId;
}

/* ------------------------------------------------------------------------
 * Messages et journaux
 * ---------------------------------------------------------------------- */

static void VpnCoreLogDatabaseError(void)
{
    char message[VPN_CORE_ERROR_MAX + 32];
    VpnUtil_Copy(message, (int)sizeof(message), "[vpnGuard] ");
    VpnUtil_Append(message, (int)sizeof(message), g_databaseError);
    VpnUtil_Append(message, (int)sizeof(message), "\n");
    VPN_GPrint(message);
}

static void VpnCoreLogLookupUnavailable(int clientNum)
{
    char message[128];
    VpnUtil_Copy(message, (int)sizeof(message), "[vpnGuard] Client ");
    VpnUtil_AppendInt(message, (int)sizeof(message), clientNum);
    VpnUtil_Append(message, (int)sizeof(message),
                   ": lookup unavailable; connection retained.\n");
    VPN_GPrint(message);
}

static void VpnCoreLogDrop(int clientNum, int blacklist)
{
    char message[160];
    VpnUtil_Copy(message, (int)sizeof(message), "[vpnGuard] Client ");
    VpnUtil_AppendInt(message, (int)sizeof(message), clientNum);
    VpnUtil_Append(message, (int)sizeof(message), ": ");
    VpnUtil_Append(message, (int)sizeof(message),
                   blacklist ? "IP blacklist match" : "VPN/proxy detected");
    VpnUtil_Append(message, (int)sizeof(message), "; disconnecting.\n");
    VPN_GPrint(message);
}

static void VpnCoreInspectionReply(int requester, const char *ip,
                                   const char *decision)
{
    char message[256];
    VpnUtil_Copy(message, (int)sizeof(message), "^gvpn-check: ^7");
    VpnUtil_Append(message, (int)sizeof(message), ip);
    VpnUtil_Append(message, (int)sizeof(message), " ^9- ^7");
    VpnUtil_Append(message, (int)sizeof(message), decision);
    VpnUtil_Append(message, (int)sizeof(message), "\n");
    VPN_GReply(requester, message);
}

/* ------------------------------------------------------------------------
 * Resolution du chemin de base
 * ---------------------------------------------------------------------- */

static int VpnCorePathAppend(char *dst, int size, const char *part)
{
    int length;
    int partLength;

    length = (int)strlen(dst);
    partLength = (int)strlen(part);
    if (length + 1 + partLength >= size) return 0;
    dst[length] = '/';
    memcpy(dst + length + 1, part, (size_t)partLength + 1);
    return 1;
}

static int VpnCoreDirectory(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) return (st.st_mode & S_IFDIR) != 0;
#ifdef _WIN32
    return _mkdir(path) == 0;
#else
    return mkdir(path, 0755) == 0;
#endif
}

static int VpnCoreComponent(const char *value)
{
    int i;
    char c;

    if (!value || !value[0]) return 0;
    if (strcmp(value, ".") == 0 || strcmp(value, "..") == 0) return 0;
    for (i = 0; value[i]; ++i) {
        c = value[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return 0;
    }
    return 1;
}

static int VpnCoreDatabasePath(const char *relative, char *out, int outSize)
{
    char home[VPN_CORE_CVAR_MAX];
    char game[VPN_CORE_CVAR_MAX];
    char work[VPNUTIL_PATH_MAX + 1];
    char *part;
    char *slash;
    const char *mod;

    if (!out || outSize <= 0) return 0;
    out[0] = 0;
    if (!relative || !relative[0]) return 0;
    if (strlen(relative) > (size_t)VPNUTIL_PATH_MAX) return 0;
    VpnUtil_Copy(work, (int)sizeof(work), relative);

    VpnCoreCvarString("fs_homepath", home, (int)sizeof(home));
    VpnCoreCvarString("fs_game", game, (int)sizeof(game));
    mod = game[0] ? game : "etmain";
    if (!home[0] || !VpnCoreComponent(mod)) return 0;

    VpnUtil_Copy(out, outSize, home);
    if (!VpnCorePathAppend(out, outSize, mod)) return 0;
    if (!VpnCoreDirectory(out)) return 0;

    part = work;
    while (*part) {
        slash = strchr(part, '/');
        if (slash) {
            if (slash[1] == '\0') return 0;
            *slash = '\0';
        }
        if (!VpnCoreComponent(part)) return 0;
        if (!VpnCorePathAppend(out, outSize, part)) return 0;
        if (slash) {
            if (!VpnCoreDirectory(out)) return 0;
            part = slash + 1;
        } else {
            break;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------------
 * Configuration et soumission
 * ---------------------------------------------------------------------- */

static void VpnCoreQueue(int n, unsigned long now)
{
    VpnCorePending *p;
    VpnDbDecision decision;
    unsigned long id;

    if (!VpnCoreValidSlot(n)) return;
    p = &g_pending[n];
    if (!g_enabled || !p->ip[0] || p->done || p->id != 0) return;

    if (VpnCoreExempt(n)) {
        p->done = 1;
        p->exempt = 1;
        p->verdict = VPN_VERDICT_ALLOWED;
        return;
    }

    decision = VpnCoreLookupDecision(p->ip);
    if (decision != VPN_DB_DECISION_NONE) {
        p->done = 1;
        p->blacklist = decision == VPN_DB_DECISION_BLACKLIST;
        p->blocked = p->blacklist;
        p->verdict = p->blocked ? VPN_VERDICT_BLOCKED : VPN_VERDICT_ALLOWED;
        return;
    }

    if (!VpnCoreProvidersReady()) {
        p->done = 1;
        return;
    }

    if (p->retryPending) {
        if ((now - p->retryTime) > VPN_CORE_RETRY_WINDOW) return;
        p->retryPending = 0;
    }

    p->generation = g_slotGeneration[n];
    id = VpnCoreNextId();
    if (VpnNet_Submit(id, p->ip, g_key1, g_key2, p->refresh)) {
        p->id = id;
        p->retryTime = 0;
    } else {
        p->retryPending = 1;
        p->retryTime = now + VPN_CORE_RETRY_MS;
        if (p->retryTime == 0) p->retryTime = 1;
    }
}

static void VpnCore_Configure(void)
{
    char dbPath[VPN_CORE_CVAR_MAX];
    char key1[VPN_CORE_CVAR_MAX];
    char key2[VPN_CORE_CVAR_MAX];
    char physical[VPN_CORE_PATH_MAX];
    int wanted;
    int level;
    int threshold;
    int max;
    int i;

    VpnCoreCvarString("g_vpnGuardDBPath", dbPath, (int)sizeof(dbPath));
    if (!g_policyConfigured || strcmp(g_policyPath, dbPath) != 0) {
        VpnDb_Close();
        VpnUtil_Copy(g_policyPath, (int)sizeof(g_policyPath), dbPath);
        g_policyConfigured = 1;
        g_databaseError[0] = 0;
        if (g_policyPath[0]) {
            if (!VpnCoreDatabasePath(g_policyPath, physical,
                                     (int)sizeof(physical))) {
                VpnUtil_Copy(g_databaseError, (int)sizeof(g_databaseError),
                             "Invalid or inaccessible VPN database path; use a path relative to the mod directory.");
            } else {
                VpnDb_Open(physical, g_databaseError,
                           (int)sizeof(g_databaseError));
            }
            if (g_databaseError[0]) VpnCoreLogDatabaseError();
        }
    }

    wanted = VpnCoreCvarInt("g_vpnGuardEnabled") > 0;
    level = VpnCoreCvarInt("g_vpnGuardMaxLevel");
    threshold = level < 0 ? 0 : level;
    VpnCoreCvarString("g_vpnGuardApiKey1", key1, (int)sizeof(key1));
    VpnCoreCvarString("g_vpnGuardApiKey2", key2, (int)sizeof(key2));

    if (g_configured && wanted == g_enabled && threshold == g_maxLevel &&
        g_policyGeneration == VpnDb_Revision() &&
        strcmp(g_key1, key1) == 0 && strcmp(g_key2, key2) == 0)
        return;

    g_enabled = wanted;
    g_maxLevel = threshold;
    VpnUtil_Copy(g_key1, (int)sizeof(g_key1), key1);
    VpnUtil_Copy(g_key2, (int)sizeof(g_key2), key2);
    g_configured = 1;
    g_policyGeneration = VpnDb_Revision();

    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i)
        VpnCoreForgetInspection(&g_inspections[i]);

    max = VpnCoreMaxSlots();
    for (i = 0; i < VPN_CORE_MAX_SLOTS; ++i) {
        VpnCoreForgetRequest(&g_pending[i]);
        memset(&g_pending[i], 0, sizeof(g_pending[i]));
        g_pending[i].generation = g_slotGeneration[i];
        if (i < max && VpnCoreActive(i))
            VpnCoreClientIp(i, g_pending[i].ip,
                            (int)sizeof(g_pending[i].ip));
    }

    if (g_enabled && !g_workerStarted) {
        VPN_GPrint("[vpnGuard] Online lookups are unavailable on this server platform.\n");
    } else if (g_enabled && !VpnCoreKeyUsable(g_key1) &&
               !VpnCoreKeyUsable(g_key2)) {
        VPN_GPrint("[vpnGuard] No API key configured; only local policy rules are active.\n");
    }
}

/* ------------------------------------------------------------------------
 * Inspections !vpn-check
 * ---------------------------------------------------------------------- */

static int VpnCoreInspectionAuthorized(int requester, char *identity,
                                       int identitySize)
{
    char guid[VPNUTIL_NGUID_LEN + 1];

    if (identity && identitySize > 0) identity[0] = 0;
    if (requester < 0) return 1;
    if (!VpnCoreValidSlot(requester)) return 0;
    if (!VpnCoreConfirmed(requester, guid, (int)sizeof(guid), NULL)) return 0;
    if (VpnCoreState(requester) != 3) return 0;
    if (!VPN_GAdminAllowed(requester, "vpn-check")) return 0;
    if (identity && identitySize > 0)
        VpnUtil_Copy(identity, identitySize, guid);
    return 1;
}

static int VpnCoreInspectionCurrent(const VpnCoreInspection *request)
{
    if (!request || request->id == 0) return 0;
    if (request->requester < 0)
        return request->generation == g_consoleGeneration;
    if (!VpnCoreValidSlot(request->requester)) return 0;
    return request->generation == g_slotGeneration[request->requester];
}

static void VpnCoreCheckInspectionTimeouts(unsigned long now)
{
    int i;
    char guid[VPNUTIL_NGUID_LEN + 1];
    VpnCoreInspection *request;

    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i) {
        request = &g_inspections[i];
        if (request->id == 0) continue;
        guid[0] = 0;
        if (!VpnCoreInspectionCurrent(request) ||
            !VpnCoreInspectionAuthorized(request->requester, guid,
                                         (int)sizeof(guid)) ||
            strcmp(guid, request->guid) != 0) {
            VpnCoreForgetInspection(request);
            continue;
        }
        if ((now - request->began) >= VPN_CORE_INSPECTION_TIMEOUT_MS) {
            VpnCoreInspectionReply(request->requester, request->ip,
                                   "check timed out; no decision was made.");
            VpnCoreForgetInspection(request);
        }
    }
}

static void VpnCoreHandleResult(const VpnNetResult *result)
{
    int i;
    int n;
    char guid[VPNUTIL_NGUID_LEN + 1];
    VpnCoreInspection *request;
    VpnCorePending *p;

    if (!result) return;

    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i) {
        request = &g_inspections[i];
        if (request->id == 0 || request->id != result->id ||
            strcmp(request->ip, result->ip) != 0)
            continue;
        if (!VpnCoreInspectionCurrent(request)) {
            VpnCoreResetInspection(request);
            break;
        }
        guid[0] = 0;
        if (VpnCoreInspectionAuthorized(request->requester, guid,
                                        (int)sizeof(guid)) &&
            strcmp(guid, request->guid) == 0) {
            if (result->verdict == VPN_VERDICT_ALLOWED) {
                VpnCoreInspectionReply(request->requester, request->ip,
                                       "online providers report allowed.");
            } else if (result->verdict == VPN_VERDICT_BLOCKED) {
                VpnCoreInspectionReply(request->requester, request->ip,
                                       "online providers report VPN/proxy.");
            } else {
                VpnCoreInspectionReply(request->requester, request->ip,
                                       "provider unavailable; no decision was made.");
            }
        }
        VpnCoreResetInspection(request);
        break;
    }

    for (n = 0; n < VPN_CORE_MAX_SLOTS; ++n) {
        p = &g_pending[n];
        if (p->id == 0 || p->id != result->id ||
            strcmp(p->ip, result->ip) != 0)
            continue;
        if (p->generation != g_slotGeneration[n]) break;
        p->done = 1;
        p->verdict = result->verdict;
        p->blocked = result->verdict == VPN_VERDICT_BLOCKED;
        if (result->verdict == VPN_VERDICT_UNKNOWN)
            VpnCoreLogLookupUnavailable(n);
        break;
    }
}

static void VpnCoreClientDisconnect(int clientNum)
{
    if (!VpnCoreValidSlot(clientNum)) return;
    VpnCoreForgetRequest(&g_pending[clientNum]);
    memset(&g_pending[clientNum], 0, sizeof(g_pending[clientNum]));
    g_slotGeneration[clientNum] =
        VpnCoreNextGeneration(g_slotGeneration[clientNum]);
    VpnCoreForgetInspection(&g_inspections[clientNum]);
}

/* ------------------------------------------------------------------------
 * API du coeur
 * ---------------------------------------------------------------------- */

VpnCoreStatus VpnCore_Status(void)
{
    VpnCoreStatus result;
    VpnCorePending *p;
    int n;
    int max;

    VpnCore_Configure();
    memset(&result, 0, sizeof(result));
    result.available = g_workerStarted;
    result.enabled = g_enabled;
    result.provider1 = VpnCoreKeyUsable(g_key1);
    result.provider2 = VpnCoreKeyUsable(g_key2);
    result.maxLevel = g_maxLevel;
    result.db = VpnDb_Counts();
    VpnUtil_Copy(result.databaseError, (int)sizeof(result.databaseError),
                 g_databaseError);

    max = VpnCoreMaxSlots();
    for (n = 0; n < max; ++n) {
        if (VpnCoreState(n) == 0) continue;
        p = &g_pending[n];
        if (!VpnCoreActive(n) || !p->ip[0]) {
            ++result.skipped;
        } else if (VpnCoreExempt(n)) {
            ++result.exempt;
        } else if (!g_enabled) {
            continue;
        } else if (!p->done) {
            ++result.queued;
        } else if (p->blocked) {
            ++result.blocked;
        } else if (p->verdict == VPN_VERDICT_ALLOWED) {
            ++result.allowed;
        } else if (p->verdict == VPN_VERDICT_UNKNOWN) {
            ++result.unavailable;
        }
    }
    return result;
}

void VpnCore_SetEnabled(int enabled)
{
    VPN_GCvarSet("g_vpnGuardEnabled", enabled ? "1" : "0");
    VpnCore_Configure();
}

VpnCoreRecheck VpnCore_Recheck(int clientNum)
{
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];
    VpnDbDecision decision;
    unsigned int address;
    int state;

    VpnCore_Configure();
    if (!g_enabled) return VPN_CORE_RECHECK_DISABLED;
    if (!VpnCoreValidSlot(clientNum)) return VPN_CORE_RECHECK_DISCONNECTED;

    state = VpnCoreState(clientNum);
    if (state == 0 || state == 2) return VPN_CORE_RECHECK_DISCONNECTED;
    if (state == 1) return VPN_CORE_RECHECK_SKIPPED;
    if (!VpnCoreClientIp(clientNum, ip, (int)sizeof(ip)))
        return VPN_CORE_RECHECK_SKIPPED;
    if (VpnCoreExempt(clientNum)) return VPN_CORE_RECHECK_EXEMPT;

    decision = VPN_DB_DECISION_NONE;
    if (VpnUtil_ParseIpv4(ip, &address))
        decision = VpnDb_LookupIp(address);
    if (decision == VPN_DB_DECISION_NONE) {
        if (!g_workerStarted) return VPN_CORE_RECHECK_UNAVAILABLE;
        if (!VpnCoreKeyUsable(g_key1) && !VpnCoreKeyUsable(g_key2))
            return VPN_CORE_RECHECK_NO_PROVIDER;
    }

    VpnCoreForgetRequest(&g_pending[clientNum]);
    memset(&g_pending[clientNum], 0, sizeof(g_pending[clientNum]));
    g_pending[clientNum].generation = g_slotGeneration[clientNum];
    VpnUtil_Copy(g_pending[clientNum].ip,
                 (int)sizeof(g_pending[clientNum].ip), ip);
    g_pending[clientNum].refresh = 1;
    VpnCoreQueue(clientNum, VpnUtil_MonotonicMs());
    return VPN_CORE_RECHECK_QUEUED;
}

int VpnCore_ReloadPolicy(char *error, int errorSize)
{
    VpnCoreSetError(error, errorSize, "");
    VpnCore_Configure();

    if (!VpnDb_Counts().available) {
        g_policyConfigured = 0;
        VpnCore_Configure();
        if (g_databaseError[0]) {
            VpnCoreSetError(error, errorSize, g_databaseError);
        } else {
            VpnCoreSetError(error, errorSize,
                            "VPN policy database is disabled.");
        }
        if (!VpnDb_Counts().available) return 0;
    }

    VpnCoreSetError(error, errorSize, "");
    if (!VpnDb_Reload(g_databaseError, (int)sizeof(g_databaseError))) {
        VpnCoreSetError(error, errorSize, g_databaseError);
        return 0;
    }
    g_databaseError[0] = 0;
    VpnCore_Configure();
    return 1;
}

int VpnCore_RequestIpCheck(int requesterSlot, const char *rawIp,
                           char *error, int errorSize)
{
    char guid[VPNUTIL_NGUID_LEN + 1];
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];
    VpnDbDecision local;
    unsigned int address;
    VpnCoreInspection *request;
    unsigned long id;
    int index;

    VpnCoreSetError(error, errorSize, "");
    VpnCore_Configure();

    guid[0] = 0;
    if (!VpnCoreInspectionAuthorized(requesterSlot, guid,
                                     (int)sizeof(guid))) {
        VpnCoreSetError(error, errorSize,
                        "Confirmed NGUID and vpn-check permission are required.");
        return 0;
    }
    if (!g_enabled) {
        VpnCoreSetError(error, errorSize, "vpnGuard is disabled.");
        return 0;
    }
    if (!VpnUtil_NormalizeAddress(rawIp ? rawIp : "", ip,
                                  (int)sizeof(ip))) {
        VpnCoreSetError(error, errorSize,
                        "Use a public numeric IP address; local/private/reserved addresses are skipped.");
        return 0;
    }

    local = VPN_DB_DECISION_NONE;
    if (VpnUtil_ParseIpv4(ip, &address))
        local = VpnDb_LookupIp(address);
    if (local != VPN_DB_DECISION_NONE) {
        VpnCoreInspectionReply(requesterSlot, ip,
                               local == VPN_DB_DECISION_WHITELIST
                                   ? "allowed by IP whitelist."
                                   : "blocked by IP blacklist.");
        return 1;
    }

    if (!VpnCoreProvidersReady()) {
        VpnCoreSetError(error, errorSize,
                        "No online provider is available for this address.");
        return 0;
    }

    index = requesterSlot < 0 ? VPN_CORE_MAX_SLOTS : requesterSlot;
    if (index < 0 || index >= VPN_CORE_INSPECTION_SLOTS) {
        VpnCoreSetError(error, errorSize,
                        "Confirmed NGUID and vpn-check permission are required.");
        return 0;
    }
    request = &g_inspections[index];
    if (request->id != 0) {
        VpnCoreSetError(error, errorSize,
                        "An IP check is already pending for you.");
        return 0;
    }

    id = VpnCoreNextId();
    if (!VpnNet_Submit(id, ip, g_key1, g_key2, 1)) {
        VpnCoreSetError(error, errorSize,
                        "VPN checker queue is busy; try again shortly.");
        return 0;
    }

    request->id = id;
    request->generation = requesterSlot < 0
                              ? g_consoleGeneration
                              : g_slotGeneration[requesterSlot];
    request->requester = requesterSlot;
    VpnUtil_Copy(request->guid, (int)sizeof(request->guid), guid);
    VpnUtil_Copy(request->ip, (int)sizeof(request->ip), ip);
    request->began = VpnUtil_MonotonicMs();

    VpnCoreInspectionReply(requesterSlot, ip,
                           "fresh background check queued; this command does not disconnect a player.");
    return 1;
}

/* ------------------------------------------------------------------------
 * Cycle de vie
 * ---------------------------------------------------------------------- */

void VPN_Init(void)
{
    int i;

    for (i = 0; i < VPN_CORE_MAX_SLOTS; ++i)
        VpnCoreForgetRequest(&g_pending[i]);
    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i)
        VpnCoreForgetInspection(&g_inspections[i]);

    g_workerStarted = VpnNet_Start();

    for (i = 0; i < VPN_CORE_MAX_SLOTS; ++i) {
        memset(&g_pending[i], 0, sizeof(g_pending[i]));
        g_slotGeneration[i] =
            VpnCoreNextGeneration(g_slotGeneration[i]);
    }
    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i)
        memset(&g_inspections[i], 0, sizeof(g_inspections[i]));
    g_consoleGeneration = VpnCoreNextGeneration(g_consoleGeneration);

    VpnDb_Close();
    g_configured = 0;
    g_policyConfigured = 0;
    g_policyPath[0] = 0;
    g_databaseError[0] = 0;
    g_enabled = 0;
    g_maxLevel = 0;
    g_key1[0] = 0;
    g_key2[0] = 0;
    g_policyGeneration = 0;
    g_lastConfigure = 0;
    g_slotPassReady = 0;
    g_lastSlotPass = 0;
}

void VPN_Shutdown(void)
{
    int i;

    VpnNet_Stop();
    VpnDb_Close();

    for (i = 0; i < VPN_CORE_MAX_SLOTS; ++i) {
        memset(&g_pending[i], 0, sizeof(g_pending[i]));
        g_slotGeneration[i] =
            VpnCoreNextGeneration(g_slotGeneration[i]);
    }
    for (i = 0; i < VPN_CORE_INSPECTION_SLOTS; ++i)
        memset(&g_inspections[i], 0, sizeof(g_inspections[i]));
    g_consoleGeneration = VpnCoreNextGeneration(g_consoleGeneration);

    g_workerStarted = 0;
    g_configured = 0;
    g_policyConfigured = 0;
    g_policyPath[0] = 0;
    g_databaseError[0] = 0;
    g_enabled = 0;
    g_maxLevel = 0;
    g_key1[0] = 0;
    g_key2[0] = 0;
    g_policyGeneration = 0;
    g_lastConfigure = 0;
    g_slotPassReady = 0;
    g_lastSlotPass = 0;
}

/* ------------------------------------------------------------------------
 * Evenements du jeu
 * ---------------------------------------------------------------------- */

void VPN_ClientConnect(int clientNum, const char *ip, int isBot)
{
    if (!VpnCoreValidSlot(clientNum)) return;
    VpnCoreClientDisconnect(clientNum);
    if (isBot || VpnCoreState(clientNum) == 1) return;

    VpnCore_Configure();
    g_pending[clientNum].generation = g_slotGeneration[clientNum];
    VpnUtil_NormalizeAddress(ip ? ip : "", g_pending[clientNum].ip,
                             (int)sizeof(g_pending[clientNum].ip));
    VpnCoreQueue(clientNum, VpnUtil_MonotonicMs());
}

void VPN_ClientDisconnect(int clientNum)
{
    VpnCoreClientDisconnect(clientNum);
}

void VPN_Frame(void)
{
    unsigned long now;
    VpnNetResult results[VPN_CORE_RESULT_BATCH];
    VpnCorePending *p;
    char currentIp[VPNUTIL_ADDRESS_TEXT_MAX];
    char rawIp[128];
    char reason[VPN_CORE_CVAR_MAX];
    int count;
    int i;
    int n;
    int max;

    now = VpnUtil_MonotonicMs();
    if (!g_configured ||
        (now - g_lastConfigure) >= VPN_CORE_CONFIGURE_INTERVAL_MS) {
        VpnCore_Configure();
        g_lastConfigure = now;
    }
    if (!g_enabled) return;

    for (;;) {
        count = VpnNet_Poll(results, VPN_CORE_RESULT_BATCH);
        if (count <= 0) break;
        for (i = 0; i < count; ++i)
            VpnCoreHandleResult(&results[i]);
    }

    VpnCoreCheckInspectionTimeouts(now);

    if (!g_slotPassReady ||
        (now - g_lastSlotPass) >= VPN_CORE_CONFIGURE_INTERVAL_MS) {
        g_slotPassReady = 1;
        g_lastSlotPass = now;

        max = VpnCoreMaxSlots();
        for (n = 0; n < max; ++n) {
            p = &g_pending[n];
            if (!VpnCoreActive(n)) {
                VpnCoreClientDisconnect(n);
                continue;
            }

            if (!p->ip[0]) {
                if (VpnCoreClientIp(n, currentIp,
                                    (int)sizeof(currentIp))) {
                    VpnUtil_Copy(p->ip, (int)sizeof(p->ip), currentIp);
                    p->generation = g_slotGeneration[n];
                }
            } else if (!VpnCoreClientIp(n, currentIp,
                                        (int)sizeof(currentIp)) ||
                       strcmp(currentIp, p->ip) != 0) {
                if (VpnCoreRawIp(n, rawIp, (int)sizeof(rawIp)))
                    VPN_ClientConnect(n, rawIp, 0);
                else
                    VPN_ClientConnect(n, "", 0);
                continue;
            }

            if (VpnCoreExempt(n)) {
                VpnCoreForgetRequest(p);
                p->blocked = 0;
                p->exempt = 1;
                p->done = 1;
                p->verdict = VPN_VERDICT_ALLOWED;
                continue;
            }

            if (p->exempt) {
                VpnUtil_Copy(currentIp, (int)sizeof(currentIp), p->ip);
                memset(p, 0, sizeof(*p));
                VpnUtil_Copy(p->ip, (int)sizeof(p->ip), currentIp);
                p->generation = g_slotGeneration[n];
            }

            VpnCoreQueue(n, now);
            if (!p->blocked) continue;

            if (VpnCoreState(n) != 3) continue;
            if (!p->began) {
                p->began = 1;
                p->beginTime = now;
            }
            if (!VpnCoreConfirmed(n, NULL, 0, NULL) &&
                (now - p->beginTime) < VPN_CORE_AUTH_GRACE_MS)
                continue;

            if (VpnCoreExempt(n)) {
                VpnCoreForgetRequest(p);
                p->blocked = 0;
                p->exempt = 1;
                p->done = 1;
                p->verdict = VPN_VERDICT_ALLOWED;
                continue;
            }

            VpnCoreCvarString(p->blacklist
                                  ? "g_vpnGuardBanMessageBlacklist"
                                  : "g_vpnGuardBanMessageVPN",
                              reason, (int)sizeof(reason));
            if (!reason[0]) {
                VpnUtil_Copy(reason, (int)sizeof(reason),
                             p->blacklist
                                 ? "This address is blocked by the server's VPN policy."
                                 : "VPN/proxy connections are not allowed on this server.");
            }

            p->blocked = 0;
            VpnCoreLogDrop(n, p->blacklist);
            VPN_GDrop(n, reason);
        }
    }
}
