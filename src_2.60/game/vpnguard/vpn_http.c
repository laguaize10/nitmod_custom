/*
 * vpnguard/vpn_http.c
 *
 * Transport HTTPS bas niveau du module vpnguard.
 *
 *   - Windows : WinHTTP asynchrone, callbacks, attente par evenement avec
 *     un pas de 25 ms et delai total de 5 s ;
 *   - Linux   : libcurl charge par dlopen (aucune dependance a curl.h),
 *     API multi avec curl_multi_wait(25 ms) pour tenir la promesse
 *     d'annulation pendant le DNS et la connexion ;
 *   - autres  : aucune verification disponible.
 *
 * Ce fichier ne fait aucun journal et ne met jamais l'URL, le chemin ni la
 * cle API dans un diagnostic : les seuls textes produits sont les six
 * messages publics de vpn_net.h.
 *
 * ------------------------------------------------------------------------
 * Constantes et structures libcurl redeclarees ici
 * ------------------------------------------------------------------------
 * Source : curl/curl.h et curl/multi.h, ABI publique stable. Valeurs
 * verifiees sur curl 8.5.0 (curl-8_5_0) :
 *
 *   CURLOPTTYPE_LONG           0
 *   CURLOPTTYPE_OBJECTPOINT    10000
 *   CURLOPTTYPE_STRINGPOINT    10000
 *   CURLOPTTYPE_FUNCTIONPOINT  20000
 *   CURLOPTTYPE_CBPOINT        10000
 *
 *   CURLOPT_WRITEDATA          10001
 *   CURLOPT_URL                10002
 *   CURLOPT_WRITEFUNCTION      20011
 *   CURLOPT_USERAGENT          10018
 *   CURLOPT_FOLLOWLOCATION     52
 *   CURLOPT_SSL_VERIFYPEER     64
 *   CURLOPT_SSL_VERIFYHOST     81
 *   CURLOPT_NOSIGNAL           99
 *   CURLOPT_TIMEOUT_MS         155
 *   CURLOPT_CONNECTTIMEOUT_MS  156
 *   CURLOPT_PROTOCOLS          181  (depreciee depuis 7.85.0 au profit de
 *                                    CURLOPT_PROTOCOLS_STR, mais toujours
 *                                    honoree par la bibliotheque)
 *
 *   CURLINFO_LONG              0x200000
 *   CURLINFO_RESPONSE_CODE     0x200002 = 2097154
 *   CURLPROTO_HTTPS            (1 << 1) = 2
 *
 *   CURL_GLOBAL_SSL            (1 << 0) = 1
 *   CURL_GLOBAL_WIN32          (1 << 1) = 2
 *   CURL_GLOBAL_ALL            1 | 2 = 3
 *   CURL_GLOBAL_DEFAULT        CURL_GLOBAL_ALL = 3
 *   CURL_VERSION_ASYNCHDNS     (1 << 7) = 128
 *   CURLE_OK                   0
 *   CURLM_CALL_MULTI_PERFORM   -1
 *   CURLM_OK                   0
 *   CURLMSG_NONE               0
 *   CURLMSG_DONE               1
 *   CURLVERSION_FIRST          0
 *   CURLVERSION_FOURTH         3
 *
 * Structures :
 *   - CURL et CURLM sont opaques (typedef void CURL; typedef void CURLM) ;
 *   - CURLcode et CURLMcode sont des enum de valeurs entieres, donc des int
 *     du point de vue de l'ABI ;
 *   - curl_version_info_data commence par age (int), version (char *),
 *     version_num (unsigned int), host (char *), features (int). Seul ce
 *     prefixe est declare et lu, le reste de la structure n'est jamais
 *     reference ;
 *   - CURLMsg est { CURLMSG msg; CURL *easy_handle; union { void *whatever;
 *     CURLcode result; } data; }, reproduit a l'identique ;
 *   - curl_multi_wait prend un tableau de struct curl_waitfd ; la structure
 *     est seulement declaree (jamais dereferencee) et le pointeur passe est
 *     toujours NULL.
 *
 * Choix de l'API multi (et non easy) : avec curl_easy_perform, le callback
 * de progression n'est appele qu'environ une fois par seconde et le DNS
 * resolveur ne peut pas etre interrompu ; la promesse de 25 ms ne serait
 * pas tenue. Avec le multi, la boucle fait curl_multi_perform puis
 * curl_multi_wait(25) : l'attente est bornee a 25 ms que l'on soit en DNS
 * (resolveur asynchrone obligatoire), en connexion TCP, en poignee de main
 * TLS ou en lecture, et le drapeau d'annulation est consulte a chaque tour.
 * Un libcurl sans curl_multi_wait est refuse ("libcurl is not installed").
 *
 * Le handle dlopen n'est jamais ferme : le resolveur asynchrone peut avoir
 * des threads en vol apres curl_global_cleanup, et dlclose les rendrait
 * invalides.
 *
 * Windows : _WIN32_WINNT >= 0x0600 (Vista) est necessaire pour
 * WINHTTP_OPTION_REDIRECT_POLICY. Le fichier force cette valeur au minimum
 * avant d'inclure <windows.h>.
 */

