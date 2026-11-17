/*
 * vpnguard/vpn_net.c
 *
 * Service de verification en arriere-plan : un thread worker unique, une
 * file bornee, un cache LRU et une annulation cooperative.
 *
 * Threads et verrouillage :
 *   - un seul mutex (g_netLock) protege la file, le cache, les resultats,
 *     l'id actif et l'etat d'arret ;
 *   - le worker relache ce mutex avant VpnHttp_Get et VpnJson_Parse : il
 *     ne le tient jamais pendant un appel reseau ou le parseur ;
 *   - le seul etat partage hors mutex est VpnNetCancel.requested, lu en
 *     boucle par le transport et ecrit par VpnNet_Cancel sous mutex.
 *
 * Aucune dependance au jeu : aucun appel trap_* ni VPN_G* n'est fait ici,
 * et aucun appel de ce type n'est fait depuis le worker.
 *
 * Les cles API sont copiees dans la file (tampons fixes) par VpnNet_Submit,
 * puis dans l'etat du worker. Elles ne figurent ni dans VpnNetResult, ni
 * dans un diagnostic, ni dans un journal. La cle de cache les contient
 * (longueur + contenu) mais n'est jamais renvoyee.
 *
 * Le worker utilise la pile par defaut de la plateforme. Le handshake TLS de
 * libcurl s'execute dans ce thread et sa consommation depend du moteur TLS
 * installe ; imposer une taille fixe n'apporterait aucune garantie.
 */
#if defined(__linux__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "vpn_net.h"

#include <stddef.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <pthread.h>
#include <signal.h>
#include <sys/time.h>
#include <time.h>
#endif

/* Relecture periodique de l'etat d'arret : Stop reveille explicitement,
 * ce delai n'est qu'un filet de securite. */
#define VPNNET_WAKE_TIMEOUT_MS 1000UL

/* Cle de cache : ip + "|" + len1 + ":" + key1 + len2 + ":" + key2.
 * 64 (ip) + 2 + 3 + 3 + 256 + 256 + marges = moins de 640 octets. */
#define VPNNET_CACHE_KEY_MAX 640

/* ------------------------------------------------------------------ */
/* Annulation cooperative (commun a toutes les plateformes)           */
/* ------------------------------------------------------------------ */

void VpnNet_CancelInit(VpnNetCancel *cancel)
{
    if (cancel) {
        cancel->requested = 0;
    }
}

void VpnNet_CancelRequest(VpnNetCancel *cancel)
{
    if (cancel) {
        cancel->requested = 1;
    }
}

int VpnNet_CancelRequested(const VpnNetCancel *cancel)
{
    return cancel && cancel->requested;
}

/* ------------------------------------------------------------------ */
/* Plateformes supportees                                             */
/* ------------------------------------------------------------------ */

#if defined(_WIN32) || defined(__linux__)

typedef struct {
    unsigned long id;
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];
    char keyVpnApi[VPNNET_KEY_MAX + 1];
    char keyIpApi[VPNNET_KEY_MAX + 1];
    int hasKeyVpnApi;
    int hasKeyIpApi;
    int refresh;
} VpnNetRequest;

typedef struct {
    int used;
    char key[VPNNET_CACHE_KEY_MAX];
    VpnVerdict verdict;
    unsigned long expires;
    unsigned long stamp;
} VpnNetCacheEntry;

/* Gros tampons du worker : jamais sur la pile du thread. */
typedef struct {
    char body[VPNNET_BODY_BUFFER];
    char path[VPNNET_PATH_MAX];
} VpnNetWorker;

typedef struct {
    int started;
    int stopping;
    int active;
    unsigned long activeId;
    VpnNetCancel cancel;
    VpnNetRequest queue[VPNNET_QUEUE_MAX];
    int queueCount;
    VpnNetResult results[VPNNET_QUEUE_MAX];
    int resultCount;
    VpnNetCacheEntry cache[VPNNET_CACHE_MAX];
    unsigned long cacheClock;
    int signalMaskOk;
#if defined(_WIN32)
    HANDLE thread;
    HANDLE wakeEvent;
#else
    pthread_t thread;
#endif
    VpnNetWorker worker;
} VpnNetState;

