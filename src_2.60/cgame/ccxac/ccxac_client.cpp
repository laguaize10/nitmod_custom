#include "ccxac_bridge.h"
#include "../game/ccxac/ccxac_common.h"
#include "../game/ccxac/ccxac_jpeg_validation.h"
#include "ccxac_client.h"
#include "ccxac_screenshot.h"
#include "ccxac_modules.h"
#include "ccxac_memory.h"
#include "ccxac_antitamper.h"
#include "ccxac_opengl.h"
#include "ccxac_tcp_client.h"

#include <cstdlib>
#include <cstring>
#include <cstdio>

/*
 * CCxAC - module client.
 * Tout passe par le canal binaire (trap_SendMessage), jamais par une commande
 * de jeu : la protection anti-flood du moteur ne s'applique donc pas.
 */

namespace ccxac {

static int initialized = 0;
static int serverEnabled = 0;
static int moduleScanEnabled = 0;
static int antiTamperEnabled = 0;
static int lastHeartbeat = 0;
static int clientFrameTimeKnown = 0;
static int lastClientFrameTime = 0;
static unsigned int lastModuleScan = 0;
static int initialModuleScanDone = 0;

static int screenshotPending = 0;
static int captureDeferred = 0;
static int deferredQuality = CCXAC_SS_QUALITY_DEFAULT;
static int captureInProgress = 0;
static int captureReentered = 0;

/* Capture JPEG en cours d'envoi (découpée en messages de 8 Kio). */
static unsigned char* pendingJpeg = NULL;
static int pendingJpegSize = 0;
static int pendingJpegOffset = 0;
static int transferActive = 0;


/* ---- forcecvar : regles recues du serveur, appliquees a chaque frame ---- */
struct ForcedRule {
    char name[64];
    int isRange;
    char value[128];
    char minText[32];
    char maxText[32];
    double minV;
    double maxV;
};
static ForcedRule forcedRules[256];
static int forcedRuleCount = 0;

static void clearForcedRules(void) {
    forcedRuleCount = 0;
}

static const char* forcedStr(const char* d, int len, int& at) {
    if (at >= len) return NULL;
    const char* s = d + at;
    int i = at;
    while (i < len && d[i]) ++i;
    if (i >= len) return NULL;
    at = i + 1;
    return s;
}

static bool forcedParse(const char* s, double& out) {
    if (!s || !*s) return false;
    char* end = NULL;
    out = std::strtod(s, &end);
    return end && *end == 0;
}

static void addForcedRule(const char* d, int len) {
    if (len < 4 || forcedRuleCount >= 256) return;
    const char type = d[0];
    int at = 2;
    const char* name = forcedStr(d, len, at);
    if (!name || std::strlen(name) >= 64) return;
    ForcedRule r;
    std::memset(&r, 0, sizeof(r));
    std::strcpy(r.name, name);
    if (type == 'R') {
        const char* mn = forcedStr(d, len, at);
        const char* mx = forcedStr(d, len, at);
        if (!mn || !mx || std::strlen(mn) >= 32 || std::strlen(mx) >= 32) return;
        if (!forcedParse(mn, r.minV) || !forcedParse(mx, r.maxV)) return;
        std::strcpy(r.minText, mn);
        std::strcpy(r.maxText, mx);
        r.isRange = 1;
    } else if (type == 'E') {
        const char* v = forcedStr(d, len, at);
        if (!v || !*v || std::strlen(v) >= 128) return;
        std::strcpy(r.value, v);
    } else {
        return;
    }
    forcedRules[forcedRuleCount++] = r;
}

static void applyForcedRules(void) {
    for (int i = 0; i < forcedRuleCount; ++i) {
        const ForcedRule& r = forcedRules[i];
        char cur[256];
        CCxAC_CvarGet(r.name, cur, sizeof(cur));
        double cv = 0.0;
        const bool curNum = forcedParse(cur, cv);
        if (r.isRange) {
            if (!curNum) cv = 0.0;
            if (cv < r.minV) CCxAC_CvarSet(r.name, r.minText);
            else if (cv > r.maxV) CCxAC_CvarSet(r.name, r.maxText);
        } else {
            double wv = 0.0;
            if (curNum && forcedParse(r.value, wv)) {
                if (cv != wv) CCxAC_CvarSet(r.name, r.value);
            } else if (std::strcmp(cur, r.value) != 0) {
                CCxAC_CvarSet(r.name, r.value);
            }
        }
    }
}

/* Cvar client de sécurité (peut être mise à 0 pour désactiver la protection). */
/* La cvar n_CCxAC_ForceFbo0 est enregistrée par le pont C. */

/* ---- Transfert des captures par TCP (même port que le jeu) ---- */
#define CCXAC_TCP_MAX_CONNECT_ATTEMPTS 5
#define CCXAC_TCP_CONNECT_RETRY_MS 5000u

static int tcpUsed = 0;
static int tcpTried = 0;
static int tcpConnected = 0;
static int tcpConnectAttempts = 0;
static unsigned int lastTcpConnectAttempt = 0;

/* Lit IP:port depuis cl_currentServerAddress (port 27960 par défaut). */
static bool getServerInfo(char* ip, int ipSize, int* port) {
    char serverAddr[256];
    CCxAC_CvarGet("cl_currentServerAddress", serverAddr, sizeof(serverAddr));
    serverAddr[sizeof(serverAddr) - 1] = '\0';
    if (!serverAddr[0]) return false;

    char* colon = std::strchr(serverAddr, ':');
    if (colon) {
        int ipLen = (int)(colon - serverAddr);
        if (ipLen >= ipSize) ipLen = ipSize - 1;
        std::memcpy(ip, serverAddr, (size_t)ipLen);
        ip[ipLen] = '\0';
        *port = std::atoi(colon + 1);
    } else {
        std::snprintf(ip, (size_t)ipSize, "%s", serverAddr);
        *port = 27960;
    }
    if (!ip[0]) return false;
    if (*port <= 0 || *port > 65535) *port = 27960;
    return true;
}

static void tcpStop(void) {
    if (tcpUsed) TcpClient::disconnect();
    tcpUsed = 0;
    tcpTried = 0;
    tcpConnected = 0;
    tcpConnectAttempts = 0;
    lastTcpConnectAttempt = 0;
}

static void tcpFrame(void) {
    const unsigned int now = (unsigned int)CCxAC_Milliseconds();
    if (!TcpClient::isConnected()) {
        tcpConnected = 0;
        if (tcpConnectAttempts < CCXAC_TCP_MAX_CONNECT_ATTEMPTS &&
            (!tcpTried || now - lastTcpConnectAttempt > CCXAC_TCP_CONNECT_RETRY_MS)) {
            char serverIP[64];
            int serverPort = 0;
            if (getServerInfo(serverIP, (int)sizeof(serverIP), &serverPort)) {
                TcpClient::connect(serverIP, serverPort);
                tcpUsed = 1;
                tcpTried = 1;
                ++tcpConnectAttempts;
                lastTcpConnectAttempt = now;
            }
        }
    } else if (!tcpConnected) {
        tcpConnected = 1;
        tcpConnectAttempts = 0;
    }
    TcpClient::frame();
}

/* Envoie l'état d'initialisation au serveur. */
static void sendHello(void) {
    const char* version = CCXAC_VERSION_STRING;
    Client::sendBinaryMessage(CCXAC_MSG_HELLO, version, (int)std::strlen(version) + 1);
}

/* Vide l'état de capture sans envoyer de message. */
static void resetScreenshot(void) {
    if (pendingJpeg) {
        std::free(pendingJpeg);
        pendingJpeg = NULL;
    }
    pendingJpegSize = pendingJpegOffset = 0;
    transferActive = 0;
    screenshotPending = 0;
    captureDeferred = 0;
    captureInProgress = captureReentered = 0;
}

void Client::init() {
    if (initialized) {
        shutdown();
    }

    CCxAC_ForceFbo0Register();

    initialized = 1;
    serverEnabled = 0;
    moduleScanEnabled = 0;
    antiTamperEnabled = 0;
    lastHeartbeat = 0;
    clientFrameTimeKnown = 0;
    lastClientFrameTime = 0;
    lastModuleScan = 0;
    clearForcedRules();
    initialModuleScanDone = 0;
    resetScreenshot();

    clearModuleQueue();
    clearMemoryScan();
    AntiTamper::shutdown();

    tcpStop();

    /* HELLO à chaque initialisation de cgame, y compris après vid_restart. */
    sendHello();
}

void Client::shutdown() {
    tcpStop();
    resetScreenshot();
    clearModuleQueue();
    clearMemoryScan();
    AntiTamper::shutdown();
    OpenGL::shutdown();
    initialized = 0;
    serverEnabled = 0;
    moduleScanEnabled = 0;
    antiTamperEnabled = 0;
    initialModuleScanDone = 0;
    clientFrameTimeKnown = 0;
}

int Client::isEnabled() {
    return initialized && serverEnabled;
}

int Client::isModuleScanEnabled() {
    return isEnabled() && moduleScanEnabled;
}

int Client::isAntiTamperEnabled() {
    return isEnabled() && antiTamperEnabled;
}

const char* Client::getVersion() {
    return CCXAC_VERSION_STRING;
}

void Client::sendBinaryMessage(ccxacMessageType_t type, const void* data, int dataLen) {
    char msgBuf[MAX_BINARY_MESSAGE];
    ccxacBinaryHeader_t* header = (ccxacBinaryHeader_t*)msgBuf;
    if (!initialized) return;
    if (dataLen < 0 || (size_t)dataLen + sizeof(ccxacBinaryHeader_t) > sizeof(msgBuf)) return;
    header->magic = CCXAC_BINARY_MAGIC;
    header->type = (unsigned short)type;
    header->dataLen = (unsigned short)dataLen;
    if (data && dataLen > 0) {
        std::memcpy(msgBuf + sizeof(ccxacBinaryHeader_t), data, (size_t)dataLen);
    }
    CCxAC_SendMessage(msgBuf, (int)sizeof(ccxacBinaryHeader_t) + dataLen);
}

void Client::sendHeartbeat() {
    if (!initialized) return;
    const char* version = CCXAC_VERSION_STRING;
    sendBinaryMessage(CCXAC_MSG_HEARTBEAT, version, (int)std::strlen(version) + 1);
}

void Client::handleBinaryMessage(const char* buf, int buflen) {
    if (!initialized || !buf || buflen < (int)sizeof(ccxacBinaryHeader_t)) return;
    const ccxacBinaryHeader_t* header = (const ccxacBinaryHeader_t*)buf;
    if (header->magic != CCXAC_BINARY_MAGIC) return;
    if ((int)header->dataLen + (int)sizeof(ccxacBinaryHeader_t) > buflen) return;
    const char* data = buf + sizeof(ccxacBinaryHeader_t);

    switch (header->type) {
    case CCXAC_MSG_SS_REQUEST:
        if (header->dataLen >= 4) {
            int quality = CCXAC_SS_QUALITY_DEFAULT;
            std::memcpy(&quality, data, sizeof(quality));
            handleScreenshotRequest(quality);
        }
        break;
    case CCXAC_MSG_CVAR_REQUEST:
        if (header->dataLen > 0) {
            handleCvarRequest(data, header->dataLen);
        }
        break;
    case CCXAC_MSG_FC_CLEAR:
        clearForcedRules();
        break;
    case CCXAC_MSG_FC_RULE:
        if (header->dataLen > 0) addForcedRule(data, header->dataLen);
        break;
    case CCXAC_MSG_STATUS:
        if (header->dataLen >= 1) {
            const unsigned char flags = (unsigned char)data[0];
            serverEnabled = (flags & CCXAC_STATUS_ENABLED) ? 1 : 0;
            moduleScanEnabled = (flags & CCXAC_STATUS_MODULES) ? 1 : 0;
            antiTamperEnabled = (flags & CCXAC_STATUS_ANTITAMPER) ? 1 : 0;
            if (!serverEnabled) {
                tcpStop();
                resetScreenshot();
                clearModuleQueue();
                clearMemoryScan();
                AntiTamper::shutdown();
            }
        }
        break;
    default:
        break;
    }
}

void Client::handleScreenshotRequest(int quality) {
    if (!isEnabled()) return;
    if (screenshotPending || captureDeferred || transferActive || TcpClient::isTransferring()) return;
    if (quality < CCXAC_SS_QUALITY_MIN) quality = CCXAC_SS_QUALITY_MIN;
    if (quality > CCXAC_SS_QUALITY_MAX) quality = CCXAC_SS_QUALITY_MAX;
    screenshotPending = 1;
    deferredQuality = quality;
    captureDeferred = 1; /* La capture se fait dans frame(), sur le thread GL. */
}

void Client::captureScreenshot(int quality) {
    if (!isEnabled() || captureInProgress) {
        if (captureInProgress) captureReentered = 1;
        return;
    }
    if (quality < CCXAC_SS_QUALITY_MIN) quality = CCXAC_SS_QUALITY_MIN;
    if (quality > CCXAC_SS_QUALITY_MAX) quality = CCXAC_SS_QUALITY_MAX;

    int width = 0, height = 0;
    CCxAC_ScreenSize(&width, &height);
    const int channels = 3;
    const size_t captureLimit = 64u * 1024u * 1024u;
    if (width <= 0 || height <= 0 ||
        (size_t)width > captureLimit / (size_t)height / channels) {
        screenshotPending = 0;
        return;
    }
    const size_t rowSize = (size_t)width * channels;
    const size_t bufferSize = rowSize * (size_t)height;
    unsigned char* framebuffer = (unsigned char*)std::malloc(bufferSize);
    if (!framebuffer) { screenshotPending = 0; return; }

    if (!OpenGL::isInitialized() && !OpenGL::init()) {
        std::free(framebuffer);
        screenshotPending = 0;
        return;
    }

    captureInProgress = 1;
    captureReentered = 0;
    const bool captured = OpenGL::captureFramebuffer(0, 0, width, height, framebuffer);
    const bool reentered = captureReentered != 0;
    captureInProgress = captureReentered = 0;

    if (reentered) {
        std::free(framebuffer);
        resetScreenshot();
        CCxAC_Print("CCxAC: capture ignoree, le jeu a redessine pendant la lecture.\n");
        sendBinaryMessage(CCXAC_MSG_SS_FAILED, "reentrant", 10);
        return;
    }
    if (!captured || !isEnabled()) {
        std::free(framebuffer);
        screenshotPending = 0;
        return;
    }

    unsigned char* flipped = (unsigned char*)std::malloc(bufferSize);
    if (!flipped) { std::free(framebuffer); screenshotPending = 0; return; }
    for (int y = 0; y < height; ++y) {
        std::memcpy(flipped + (size_t)y * rowSize,
                    framebuffer + (size_t)(height - 1 - y) * rowSize, rowSize);
    }
    std::free(framebuffer);

    int jpegSize = 0;
    unsigned char* jpeg = Screenshot::compressRawToJpeg(flipped, width, height, channels, quality, &jpegSize);
    std::free(flipped);
    if (!jpeg || jpegSize <= 0) { screenshotPending = 0; return; }

    sendScreenshotData(jpeg, jpegSize);
    std::free(jpeg);
}

void Client::sendScreenshotData(const void* data, int size) {
    if (!isEnabled() || !data || size <= 0 || size > CCXAC_SS_MAX_SIZE) {
        screenshotPending = 0;
        return;
    }
    if (TcpClient::isReady() && !TcpClient::isTransferring() &&
        TcpClient::sendScreenshot((const unsigned char*)data, size, deferredQuality)) {
        resetScreenshot();
        return;
    }
    resetScreenshot();
    pendingJpeg = (unsigned char*)std::malloc((size_t)size);
    if (!pendingJpeg) { screenshotPending = 0; return; }
    std::memcpy(pendingJpeg, data, (size_t)size);
    pendingJpegSize = size;
    pendingJpegOffset = 0;
    transferActive = 1;
    screenshotPending = 0;
}

void Client::sendScreenshotComplete() {
    if (!initialized) return;
    sendBinaryMessage(CCXAC_MSG_SS_COMPLETE, NULL, 0);
}

void Client::handleCvarRequest(const char* names, int length) {
    if (!isEnabled() || !names || length <= 0) return;
    char response[8192];
    int used = 0;
    int at = 0;
    while (at < length) {
        const char* name = names + at;
        const int nameLength = (int)std::strlen(name);
        if (nameLength <= 0) { ++at; continue; }
        at += nameLength + 1;
        if (nameLength >= 64) continue;

        char value[256];
        CCxAC_CvarGet(name, value, sizeof(value));
        /* Une valeur absente est renvoyée vide : le serveur ne sanctionne pas. */
        if ((int)std::strlen(value) > 255) value[255] = '\0';
        const int entry = nameLength + 1 + (int)std::strlen(value) + 1;
        if (used + entry > (int)sizeof(response)) {
            sendBinaryMessage(CCXAC_MSG_CVAR_RESPONSE, response, used);
            used = 0;
        }
        std::memcpy(response + used, name, (size_t)nameLength + 1);
        used += nameLength + 1;
        const int valueLength = (int)std::strlen(value);
        std::memcpy(response + used, value, (size_t)valueLength + 1);
        used += valueLength + 1;
    }
    if (used > 0) sendBinaryMessage(CCXAC_MSG_CVAR_RESPONSE, response, used);
}

void Client::frame() {
    /* Une capture peut redessiner le jeu récursivement : ne pas multiplier
     * les scans et heartbeats dans cette frame imbriquée. */
    if (captureInProgress) {
        captureReentered = 1;
        return;
    }
    if (!initialized) return;

    /* Un redémarrage de la timeline ne doit pas conserver les files en attente. */
    if (clientFrameTimeKnown && CCxAC_GameTime() < lastClientFrameTime) {
        clearModuleQueue();
        clearMemoryScan();
        AntiTamper::shutdown();
        initialModuleScanDone = 0;
    }
    lastClientFrameTime = CCxAC_GameTime();
    clientFrameTimeKnown = 1;

    /* Battement de cœur : toujours envoyé, même si le serveur ne l'annonce pas
     * encore, afin de recevoir son message STATUS. */
    if (!lastHeartbeat || CCxAC_GameTime() < lastHeartbeat ||
        CCxAC_GameTime() - lastHeartbeat > CCXAC_HEARTBEAT_INTERVAL) {
        sendHeartbeat();
        lastHeartbeat = CCxAC_GameTime();
    }

    if (!serverEnabled) {
        tcpStop();
        resetScreenshot();
        return;
    }

    tcpFrame();
    if (!initialized || !serverEnabled) return;

    applyForcedRules();
    if (captureDeferred) {
        captureDeferred = 0;
        captureScreenshot(deferredQuality);
        if (!initialized || !serverEnabled) return;
    }

    const unsigned int now = (unsigned int)CCxAC_Milliseconds();
    if (moduleScanEnabled) {
        processMemoryScan();
        if (!initialModuleScanDone || now - lastModuleScan >= CCXAC_MODULE_SCAN_INTERVAL) {
            scanAndSendModules();
            lastModuleScan = now;
            initialModuleScanDone = 1;
        }
        processModuleScan();
    } else {
        clearModuleQueue();
        clearMemoryScan();
        initialModuleScanDone = 0;
    }

    if (antiTamperEnabled) {
        AntiTamper::init();
        AntiTamper::check();
    } else {
        AntiTamper::shutdown();
    }

    /* Une détection confirmée passe avant la capture ; sinon deux morceaux de
     * 8 Kio par frame au maximum. */
    if (moduleScanEnabled && processMemoryHitQueue()) {
        return;
    }

    if (transferActive && pendingJpeg) {
        for (int sent = 0; sent < 2 && pendingJpegOffset < pendingJpegSize; ++sent) {
            int chunk = pendingJpegSize - pendingJpegOffset;
            if (chunk > CCXAC_SS_CHUNK_SIZE) chunk = CCXAC_SS_CHUNK_SIZE;
            sendBinaryMessage(CCXAC_MSG_SS_DATA, pendingJpeg + pendingJpegOffset, chunk);
            pendingJpegOffset += chunk;
        }
        if (pendingJpegOffset >= pendingJpegSize) {
            sendScreenshotComplete();
            resetScreenshot();
        }
        return;
    }

    if (moduleScanEnabled) {
        processMemoryQueue();
        processModuleQueue();
    }
}

} /* namespace ccxac */