/* nanosleep et struct timespec sont POSIX ; -std=c90 definit
 * __STRICT_ANSI__ et les masquerait sans cette demande explicite. */
#if defined(__linux__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 199309L
#endif

#include "vpn_net.h"
#include "vpn_util.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Diagnostics publics                                                */
/* ------------------------------------------------------------------ */

#define VPNHTTP_MSG_GENERIC  "HTTPS request failed or timed out"
#define VPNHTTP_MSG_STATUS   "provider returned a non-success HTTP status"
#define VPNHTTP_MSG_SIZE     "provider response exceeds the size limit"
#define VPNHTTP_MSG_NOLIB    "libcurl is not installed"
#define VPNHTTP_MSG_DNS      "libcurl requires an asynchronous DNS resolver"
#define VPNHTTP_MSG_CANCEL   "request cancelled"
#define VPNHTTP_MSG_PLATFORM "VPN checks are unavailable on this platform"

static void VpnHttpSetDiag(char *diagnostic, int diagnosticSize,
                           const char *text)
{
    int i = 0;

    if (!diagnostic || diagnosticSize <= 0) {
        return;
    }
    while (text[i] != '\0' && i < diagnosticSize - 1) {
        diagnostic[i] = text[i];
        ++i;
    }
    diagnostic[i] = '\0';
}

/* ------------------------------------------------------------------ */
/* Validation des entrees                                             */
/* ------------------------------------------------------------------ */

/* Hote : non vide, 255 octets au plus, uniquement lettres, chiffres,
 * points et tirets, sans point ni tiret en tete ou en queue. */
static int VpnHttpValidHost(const char *host)
{
    int length = 0;
    int i;

    if (!host || host[0] == '\0') {
        return 0;
    }
    while (host[length] != '\0') {
        ++length;
    }
    if (length > 255) {
        return 0;
    }
    if (host[0] == '.' || host[0] == '-' ||
        host[length - 1] == '.' || host[length - 1] == '-') {
        return 0;
    }
    for (i = 0; i < length; ++i) {
        char c = host[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-')) {
            return 0;
        }
    }
    return 1;
}

/* Chemin : commence par '/', ASCII imprimable sans espace, taille strictement
 * inferieure a VPNNET_PATH_MAX. La cle API y est deja echappee par
 * VpnUtil_EscapeQuery ; aucun caractere de controle n'est accepte. */
static int VpnHttpValidPath(const char *path)
{
    int length = 0;
    unsigned char c;

    if (!path || path[0] != '/') {
        return 0;
    }
    while (path[length] != '\0') {
        c = (unsigned char)path[length];
        if (c < 0x21 || c > 0x7e) {
            return 0;
        }
        ++length;
        if (length >= VPNNET_PATH_MAX) {
            return 0;
        }
    }
    return length > 0;
}

/* ------------------------------------------------------------------ */
/* Windows : WinHTTP asynchrone                                       */
/* ------------------------------------------------------------------ */

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
/* WINHTTP_OPTION_REDIRECT_POLICY demande Windows Vista ou plus recent.
 * On force donc _WIN32_WINNT a 0x0600 au minimum, meme si la compilation
 * fournit une valeur plus ancienne. */
#ifdef _WIN32_WINNT
#if _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#else
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <winhttp.h>

#define VPNHTTP_WAIT_OK      0
#define VPNHTTP_WAIT_CANCEL  1
#define VPNHTTP_WAIT_TIMEOUT 2
#define VPNHTTP_WAIT_ERROR   3

typedef struct {
    HANDLE event;
    HANDLE closedEvent;
    volatile DWORD status;
    volatile DWORD bytes;
    volatile int failed;
    volatile int closed;
} VpnWinHttpContext;

/* Session unique, creee par VpnHttp_Init et fermee par VpnHttp_Shutdown
 * apres la jointure du worker. */
static HINTERNET g_winHttpSession = NULL;

/* Conversion ASCII vers UTF-16 : host et path ont ete valides ci-dessus,
 * tous leurs octets sont dans 0x21..0x7e. */
static int VpnWinHttpWiden(const char *text, wchar_t *out, int outSize)
{
    int i = 0;

    if (!text || !out || outSize <= 0) {
        return 0;
    }
    while (text[i] != '\0') {
        if (i >= outSize - 1) {
            return 0;
        }
        out[i] = (wchar_t)(unsigned char)text[i];
        ++i;
    }
    out[i] = L'\0';
    return 1;
}