static VpnNetState g_net;

#if defined(_WIN32)
static CRITICAL_SECTION g_netLock;
static int g_netLockInit = 0;
#else
static pthread_mutex_t g_netLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_netCond = PTHREAD_COND_INITIALIZER;
#endif

static void VpnNetLock(void)
{
#if defined(_WIN32)
    EnterCriticalSection(&g_netLock);
#else
    (void)pthread_mutex_lock(&g_netLock);
#endif
}

static void VpnNetUnlock(void)
{
#if defined(_WIN32)
    LeaveCriticalSection(&g_netLock);
#else
    (void)pthread_mutex_unlock(&g_netLock);
#endif
}

static void VpnNetWakeOne(void)
{
#if defined(_WIN32)
    if (g_net.wakeEvent) {
        SetEvent(g_net.wakeEvent);
    }
#else
    (void)pthread_cond_signal(&g_netCond);
#endif
}

static void VpnNetWakeAll(void)
{
#if defined(_WIN32)
    if (g_net.wakeEvent) {
        SetEvent(g_net.wakeEvent);
    }
#else
    (void)pthread_cond_broadcast(&g_netCond);
#endif
}

/* Appelee avec le mutex tenu ; retourne avec le mutex tenu. */
static void VpnNetWaitForWork(void)
{
#if defined(_WIN32)
    LeaveCriticalSection(&g_netLock);
    (void)WaitForSingleObject(g_net.wakeEvent, (DWORD)VPNNET_WAKE_TIMEOUT_MS);
    EnterCriticalSection(&g_netLock);
#else
    struct timeval tv;
    struct timespec ts;

    if (gettimeofday(&tv, NULL) == 0) {
        ts.tv_sec = tv.tv_sec + (time_t)(VPNNET_WAKE_TIMEOUT_MS / 1000UL);
        ts.tv_nsec = (long)(tv.tv_usec * 1000L);
        (void)pthread_cond_timedwait(&g_netCond, &g_netLock, &ts);
    } else {
        (void)pthread_cond_wait(&g_netCond, &g_netLock);
    }
#endif
}

/* ------------------------------------------------------------------ */
/* Cache                                                              */
/* ------------------------------------------------------------------ */

/* now < expires, en arithmetique non signee (TTL tres inferieur a 2^31). */
static int VpnNetCacheValid(const VpnNetCacheEntry *entry, unsigned long now)
{
    unsigned long delta;

    if (!entry->used) {
        return 0;
    }
    delta = now - entry->expires;
    return delta > 0x7FFFFFFFUL;
}

static void VpnNetBuildCacheKey(const VpnNetRequest *request,
                                char *out, int outSize)
{
    int lengthVpnApi;
    int lengthIpApi;

    lengthVpnApi = (int)strlen(request->keyVpnApi);
    lengthIpApi = (int)strlen(request->keyIpApi);
    VpnUtil_Copy(out, outSize, request->ip);
    VpnUtil_Append(out, outSize, "|");
    VpnUtil_AppendInt(out, outSize, lengthVpnApi);
    VpnUtil_Append(out, outSize, ":");
    VpnUtil_Append(out, outSize, request->keyVpnApi);
    VpnUtil_AppendInt(out, outSize, lengthIpApi);
    VpnUtil_Append(out, outSize, ":");
    VpnUtil_Append(out, outSize, request->keyIpApi);
}

/* Appelee avec le mutex tenu. Purge les entrees expirees rencontrees. */
static VpnNetCacheEntry *VpnNetCacheFind(const char *key, unsigned long now)
{
    VpnNetCacheEntry *entry;
    int i;

    for (i = 0; i < VPNNET_CACHE_MAX; ++i) {
        entry = &g_net.cache[i];
        if (!entry->used) {
            continue;
        }
        if (!VpnNetCacheValid(entry, now)) {
            entry->used = 0;
            continue;
        }
        if (strcmp(entry->key, key) == 0) {
            return entry;
        }
    }
    return NULL;
}