/* Callback execute par les threads WinHTTP. Le contexte appartient a
 * l'appelant de VpnHttpGetPlatform et reste valide jusqu'au callback
 * WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING inclus. */
static void CALLBACK VpnWinHttpCallback(HINTERNET handle, DWORD_PTR context,
                                        DWORD status, LPVOID info,
                                        DWORD length)
{
    VpnWinHttpContext *ctx;

    (void)handle;
    (void)info;
    ctx = (VpnWinHttpContext *)context;
    if (!ctx) {
        return;
    }
    if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
        ctx->closed = 1;
        SetEvent(ctx->closedEvent);
        return;
    }
    if (status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        ctx->failed = 1;
        SetEvent(ctx->event);
        return;
    }
    ctx->bytes = length;
    ctx->status = status;
    SetEvent(ctx->event);
}

/* Attend l'evenement attendu par tranches de 25 ms. Retourne a l'echeance
 * du delai total ou des que l'annulation est demandee. */
static int VpnWinHttpWait(VpnWinHttpContext *ctx, DWORD expected,
                          const VpnNetCancel *cancel, unsigned long start)
{
    unsigned long elapsed;
    DWORD waitMs;
    DWORD waitResult;

    for (;;) {
        if (cancel && VpnNet_CancelRequested(cancel)) {
            return VPNHTTP_WAIT_CANCEL;
        }
        elapsed = VpnUtil_MonotonicMs() - start;
        if (elapsed >= VPNNET_TOTAL_TIMEOUT_MS) {
            return VPNHTTP_WAIT_TIMEOUT;
        }
        waitMs = (DWORD)(VPNNET_TOTAL_TIMEOUT_MS - elapsed);
        if (waitMs > 25) {
            waitMs = 25;
        }
        waitResult = WaitForSingleObject(ctx->event, waitMs);
        if (waitResult == WAIT_FAILED) {
            return VPNHTTP_WAIT_ERROR;
        }
        if (ctx->failed) {
            return VPNHTTP_WAIT_ERROR;
        }
        if (waitResult == WAIT_OBJECT_0 && ctx->status == expected) {
            return VPNHTTP_WAIT_OK;
        }
    }
}

/* HANDLE_CLOSING est le dernier callback du handle de requete ; il est le
 * seul a signaler closedEvent (manual-reset), comme derniere action. On
 * attend cet evenement au plus VPNHTTP_CLOSE_TIMEOUT_MS ; en cas de
 * depassement, l'appelant ne libere ni le contexte ni les deux evenements
 * (fuite volontaire), car un callback tardif pourrait encore y ecrire. Le
 * worker ne reste jamais bloque. */
#define VPNHTTP_CLOSE_TIMEOUT_MS 2000UL

static int VpnWinHttpWaitClosed(VpnWinHttpContext *ctx,
                                unsigned long start)
{
    unsigned long elapsed;
    DWORD waitMs;
    DWORD waitResult;

    for (;;) {
        elapsed = VpnUtil_MonotonicMs() - start;
        if (elapsed >= VPNHTTP_CLOSE_TIMEOUT_MS) {
            return 0;
        }
        waitMs = (DWORD)(VPNHTTP_CLOSE_TIMEOUT_MS - elapsed);
        if (waitMs > 25) {
            waitMs = 25;
        }
        waitResult = WaitForSingleObject(ctx->closedEvent, waitMs);
        if (waitResult == WAIT_OBJECT_0) {
            return 1;
        }
        if (waitResult == WAIT_FAILED) {
            return 0;
        }
    }
}

int VpnHttp_Init(void)
{
    wchar_t wideAgent[64];

    if (g_winHttpSession) {
        return 1;
    }
    if (!VpnWinHttpWiden(VPNNET_USER_AGENT, wideAgent,
                         (int)(sizeof(wideAgent) / sizeof(wideAgent[0])))) {
        return 0;
    }
    g_winHttpSession = WinHttpOpen(wideAgent,
                                   WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME,
                                   WINHTTP_NO_PROXY_BYPASS,
                                   WINHTTP_FLAG_ASYNC);
    if (!g_winHttpSession) {
        return 0;
    }
    if (!WinHttpSetTimeouts(g_winHttpSession,
                            (int)VPNNET_CONNECT_TIMEOUT_MS,
                            (int)VPNNET_CONNECT_TIMEOUT_MS,
                            (int)VPNNET_CONNECT_TIMEOUT_MS,
                            (int)VPNNET_CONNECT_TIMEOUT_MS)) {
        WinHttpCloseHandle(g_winHttpSession);
        g_winHttpSession = NULL;
        return 0;
    }
    return 1;
}

void VpnHttp_Shutdown(void)
{
    if (g_winHttpSession) {
        WinHttpCloseHandle(g_winHttpSession);
        g_winHttpSession = NULL;
    }
}

int VpnHttp_Ready(void)
{
    return g_winHttpSession != NULL;
}

static int VpnHttpGetPlatform(const char *host, const char *path,
                              char *body, int capacity, int *bodyLength,
                              const VpnNetCancel *cancel,
                              char *diagnostic, int diagnosticSize)
{
    VpnWinHttpContext *ctx = NULL;
    HINTERNET connection = NULL;
    HINTERNET request = NULL;
    wchar_t wideHost[256];
    wchar_t widePath[VPNNET_PATH_MAX];
    char buffer[8192];
    DWORD statusCode = 0;
    DWORD statusSize = 0;
    DWORD bytesRead = 0;
    DWORD_PTR contextValue = 0;
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    int used = 0;
    int contextSet = 0;
    int ok = 0;
    int waitResult = VPNHTTP_WAIT_OK;
    unsigned long start = VpnUtil_MonotonicMs();
    unsigned long closeStart;

    body[0] = '\0';

    if (!g_winHttpSession) {
        return 0;
    }
    if (!VpnWinHttpWiden(host, wideHost,
                         (int)(sizeof(wideHost) / sizeof(wideHost[0])))) {
        return 0;
    }
    if (!VpnWinHttpWiden(path, widePath,
                         (int)(sizeof(widePath) / sizeof(widePath[0])))) {
        return 0;
    }

    ctx = (VpnWinHttpContext *)malloc(sizeof(VpnWinHttpContext));
    if (!ctx) {
        return 0;
    }
    ctx->event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!ctx->event) {
        free(ctx);
        return 0;
    }
    ctx->closedEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!ctx->closedEvent) {
        CloseHandle(ctx->event);
        free(ctx);
        return 0;
    }
    ctx->status = 0;
    ctx->bytes = 0;
    ctx->failed = 0;
    ctx->closed = 0;

    connection = WinHttpConnect(g_winHttpSession, wideHost,
                                INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connection) {
        goto done;
    }

    request = WinHttpOpenRequest(connection, L"GET", widePath, NULL,
                                 WINHTTP_NO_REFERER,
                                 WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 WINHTTP_FLAG_SECURE);
    if (!request) {
        goto done;
    }

    if (WinHttpSetStatusCallback(request, VpnWinHttpCallback,
            WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE |
            WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE |
            WINHTTP_CALLBACK_FLAG_READ_COMPLETE |
            WINHTTP_CALLBACK_FLAG_REQUEST_ERROR |
            WINHTTP_CALLBACK_FLAG_HANDLES,
            0) == WINHTTP_INVALID_STATUS_CALLBACK) {
        goto done;
    }

    contextValue = (DWORD_PTR)ctx;
    if (!WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE,
                          &contextValue, (DWORD)sizeof(contextValue))) {
        goto done;
    }
    contextSet = 1;

    if (!WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY,
                          &redirectPolicy, (DWORD)sizeof(redirectPolicy))) {
        goto done;
    }

    ctx->status = 0;
    ctx->bytes = 0;
    ResetEvent(ctx->event);
    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, contextValue)) {
        goto done;
    }
    waitResult = VpnWinHttpWait(ctx,
                                WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,
                                cancel, start);
    if (waitResult != VPNHTTP_WAIT_OK) {
        goto done;
    }

    ctx->status = 0;
    ctx->bytes = 0;
    ResetEvent(ctx->event);
    if (!WinHttpReceiveResponse(request, NULL)) {
        goto done;
    }
    waitResult = VpnWinHttpWait(ctx,
                                WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,
                                cancel, start);
    if (waitResult != VPNHTTP_WAIT_OK) {
        goto done;
    }

    statusSize = (DWORD)sizeof(statusCode);
    if (!WinHttpQueryHeaders(request,
                             WINHTTP_QUERY_STATUS_CODE |
                             WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX,
                             &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        goto done;
    }
    if (statusCode != 200) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_STATUS);
        goto done;
    }

    for (;;) {
        ctx->status = 0;
        ctx->bytes = 0;
        ResetEvent(ctx->event);
        if (!WinHttpReadData(request, buffer, (DWORD)sizeof(buffer), NULL)) {
            goto done;
        }
        waitResult = VpnWinHttpWait(ctx,
                                    WINHTTP_CALLBACK_STATUS_READ_COMPLETE,
                                    cancel, start);
        if (waitResult != VPNHTTP_WAIT_OK) {
            goto done;
        }
        bytesRead = ctx->bytes;
        if (bytesRead == 0) {
            ok = 1;
            break;
        }
        if (bytesRead > (DWORD)(capacity - used)) {
            VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_SIZE);
            goto done;
        }
        memcpy(body + used, buffer, (size_t)bytesRead);
        used += (int)bytesRead;
        body[used] = '\0';
    }

    if (bodyLength) {
        *bodyLength = used;
    }
    VpnHttpSetDiag(diagnostic, diagnosticSize, "");