/* Appelee avec le mutex tenu. Reutilise la meme cle si elle existe, sinon
 * une entree libre/expiree, sinon la plus ancienne estampille (LRU). */
static void VpnNetCacheStore(const char *key, VpnVerdict verdict,
                             unsigned long now)
{
    VpnNetCacheEntry *entry;
    int i;
    int slot = -1;
    unsigned long oldest = 0UL;

    for (i = 0; i < VPNNET_CACHE_MAX; ++i) {
        entry = &g_net.cache[i];
        if (entry->used && strcmp(entry->key, key) == 0) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        for (i = 0; i < VPNNET_CACHE_MAX; ++i) {
            entry = &g_net.cache[i];
            if (!entry->used || !VpnNetCacheValid(entry, now)) {
                slot = i;
                break;
            }
            if (slot < 0 || entry->stamp < oldest) {
                oldest = entry->stamp;
                slot = i;
            }
        }
    }
    if (slot < 0) {
        slot = 0;
    }
    entry = &g_net.cache[slot];
    VpnUtil_Copy(entry->key, (int)sizeof(entry->key), key);
    entry->verdict = verdict;
    entry->expires = now +
        (verdict == VPN_VERDICT_UNKNOWN ? VPNNET_CACHE_UNKNOWN_MS
                                        : VPNNET_CACHE_TTL_MS);
    entry->stamp = ++g_net.cacheClock;
    entry->used = 1;
}

/* ------------------------------------------------------------------ */
/* File et resultats                                                  */
/* ------------------------------------------------------------------ */

/* Appelee avec le mutex tenu. */
static void VpnNetQueueRemoveLocked(unsigned long id)
{
    int i;
    int out = 0;

    for (i = 0; i < g_net.queueCount; ++i) {
        if (g_net.queue[i].id != id) {
            if (out != i) {
                g_net.queue[out] = g_net.queue[i];
            }
            ++out;
        }
    }
    g_net.queueCount = out;
}

/* Appelee avec le mutex tenu. */
static void VpnNetResultsRemoveLocked(unsigned long id)
{
    int i;
    int out = 0;

    for (i = 0; i < g_net.resultCount; ++i) {
        if (g_net.results[i].id != id) {
            if (out != i) {
                g_net.results[out] = g_net.results[i];
            }
            ++out;
        }
    }
    g_net.resultCount = out;
}

/* Appelee avec le mutex tenu. */
static void VpnNetPushResultLocked(unsigned long id, const char *ip,
                                   VpnVerdict verdict, const char *diagnostic)
{
    VpnNetResult *result;

    if (g_net.resultCount >= VPNNET_QUEUE_MAX) {
        return;
    }
    result = &g_net.results[g_net.resultCount];
    result->id = id;
    VpnUtil_Copy(result->ip, (int)sizeof(result->ip), ip);
    result->verdict = verdict;
    VpnUtil_Copy(result->diagnostic, (int)sizeof(result->diagnostic),
                 diagnostic ? diagnostic : "");
    ++g_net.resultCount;
}

/* ------------------------------------------------------------------ */
/* Cles, URL et fournisseurs                                          */
/* ------------------------------------------------------------------ */

/* Copie une cle utilisable. Une cle NULL, vide ou de plus de
 * VPNNET_KEY_MAX octets est traitee comme absente (jamais tronquee). */
static int VpnNetCopyKey(const char *source, char *destination,
                         int destinationSize)
{
    int length = 0;

    if (!destination || destinationSize <= 1) {
        return 0;
    }
    destination[0] = '\0';
    if (!source) {
        return 0;
    }
    while (source[length] != '\0' && length <= VPNNET_KEY_MAX) {
        ++length;
    }
    if (length == 0 || length > VPNNET_KEY_MAX) {
        return 0;
    }
    memcpy(destination, source, (size_t)length);
    destination[length] = '\0';
    return 1;
}