done:
    if (waitResult == VPNHTTP_WAIT_CANCEL) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_CANCEL);
    } else if (waitResult == VPNHTTP_WAIT_TIMEOUT) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_GENERIC);
    }
    if (request) {
        WinHttpCloseHandle(request);
        request = NULL;
        if (contextSet) {
            closeStart = VpnUtil_MonotonicMs();
            if (VpnWinHttpWaitClosed(ctx, closeStart)) {
                CloseHandle(ctx->closedEvent);
                CloseHandle(ctx->event);
                free(ctx);
                ctx = NULL;
            } else {
                /* Callback de fermeture absent dans le delai : ne rien
                 * liberer, un callback tardif ecrirait dans ctx. */
                ctx = NULL;
            }
        }
    }
    if (connection) {
        WinHttpCloseHandle(connection);
    }
    if (ctx) {
        if (ctx->closedEvent) {
            CloseHandle(ctx->closedEvent);
        }
        if (ctx->event) {
            CloseHandle(ctx->event);
        }
        free(ctx);
    }
    return ok;
}

/* ------------------------------------------------------------------ */
/* Linux : libcurl par dlopen, API multi                              */
/* ------------------------------------------------------------------ */

#elif defined(__linux__)

#include <dlfcn.h>
#include <time.h>

/* Valeurs de l'ABI publique de curl/curl.h et curl/multi.h (detail et
 * source en tete de fichier). */
#define VPNCURL_GLOBAL_DEFAULT       3
#define VPNCURL_VERSION_FOURTH       3
#define VPNCURL_VERSION_ASYNCHDNS    128
#define VPNCURL_OK                   0
#define VPNCURLMSG_DONE              1
#define VPNCURLM_OK                  0
#define VPNCURLM_CALL_MULTI_PERFORM  (-1)
#define VPNCURLOPT_WRITEDATA         10001
#define VPNCURLOPT_URL               10002
#define VPNCURLOPT_WRITEFUNCTION     20011
#define VPNCURLOPT_USERAGENT         10018
#define VPNCURLOPT_FOLLOWLOCATION    52
#define VPNCURLOPT_NOSIGNAL          99
#define VPNCURLOPT_CONNECTTIMEOUT_MS 156
#define VPNCURLOPT_TIMEOUT_MS        155
#define VPNCURLOPT_SSL_VERIFYPEER    64
#define VPNCURLOPT_SSL_VERIFYHOST    81
#define VPNCURLOPT_PROTOCOLS         181
#define VPNCURLINFO_RESPONSE_CODE    2097154
#define VPNCURLPROTO_HTTPS           2

typedef void VpnCurlHandle;
typedef void VpnCurlMulti;
typedef int VpnCurlCode;
typedef int VpnCurlMCode;

/* Prefixe de struct curl_version_info_data. Les champs situes apres
 * features ne sont jamais lus. */
typedef struct {
    int age;
    const char *version;
    unsigned int version_num;
    const char *host;
    int features;
} VpnCurlVersionInfo;

/* Reproduction de struct CURLMsg. */
typedef struct {
    int msg;
    VpnCurlHandle *easy_handle;
    union {
        void *whatever;
        VpnCurlCode result;
    } data;
} VpnCurlMsg;

/* Opaque : toujours passe NULL a curl_multi_wait. */
struct curl_waitfd;

typedef size_t (*VpnCurlWriteFn)(char *ptr, size_t size, size_t nmemb,
                                 void *userdata);

typedef struct {
    void *library;
    int usable;
    int status;
    int (*globalInit)(long flags);
    void (*globalCleanup)(void);
    const VpnCurlVersionInfo *(*versionInfo)(int age);
    VpnCurlHandle *(*easyInit)(void);
    void (*easyCleanup)(VpnCurlHandle *handle);
    VpnCurlCode (*easySetopt)(VpnCurlHandle *handle, int option, ...);
    VpnCurlCode (*easyGetinfo)(VpnCurlHandle *handle, int info, ...);
    VpnCurlMulti *(*multiInit)(void);
    VpnCurlMCode (*multiCleanup)(VpnCurlMulti *multi);
    VpnCurlMCode (*multiAdd)(VpnCurlMulti *multi, VpnCurlHandle *easy);
    VpnCurlMCode (*multiRemove)(VpnCurlMulti *multi, VpnCurlHandle *easy);
    VpnCurlMCode (*multiPerform)(VpnCurlMulti *multi, int *running);
    VpnCurlMCode (*multiWait)(VpnCurlMulti *multi,
                              struct curl_waitfd *extra,
                              unsigned int extraCount, int timeoutMs,
                              int *numfds);
    VpnCurlMCode (*multiPoll)(VpnCurlMulti *multi,
                              struct curl_waitfd *extra,
                              unsigned int extraCount, int timeoutMs,
                              int *numfds);
    VpnCurlMsg *(*multiInfoRead)(VpnCurlMulti *multi, int *queued);
} VpnCurlApi;

static VpnCurlApi g_curl;
static int g_curlAttempted = 0;

static int VpnCurlLoad(VpnCurlApi *api)
{
    api->globalInit = (int (*)(long))dlsym(api->library,
                                           "curl_global_init");
    api->globalCleanup = (void (*)(void))dlsym(api->library,
                                               "curl_global_cleanup");
    api->versionInfo = (const VpnCurlVersionInfo *(*)(int))
        dlsym(api->library, "curl_version_info");
    api->easyInit = (VpnCurlHandle *(*)(void))
        dlsym(api->library, "curl_easy_init");
    api->easyCleanup = (void (*)(VpnCurlHandle *))
        dlsym(api->library, "curl_easy_cleanup");
    api->easySetopt = (VpnCurlCode (*)(VpnCurlHandle *, int, ...))
        dlsym(api->library, "curl_easy_setopt");
    api->easyGetinfo = (VpnCurlCode (*)(VpnCurlHandle *, int, ...))
        dlsym(api->library, "curl_easy_getinfo");
    api->multiInit = (VpnCurlMulti *(*)(void))
        dlsym(api->library, "curl_multi_init");
    api->multiCleanup = (VpnCurlMCode (*)(VpnCurlMulti *))
        dlsym(api->library, "curl_multi_cleanup");
    api->multiAdd = (VpnCurlMCode (*)(VpnCurlMulti *, VpnCurlHandle *))
        dlsym(api->library, "curl_multi_add_handle");
    api->multiRemove = (VpnCurlMCode (*)(VpnCurlMulti *, VpnCurlHandle *))
        dlsym(api->library, "curl_multi_remove_handle");
    api->multiPerform = (VpnCurlMCode (*)(VpnCurlMulti *, int *))
        dlsym(api->library, "curl_multi_perform");
    api->multiWait = (VpnCurlMCode (*)(VpnCurlMulti *,
                                       struct curl_waitfd *,
                                       unsigned int, int, int *))
        dlsym(api->library, "curl_multi_wait");
    api->multiPoll = (VpnCurlMCode (*)(VpnCurlMulti *,
                                       struct curl_waitfd *,
                                       unsigned int, int, int *))
        dlsym(api->library, "curl_multi_poll");
    api->multiInfoRead = (VpnCurlMsg *(*)(VpnCurlMulti *, int *))
        dlsym(api->library, "curl_multi_info_read");

    if (!api->globalInit || !api->globalCleanup || !api->versionInfo ||
        !api->easyInit || !api->easyCleanup || !api->easySetopt ||
        !api->easyGetinfo || !api->multiInit || !api->multiCleanup ||
        !api->multiAdd || !api->multiRemove || !api->multiPerform ||
        !api->multiWait || !api->multiInfoRead) {
        return 0;
    }
    return 1;
}

int VpnHttp_Init(void)
{
    static const char *const names[] = {
        "libcurl.so.4",
        "libcurl.so",
        "libcurl-gnutls.so.4"
    };
    int i;

    if (g_curl.usable) {
        return 1;
    }
    if (g_curl.library && g_curl.easyInit) {
        g_curl.status = g_curl.globalInit(VPNCURL_GLOBAL_DEFAULT);
        g_curl.usable = (g_curl.status == VPNCURL_OK);
        return g_curl.usable;
    }
    if (g_curlAttempted) {
        return 0;
    }
    g_curlAttempted = 1;
    for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); ++i) {
        VpnCurlApi candidate;
        void *library;

        library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
        if (!library) {
            continue;
        }
        memset(&candidate, 0, sizeof(candidate));
        candidate.library = library;
        if (!VpnCurlLoad(&candidate)) {
            /* Handle volontairement jamais ferme : on essaie le nom
             * suivant sans dlclose. */
            continue;
        }
        candidate.status = candidate.globalInit(VPNCURL_GLOBAL_DEFAULT);
        candidate.usable = (candidate.status == VPNCURL_OK);
        g_curl = candidate;
        return g_curl.usable;
    }
    return 0;
}

void VpnHttp_Shutdown(void)
{
    if (g_curl.usable) {
        g_curl.globalCleanup();
        g_curl.usable = 0;
        /* Le handle n'est jamais dlclose : des threads du resolveur
         * asynchrone peuvent encore etre en vol. */
    }
}

int VpnHttp_Ready(void)
{
    return g_curl.usable;
}

/* Dort la fraction restante de la tranche de 25 ms. Si nanosleep est
 * interrompu par un signal, on ne se rendort pas : la boucle suivante
 * recontrole l'annulation et le delai total. */