static void VpnNetBuildPath(int provider, const char *ip, const char *key,
                            char *path, int pathSize)
{
    char escapedIp[VPNUTIL_ADDRESS_TEXT_MAX * 3 + 1];
    char escapedKey[VPNNET_KEY_MAX * 3 + 1];

    VpnUtil_EscapeQuery(ip, escapedIp, (int)sizeof(escapedIp));
    VpnUtil_EscapeQuery(key, escapedKey, (int)sizeof(escapedKey));
    if (provider == 0) {
        VpnUtil_Copy(path, pathSize, "/api/");
        VpnUtil_Append(path, pathSize, escapedIp);
        VpnUtil_Append(path, pathSize, "?key=");
        VpnUtil_Append(path, pathSize, escapedKey);
    } else {
        VpnUtil_Copy(path, pathSize, "/?q=");
        VpnUtil_Append(path, pathSize, escapedIp);
        VpnUtil_Append(path, pathSize, "&key=");
        VpnUtil_Append(path, pathSize, escapedKey);
    }
}

static void VpnNetProviderDiagnostic(char *out, int outSize, int provider,
                                     const char *cause)
{
    VpnUtil_Copy(out, outSize,
                 provider == 0 ? "provider 1: " : "provider 2: ");
    if (cause && cause[0] != '\0') {
        VpnUtil_Append(out, outSize, cause);
    } else {
        VpnUtil_Append(out, outSize, "provider request failed");
    }
}

/* Ordre interne : 1 = vpnapi.io (objet "security"), 2 = api.ipapi.is
 * (booleens racine). Blocked arrete immediatement ; un seul Unknown rend
 * le verdict global Unknown. Aucune cle : "no API key configured". */
static VpnVerdict VpnNetQueryProviders(const VpnNetRequest *request,
                                       const VpnNetCancel *cancel,
                                       char *diagnostic, int diagnosticSize)
{
    int configured = 0;
    int complete = 1;
    int provider;
    char cause[VPNNET_DIAG_MAX];

    VpnUtil_Copy(diagnostic, diagnosticSize, "");
    for (provider = 0; provider < 2; ++provider) {
        const char *key;
        const char *host;
        int bodyLength = 0;
        int ok;
        VpnVerdict verdict;

        if (provider == 0) {
            if (!request->hasKeyVpnApi) {
                continue;
            }
            key = request->keyVpnApi;
            host = "vpnapi.io";
        } else {
            if (!request->hasKeyIpApi) {
                continue;
            }
            key = request->keyIpApi;
            host = "api.ipapi.is";
        }
        configured = 1;
        if (VpnNet_CancelRequested(cancel)) {
            VpnUtil_Copy(diagnostic, diagnosticSize, "request cancelled");
            return VPN_VERDICT_UNKNOWN;
        }
        VpnNetBuildPath(provider, request->ip, key, g_net.worker.path,
                        (int)sizeof(g_net.worker.path));
        VpnUtil_Copy(cause, (int)sizeof(cause), "");
        ok = VpnHttp_Get(host, g_net.worker.path, g_net.worker.body,
                         (int)sizeof(g_net.worker.body), &bodyLength,
                         cancel, cause, (int)sizeof(cause));
        if (!ok) {
            verdict = VPN_VERDICT_UNKNOWN;
            if (cause[0] == '\0') {
                VpnUtil_Copy(cause, (int)sizeof(cause),
                             "provider request failed");
            }
        } else {
            if (VpnNet_CancelRequested(cancel)) {
                VpnUtil_Copy(diagnostic, diagnosticSize, "request cancelled");
                return VPN_VERDICT_UNKNOWN;
            }
            verdict = VpnJson_Parse(provider == 0 ? VPN_PROVIDER_VPNAPI
                                                  : VPN_PROVIDER_IPAPI,
                                    g_net.worker.body, bodyLength,
                                    cause, (int)sizeof(cause));
        }
        if (verdict == VPN_VERDICT_BLOCKED) {
            VpnUtil_Copy(diagnostic, diagnosticSize, "");
            return VPN_VERDICT_BLOCKED;
        }
        if (verdict == VPN_VERDICT_UNKNOWN) {
            complete = 0;
            VpnNetProviderDiagnostic(diagnostic, diagnosticSize, provider,
                                     cause);
        }
    }
    if (!configured) {
        VpnUtil_Copy(diagnostic, diagnosticSize, "no API key configured");
        return VPN_VERDICT_UNKNOWN;
    }
    if (complete) {
        VpnUtil_Copy(diagnostic, diagnosticSize, "");
        return VPN_VERDICT_ALLOWED;
    }
    return VPN_VERDICT_UNKNOWN;
}