static void VpnHttpSleepMs(unsigned long milliseconds)
{
    struct timespec ts;

    if (milliseconds == 0) {
        return;
    }
    ts.tv_sec = (long)(milliseconds / 1000UL);
    ts.tv_nsec = (long)((milliseconds % 1000UL) * 1000000UL);
    (void)nanosleep(&ts, NULL);
}

typedef struct {
    char *body;
    int capacity;
    int used;
    int oversized;
} VpnCurlSink;

/* N'ecrit jamais au-dela de capacity octets utiles, et toujours un zero
 * final a body[used] avec used <= capacity <= bodySize - 1. Un depassement
 * fait echouer le transfert : le corps n'est jamais tronque. */
static size_t VpnCurlWrite(char *ptr, size_t size, size_t nmemb,
                           void *userdata)
{
    VpnCurlSink *sink;
    size_t bytes;

    sink = (VpnCurlSink *)userdata;
    if (!sink) {
        return 0;
    }
    if (size != 0 && nmemb > (size_t)-1 / size) {
        sink->oversized = 1;
        return 0;
    }
    bytes = size * nmemb;
    if (bytes > (size_t)(sink->capacity - sink->used)) {
        sink->oversized = 1;
        return 0;
    }
    if (bytes > 0) {
        memcpy(sink->body + sink->used, ptr, bytes);
    }
    sink->used += (int)bytes;
    sink->body[sink->used] = '\0';
    return bytes;
}

#define VPNCURL_SET(api, easy, option, value) \
    do { \
        if ((api)->easySetopt((easy), (option), (value)) != VPNCURL_OK) { \
            goto cleanup; \
        } \
    } while (0)

static int VpnHttpGetPlatform(const char *host, const char *path,
                              char *body, int capacity, int *bodyLength,
                              const VpnNetCancel *cancel,
                              char *diagnostic, int diagnosticSize)
{
    VpnCurlApi *api = &g_curl;
    VpnCurlHandle *easy = NULL;
    VpnCurlMulti *multi = NULL;
    VpnCurlSink sink;
    VpnCurlMsg *msg;
    const VpnCurlVersionInfo *version;
    char url[VPNNET_PATH_MAX + 288];
    long responseCode = 0;
    int hostLength;
    int pathLength;
    int running = 0;
    int queued = 0;
    int numfds = 0;
    int stage = 0;
    int done = 0;
    int transferResult = 0;
    int cancelled = 0;
    int infoFailed = 0;
    int mcode;
    unsigned long start;
    unsigned long sliceStart;
    unsigned long elapsed;

    body[0] = '\0';

    if (!api->usable) {
        VpnHttpSetDiag(diagnostic, diagnosticSize,
                       api->easyInit ? VPNHTTP_MSG_GENERIC
                                     : VPNHTTP_MSG_NOLIB);
        return 0;
    }

    version = api->versionInfo(VPNCURL_VERSION_FOURTH);
    if (!version ||
        (version->features & VPNCURL_VERSION_ASYNCHDNS) == 0) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_DNS);
        return 0;
    }

    hostLength = (int)strlen(host);
    pathLength = (int)strlen(path);
    if (8 + hostLength + pathLength + 1 > (int)sizeof(url)) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_GENERIC);
        return 0;
    }
    memcpy(url, "https://", 8);
    memcpy(url + 8, host, (size_t)hostLength);
    memcpy(url + 8 + hostLength, path, (size_t)pathLength + 1);

    sink.body = body;
    sink.capacity = capacity;
    sink.used = 0;
    sink.oversized = 0;

    easy = api->easyInit();
    if (!easy) {
        goto cleanup;
    }

    VPNCURL_SET(api, easy, VPNCURLOPT_URL, url);
    VPNCURL_SET(api, easy, VPNCURLOPT_USERAGENT, VPNNET_USER_AGENT);
    VPNCURL_SET(api, easy, VPNCURLOPT_CONNECTTIMEOUT_MS,
                (long)VPNNET_CONNECT_TIMEOUT_MS);
    VPNCURL_SET(api, easy, VPNCURLOPT_TIMEOUT_MS,
                (long)VPNNET_TOTAL_TIMEOUT_MS);
    VPNCURL_SET(api, easy, VPNCURLOPT_NOSIGNAL, 1L);
    VPNCURL_SET(api, easy, VPNCURLOPT_FOLLOWLOCATION, 0L);
    VPNCURL_SET(api, easy, VPNCURLOPT_SSL_VERIFYPEER, 1L);
    VPNCURL_SET(api, easy, VPNCURLOPT_SSL_VERIFYHOST, 2L);
    VPNCURL_SET(api, easy, VPNCURLOPT_PROTOCOLS,
                (long)VPNCURLPROTO_HTTPS);
    VPNCURL_SET(api, easy, VPNCURLOPT_WRITEFUNCTION,
                (VpnCurlWriteFn)VpnCurlWrite);
    VPNCURL_SET(api, easy, VPNCURLOPT_WRITEDATA, (void *)&sink);

    multi = api->multiInit();
    if (!multi) {
        goto cleanup;
    }
    stage = 1;
    if (api->multiAdd(multi, easy) != VPNCURLM_OK) {
        goto cleanup;
    }
    stage = 2;

    start = VpnUtil_MonotonicMs();
    for (;;) {
        if (cancel && VpnNet_CancelRequested(cancel)) {
            cancelled = 1;
            break;
        }
        if ((VpnUtil_MonotonicMs() - start) >= VPNNET_TOTAL_TIMEOUT_MS) {
            break;
        }
        mcode = api->multiPerform(multi, &running);
        while (mcode == VPNCURLM_CALL_MULTI_PERFORM) {
            mcode = api->multiPerform(multi, &running);
        }
        if (mcode != VPNCURLM_OK) {
            break;
        }
        for (;;) {
            msg = api->multiInfoRead(multi, &queued);
            if (!msg) {
                break;
            }
            if (msg->msg == VPNCURLMSG_DONE) {
                done = 1;
                transferResult = msg->data.result;
            }
        }
        if (done) {
            break;
        }
        if (running == 0) {
            break;
        }
        numfds = 0;
        sliceStart = VpnUtil_MonotonicMs();
        if (api->multiPoll) {
            mcode = api->multiPoll(multi, NULL, 0, 25, &numfds);
        } else {
            mcode = api->multiWait(multi, NULL, 0, 25, &numfds);
        }
        if (mcode != VPNCURLM_OK) {
            break;
        }
        if (numfds == 0) {
            elapsed = VpnUtil_MonotonicMs() - sliceStart;
            if (elapsed < 25UL) {
                VpnHttpSleepMs(25UL - elapsed);
            }
        }
    }

    if (done && transferResult == VPNCURL_OK) {
        if (api->easyGetinfo(easy, VPNCURLINFO_RESPONSE_CODE,
                             &responseCode) != VPNCURL_OK) {
            infoFailed = 1;
        }
    }