/* ------------------------------------------------------------------ */
/* Worker                                                             */
/* ------------------------------------------------------------------ */

static void VpnNetWorkerRun(void)
{
    int i;
#if defined(__linux__)
    sigset_t allSignals;
    int maskResult;
#endif

    g_net.signalMaskOk = 1;
#if defined(__linux__)
    if (sigfillset(&allSignals) != 0) {
        g_net.signalMaskOk = 0;
    } else {
        maskResult = pthread_sigmask(SIG_BLOCK, &allSignals, NULL);
        if (maskResult != 0) {
            g_net.signalMaskOk = 0;
        }
    }
#endif

    for (;;) {
        VpnNetRequest current;
        char cacheKey[VPNNET_CACHE_KEY_MAX];
        char diagnostic[VPNNET_DIAG_MAX];
        VpnVerdict verdict;
        VpnNetCacheEntry *cached;
        unsigned long now;

        VpnNetLock();
        while (!g_net.stopping && g_net.queueCount == 0) {
            VpnNetWaitForWork();
        }
        if (g_net.stopping) {
            VpnNetUnlock();
            break;
        }
        current = g_net.queue[0];
        for (i = 1; i < g_net.queueCount; ++i) {
            g_net.queue[i - 1] = g_net.queue[i];
        }
        --g_net.queueCount;

        VpnNetBuildCacheKey(&current, cacheKey, (int)sizeof(cacheKey));
        now = VpnUtil_MonotonicMs();
        if (!current.refresh) {
            cached = VpnNetCacheFind(cacheKey, now);
            if (cached) {
                cached->stamp = ++g_net.cacheClock;
                VpnNetPushResultLocked(current.id, current.ip, cached->verdict,
                                       cached->verdict == VPN_VERDICT_UNKNOWN
                                           ? "recent provider failure" : "");
                VpnNetUnlock();
                continue;
            }
        }

        /* Le drapeau est remis a zero dans la meme section critique que
         * l'activation de la requete suivante, jamais ailleurs. */
        g_net.active = 1;
        g_net.activeId = current.id;
        g_net.cancel.requested = 0;
        VpnNetUnlock();

        VpnUtil_Copy(diagnostic, (int)sizeof(diagnostic), "");
        if (!g_net.signalMaskOk) {
            verdict = VPN_VERDICT_UNKNOWN;
            VpnUtil_Copy(diagnostic, (int)sizeof(diagnostic),
                         "worker signal mask could not be initialized");
        } else {
            verdict = VpnNetQueryProviders(&current, &g_net.cancel,
                                           diagnostic, (int)sizeof(diagnostic));
        }

        VpnNetLock();
        if (!g_net.stopping && !VpnNet_CancelRequested(&g_net.cancel)) {
            VpnNetCacheStore(cacheKey, verdict, VpnUtil_MonotonicMs());
            VpnNetPushResultLocked(current.id, current.ip, verdict,
                                   diagnostic);
        }
        g_net.active = 0;
        g_net.activeId = 0;
        VpnNetUnlock();
    }
}

#if defined(_WIN32)
static DWORD WINAPI VpnNetThreadMain(LPVOID argument)
{
    (void)argument;
    VpnNetWorkerRun();
    return 0;
}
#else
static void *VpnNetThreadMain(void *argument)
{
    (void)argument;
    VpnNetWorkerRun();
    return NULL;
}
#endif

/* ------------------------------------------------------------------ */
/* API publique                                                       */
/* ------------------------------------------------------------------ */

int VpnNet_Start(void)
{
#if defined(_WIN32)
    DWORD threadId = 0;
#else
    int createResult;
#endif

    if (g_net.started) {
        return 1;
    }

#if defined(_WIN32)
    if (!g_netLockInit) {
        InitializeCriticalSection(&g_netLock);
        g_netLockInit = 1;
    }
    if (!g_net.wakeEvent) {
        g_net.wakeEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
        if (!g_net.wakeEvent) {
            return 0;
        }
    }
    ResetEvent(g_net.wakeEvent);
#endif

    VpnNetLock();
    g_net.stopping = 0;
    g_net.active = 0;
    g_net.activeId = 0;
    g_net.cancel.requested = 0;
    g_net.queueCount = 0;
    g_net.resultCount = 0;
    g_net.cacheClock = 0;
    g_net.signalMaskOk = 1;
    memset(g_net.queue, 0, sizeof(g_net.queue));
    memset(g_net.results, 0, sizeof(g_net.results));
    memset(g_net.cache, 0, sizeof(g_net.cache));
    memset(&g_net.worker, 0, sizeof(g_net.worker));
    VpnNetUnlock();

    (void)VpnHttp_Init();

#if defined(_WIN32)
    g_net.thread = CreateThread(NULL, 0, VpnNetThreadMain, NULL, 0,
                                &threadId);
    if (!g_net.thread) {
        VpnHttp_Shutdown();
        return 0;
    }
#else
    createResult = pthread_create(&g_net.thread, NULL, VpnNetThreadMain,
                                  NULL);
    if (createResult != 0) {
        VpnHttp_Shutdown();
        return 0;
    }
#endif

    g_net.started = 1;
    return 1;
}

void VpnNet_Stop(void)
{
    if (!g_net.started) {
        return;
    }

    VpnNetLock();
    g_net.stopping = 1;
    if (g_net.active) {
        VpnNet_CancelRequest(&g_net.cancel);
    }
    g_net.queueCount = 0;
    g_net.resultCount = 0;
    VpnNetUnlock();

    VpnNetWakeAll();

#if defined(_WIN32)
    if (g_net.thread) {
        if (WaitForSingleObject(g_net.thread, INFINITE) != WAIT_OBJECT_0) {
            return;
        }
        CloseHandle(g_net.thread);
        g_net.thread = NULL;
    }
#else
    if (pthread_join(g_net.thread, NULL) != 0) {
        return;
    }
#endif

    VpnNetLock();
    g_net.active = 0;
    g_net.activeId = 0;
    g_net.cancel.requested = 0;
    g_net.queueCount = 0;
    g_net.resultCount = 0;
    g_net.cacheClock = 0;
    memset(g_net.queue, 0, sizeof(g_net.queue));
    memset(g_net.results, 0, sizeof(g_net.results));
    memset(g_net.cache, 0, sizeof(g_net.cache));
    memset(&g_net.worker, 0, sizeof(g_net.worker));
    VpnNetUnlock();

    VpnHttp_Shutdown();
    g_net.started = 0;
}