cleanup:
    if (stage >= 2) {
        api->multiRemove(multi, easy);
    }
    if (stage >= 1) {
        api->multiCleanup(multi);
    }
    if (easy) {
        api->easyCleanup(easy);
    }

    if (sink.oversized) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_SIZE);
        return 0;
    }
    if (cancelled) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_CANCEL);
        return 0;
    }
    if (!done || transferResult != VPNCURL_OK || infoFailed) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_GENERIC);
        return 0;
    }
    if (responseCode != 200) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_STATUS);
        return 0;
    }
    if (bodyLength) {
        *bodyLength = sink.used;
    }
    VpnHttpSetDiag(diagnostic, diagnosticSize, "");
    return 1;
}

/* ------------------------------------------------------------------ */
/* Plateformes sans transport                                         */
/* ------------------------------------------------------------------ */

#else

int VpnHttp_Init(void)
{
    return 0;
}

void VpnHttp_Shutdown(void)
{
}

int VpnHttp_Ready(void)
{
    return 0;
}

static int VpnHttpGetPlatform(const char *host, const char *path,
                              char *body, int capacity, int *bodyLength,
                              const VpnNetCancel *cancel,
                              char *diagnostic, int diagnosticSize)
{
    (void)host;
    (void)path;
    (void)body;
    (void)capacity;
    (void)bodyLength;
    (void)cancel;
    VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_PLATFORM);
    return 0;
}

#endif

/* ------------------------------------------------------------------ */
/* Point d'entree commun                                              */
/* ------------------------------------------------------------------ */

int VpnHttp_Get(const char *host, const char *path,
                char *body, int bodySize, int *bodyLength,
                const VpnNetCancel *cancel,
                char *diagnostic, int diagnosticSize)
{
    int capacity;

    if (body && bodySize > 0) {
        body[0] = '\0';
    }
    if (bodyLength) {
        *bodyLength = 0;
    }
    VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_GENERIC);

    if (!host || !path || !body || bodySize < 2) {
        return 0;
    }
    if (!VpnHttpValidHost(host) || !VpnHttpValidPath(path)) {
        return 0;
    }
    if (cancel && VpnNet_CancelRequested(cancel)) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_CANCEL);
        return 0;
    }

    capacity = bodySize - 1;
    if (capacity > VPNNET_MAX_BODY) {
        capacity = VPNNET_MAX_BODY;
    }
    if (capacity < 1) {
        VpnHttpSetDiag(diagnostic, diagnosticSize, VPNHTTP_MSG_SIZE);
        return 0;
    }

    return VpnHttpGetPlatform(host, path, body, capacity, bodyLength,
                              cancel, diagnostic, diagnosticSize);
}