int VpnNet_Submit(unsigned long id, const char *rawIp,
                  const char *keyVpnApi, const char *keyIpApi, int refresh)
{
    VpnNetRequest request;
    char cacheKey[VPNNET_CACHE_KEY_MAX];
    VpnNetCacheEntry *cached;
    unsigned long now;
    int duplicate = 0;
    int i;

    if (!g_net.started) {
        return 0;
    }
    memset(&request, 0, sizeof(request));
    request.id = id;
    if (!VpnUtil_NormalizeAddress(rawIp, request.ip,
                                  (int)sizeof(request.ip))) {
        return 0;
    }
    request.hasKeyVpnApi = VpnNetCopyKey(keyVpnApi, request.keyVpnApi,
                                         (int)sizeof(request.keyVpnApi));
    request.hasKeyIpApi = VpnNetCopyKey(keyIpApi, request.keyIpApi,
                                        (int)sizeof(request.keyIpApi));
    if (!request.hasKeyVpnApi && !request.hasKeyIpApi) {
        return 0;
    }
    request.refresh = refresh != 0;
    VpnNetBuildCacheKey(&request, cacheKey, (int)sizeof(cacheKey));

    VpnNetLock();
    if (g_net.stopping ||
        g_net.queueCount + g_net.resultCount +
            (g_net.active ? 1 : 0) >= VPNNET_QUEUE_MAX) {
        VpnNetUnlock();
        return 0;
    }
    if (g_net.active && g_net.activeId == id) {
        duplicate = 1;
    }
    if (!duplicate) {
        for (i = 0; i < g_net.queueCount; ++i) {
            if (g_net.queue[i].id == id) {
                duplicate = 1;
                break;
            }
        }
    }
    if (!duplicate) {
        for (i = 0; i < g_net.resultCount; ++i) {
            if (g_net.results[i].id == id) {
                duplicate = 1;
                break;
            }
        }
    }
    if (duplicate) {
        VpnNetUnlock();
        return 0;
    }
    if (!request.refresh) {
        now = VpnUtil_MonotonicMs();
        cached = VpnNetCacheFind(cacheKey, now);
        if (cached) {
            cached->stamp = ++g_net.cacheClock;
            VpnNetPushResultLocked(id, request.ip, cached->verdict,
                                   cached->verdict == VPN_VERDICT_UNKNOWN
                                       ? "recent provider failure" : "");
            VpnNetUnlock();
            return 1;
        }
    }
    g_net.queue[g_net.queueCount] = request;
    ++g_net.queueCount;
    VpnNetWakeOne();
    VpnNetUnlock();
    return 1;
}

void VpnNet_Cancel(unsigned long id)
{
    if (!g_net.started) {
        return;
    }

    VpnNetLock();
    if (g_net.active && g_net.activeId == id) {
        VpnNet_CancelRequest(&g_net.cancel);
    }
    VpnNetQueueRemoveLocked(id);
    VpnNetResultsRemoveLocked(id);
    VpnNetUnlock();
}

int VpnNet_Poll(VpnNetResult *out, int max)
{
    int count;
    int i;

    if (!g_net.started || !out || max <= 0) {
        return 0;
    }
    VpnNetLock();
    count = g_net.resultCount;
    if (count > max) {
        count = max;
    }
    for (i = 0; i < count; ++i) {
        out[i] = g_net.results[i];
    }
    for (i = count; i < g_net.resultCount; ++i) {
        g_net.results[i - count] = g_net.results[i];
    }
    g_net.resultCount -= count;
    VpnNetUnlock();
    return count;
}

#else /* ni Windows ni Linux */

int VpnNet_Start(void)
{
    return 0;
}

void VpnNet_Stop(void)
{
}

int VpnNet_Submit(unsigned long id, const char *rawIp,
                  const char *keyVpnApi, const char *keyIpApi, int refresh)
{
    (void)id;
    (void)rawIp;
    (void)keyVpnApi;
    (void)keyIpApi;
    (void)refresh;
    return 0;
}

void VpnNet_Cancel(unsigned long id)
{
    (void)id;
}

int VpnNet_Poll(VpnNetResult *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}

#endif

int VpnNet_Supported(void)
{
#if defined(_WIN32) || defined(__linux__)
    return 1;
#else
    return 0;
#endif
}
