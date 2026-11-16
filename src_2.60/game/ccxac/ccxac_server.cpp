/*
 * CCxAC - module serveur (qagame).
 * Aucun accès à g_local.h : tout passe par ccxac_gbridge.h.
 */

#include "ccxac_server.h"
#include "ccxac_tcp_server.h"
#include "ccxac_gbridge.h"
#include "ccxac_md5_rules.h"
#include "ccxac_sig_rules.h"
#include "ccxac_jpeg_validation.h"
#include "ccxac_memory_rules.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace ccxac {

static const int kMaxClients = 64;

/* ---- Réglages (cvars lues une fois par frame) ---- */
struct Settings {
    int enable, moduleScan, antiTamper, autoBan, autoKick, require;
    int screenshotQuality, cvarScan, cvarScanWait, cvarScanDelay;
    int cvarScanInterval, cvarScanMaxWarnings, checkClientBinary;
    int heartbeatTimeout, heartbeatAdminExempt;
};
static Settings cfg;

static int cvarInt(const char* name) {
    char buf[64];
    CCxAC_GCvarGet(name, buf, sizeof(buf));
    return atoi(buf);
}

static int announcedEnable = -1;

static void refreshSettings() {
    cfg.enable              = cvarInt("n_CCxAC");
    if (announcedEnable != cfg.enable) {
        announcedEnable = cfg.enable;
        CCxAC_GCvarSet("sv_CCxAC", cfg.enable ? "1" : "0");
    }
    cfg.moduleScan          = cvarInt("n_CCxAC_ModuleScan");
    cfg.antiTamper          = cvarInt("n_CCxAC_AntiTamper");
    cfg.autoBan             = cvarInt("n_CCxAC_AutoBan");
    cfg.autoKick            = cvarInt("n_CCxAC_AutoKick");
    cfg.require             = cvarInt("n_CCxAC_Require");
    cfg.screenshotQuality   = cvarInt("n_CCxAC_ScreenshotQuality");
    cfg.cvarScan            = cvarInt("n_CCxAC_CvarScan");
    cfg.cvarScanWait        = cvarInt("n_CCxAC_CvarScanWait");
    cfg.cvarScanDelay       = cvarInt("n_CCxAC_CvarScanDelay");
    cfg.cvarScanInterval    = cvarInt("n_CCxAC_CvarScanInterval");
    cfg.cvarScanMaxWarnings = cvarInt("n_CCxAC_CvarScanMaxWarnings");
    cfg.checkClientBinary   = cvarInt("n_CCxAC_CheckClientBinary");
    cfg.heartbeatTimeout    = cvarInt("n_CCxAC_HeartbeatTimeout");
    cfg.heartbeatAdminExempt = cvarInt("n_CCxAC_HeartbeatAdminExempt");
}

/* ---- État par joueur ---- */
struct ModuleDigest {
    std::string md5, sha1, name;
};
static const size_t MAX_CACHED_MODULES = 1024;
static std::vector<ModuleDigest> moduleDigests[kMaxClients];
static size_t nextModuleDigest[kMaxClients];
static unsigned int validMd5Reports[kMaxClients];
static bool gamehackReported[kMaxClients];

struct Identity {
    char guid[34];
    char mac[19];
    char ip[19];
    char name[64];
};

struct PendingEvidence {
    bool pending;
    bool finished;
    bool ban;
    Identity identity;
    char reason[256];
    char details[512];
};
static PendingEvidence evidence[kMaxClients];

static md5rules::Rules md5Denylist;

enum MemoryScanState {
    MEMSCAN_NOT_REPORTED, MEMSCAN_SCANNING, MEMSCAN_COMPLETE,
    MEMSCAN_PARTIAL, MEMSCAN_UNSUPPORTED
};
static MemoryScanState memoryScanState[kMaxClients];
static bool memoryScanEnabled = false;

/* Limitation de débit des captures */
static int lastScreenshotTime[kMaxClients];
static int screenshotLastProgress[kMaxClients];
static int screenshotsThisHour[kMaxClients];
static int hourStartTime[kMaxClients];

static int lastCvarCheckTime = 0;
static bool initialized = false;

/* ---- Identité (guid/mac/ip de la base Nitmod) ---- */
static void readIdentity(int clientNum, Identity& id) {
    char raw[64];
    memset(&id, 0, sizeof(id));
    CCxAC_GClientName(clientNum, raw, sizeof(raw));
    md5rules::safeText(raw, id.name, sizeof(id.name), 63);
    CCxAC_GClientGuid(clientNum, id.guid, sizeof(id.guid));
    CCxAC_GClientMac(clientNum, id.mac, sizeof(id.mac));
    CCxAC_GClientIp(clientNum, id.ip, sizeof(id.ip));
}

/* ---- Journal ---- */
static void logAction(int clientNum, const char* name, const char* message) {
    char safeName[64], safeMessage[512], line[700], entry[800], path[256], stamp[64];
    md5rules::safeText(name, safeName, sizeof(safeName), 63);
    md5rules::safeText(message, safeMessage, sizeof(safeMessage), 511);
    snprintf(line, sizeof(line), "CCxAC: Client %d (%s): %s\n", clientNum, safeName, safeMessage);
    CCxAC_GPrint(line);
    CCxAC_GCvarGet("n_CCxAC_LogFile", path, sizeof(path));
    if (!path[0]) return;
    time_t now = time(NULL);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));
    snprintf(entry, sizeof(entry), "[%s] Client %d (%s): %s\n", stamp, clientNum, safeName, safeMessage);
    if (CCxAC_GFileAppend(path, entry, (int)strlen(entry)) <= 0)
        CCxAC_GPrint("CCxAC: Failed to write log file\n");
}

/* ---- Joueur actif ---- */
static bool activeHuman(int clientNum) {
    return initialized && cfg.enable &&
        clientNum >= 0 && clientNum < kMaxClients &&
        clientNum < CCxAC_GMaxClients() &&
        CCxAC_GClientConnected(clientNum) &&
        !CCxAC_GClientIsBot(clientNum);
}

static bool moduleScanActive(int clientNum) {
    return activeHuman(clientNum) && cfg.moduleScan && !gamehackReported[clientNum];
}

/* ---- Données par joueur ---- */
struct PlayerData {
    int clientNum;
    unsigned int status;               /* ccxacStatusFlags_t */
    int lastHeartbeat;
    int violations;
    bool violationReported[_CCXAC_VIOLATION_MAX];
    bool screenshotPending;
    int screenshotRequestTime;
    unsigned char* ssBuffer;
    int ssDataReceived;
    int ssDataExpected;
    bool scheduledScreenshot;
    int scheduledScreenshotTime;
    int scheduledScreenshotQuality;
    char screenshotReason[128];
    int scheduledBotSlot;
    int ssBotSlot;
    int lastViolation;
    int lastViolationTime;
};
static PlayerData playerData[kMaxClients];

/* ---- Envoi d'un message binaire au client ---- */
static void sendMessage(int clientNum, unsigned short type, const void* data, int dataLen) {
    static char buf[MAX_BINARY_MESSAGE];
    if (dataLen < 0 || (size_t)dataLen + sizeof(ccxacBinaryHeader_t) > sizeof(buf)) return;
    ccxacBinaryHeader_t h;
    h.magic = CCXAC_BINARY_MAGIC;
    h.type = type;
    h.dataLen = (unsigned short)dataLen;
    memcpy(buf, &h, sizeof(h));
    if (dataLen > 0) memcpy(buf + sizeof(h), data, (size_t)dataLen);
    CCxAC_GSendMessage(clientNum, buf, (int)sizeof(h) + dataLen);
}

/* ---- Demande de capture ---- */
static void sendScreenshotRequest(int clientNum, int quality, int botSlot = 0) {
    PlayerData& pd = playerData[clientNum];
    pd.ssBotSlot = botSlot;
    const int now = CCxAC_GGameTime();
    int q = quality;
    if (q < CCXAC_SS_QUALITY_MIN || q > CCXAC_SS_QUALITY_MAX) q = CCXAC_SS_QUALITY_DEFAULT;
    pd.screenshotPending = true;
    pd.screenshotRequestTime = now;
    screenshotLastProgress[clientNum] = now;
    pd.ssDataReceived = 0;
    pd.ssDataExpected = 0;
    sendMessage(clientNum, CCXAC_MSG_SS_REQUEST, &q, (int)sizeof(q));
}

/* ---- Affichage formaté ---- */
static void gprintf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    CCxAC_GPrint(buf);
}

/* Déclarations provisoires : définies avec le bloc violations/sanctions
 * (les valeurs par défaut ne sont PAS répétées à la définition). */
static void finishEvidence(int clientNum, const char* details, bool dropClient = true, bool announce = true);
static void reportViolation(int clientNum, int type, const char* details);
static bool saveScreenshot(int clientNum, const unsigned char* data, int size);
static void startForcedCvars(int clientNum);

/* ---- Captures : demande ---- */
void Server::requestScreenshot(int clientNum, int quality, const char* reason) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    if (clientNum >= CCxAC_GMaxClients() || !CCxAC_GClientConnected(clientNum)) return;
    int botSlot = 0;
    if (CCxAC_GClientIsBot(clientNum)) {
        const int viewer = CCxAC_GFindSpectator(clientNum);
        if (viewer < 0 || !activeHuman(viewer)) {
            gprintf("CCxAC: Nobody is spectating bot (client %d), no screenshot possible\n", clientNum);
            return;
        }
        gprintf("CCxAC: Screenshot of bot %d requested through spectator %d\n", clientNum, viewer);
        botSlot = clientNum + 1;
        clientNum = viewer;
    }
    PlayerData& pd = playerData[clientNum];
    const int now = CCxAC_GGameTime();
    if (pd.screenshotPending || evidence[clientNum].pending || evidence[clientNum].finished) {
        gprintf("CCxAC: Screenshot already pending for client %d\n", clientNum);
        return;
    }
    if (lastScreenshotTime[clientNum] > 0 &&
        now - lastScreenshotTime[clientNum] < CCXAC_SS_MIN_INTERVAL) {
        gprintf("CCxAC: Rate limited - screenshot for client %d rejected (wait %d ms)\n", clientNum,
                CCXAC_SS_MIN_INTERVAL - (now - lastScreenshotTime[clientNum]));
        return;
    }
    if (now - hourStartTime[clientNum] >= 3600000) {
        hourStartTime[clientNum] = now;
        screenshotsThisHour[clientNum] = 0;
    }
    if (screenshotsThisHour[clientNum] >= CCXAC_SS_MAX_PER_HOUR) {
        gprintf("CCxAC: Rate limited - hourly quota exceeded for client %d (%d/%d)\n", clientNum,
                screenshotsThisHour[clientNum], CCXAC_SS_MAX_PER_HOUR);
        return;
    }
    if (quality < CCXAC_SS_QUALITY_MIN) quality = CCXAC_SS_QUALITY_MIN;
    if (quality > CCXAC_SS_QUALITY_MAX) quality = CCXAC_SS_QUALITY_MAX;
    const int randomDelay = botSlot ? 0 : rand() % 10000; /* 0-10 s : anti-timing */
    pd.scheduledScreenshot = true;
    pd.scheduledScreenshotTime = now + randomDelay;
    pd.scheduledScreenshotQuality = quality;
    pd.scheduledBotSlot = botSlot;
    snprintf(pd.screenshotReason, sizeof(pd.screenshotReason), "%s",
             reason ? reason : "Requested by admin");
    gprintf("CCxAC: Scheduled screenshot for client %d in %d ms (quality: %d)\n",
            clientNum, randomDelay, quality);
}

void Server::requestScreenshotAll(int quality, const char* reason) {
    if (!initialized || !cfg.enable) return;
    CCxAC_GPrint("CCxAC: Requesting screenshots from all players\n");
    const int max = CCxAC_GMaxClients();
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (!CCxAC_GClientConnected(i)) continue;
        requestScreenshot(i, quality, reason);
    }
}

/* ---- Captures : réception ---- */
static void screenshotProgress(int clientNum) {
    if (activeHuman(clientNum) && playerData[clientNum].screenshotPending)
        screenshotLastProgress[clientNum] = CCxAC_GGameTime();
}

static void handleScreenshotData(int clientNum, const void* data, int size) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    PlayerData& pd = playerData[clientNum];
    if (!pd.screenshotPending) return;
    if (!pd.ssBuffer) {
        pd.ssBuffer = (unsigned char*)malloc(CCXAC_SS_MAX_SIZE);
        if (!pd.ssBuffer) {
            pd.screenshotPending = false;
            finishEvidence(clientNum, "Screenshot unavailable: allocation failed");
            return;
        }
    }
    if (!data || size <= 0) return;
    if (size > CCXAC_SS_MAX_SIZE - pd.ssDataReceived) {
        free(pd.ssBuffer);
        pd.ssBuffer = NULL;
        pd.screenshotPending = false;
        if (evidence[clientNum].pending)
            finishEvidence(clientNum, "Screenshot unavailable: upload too large");
        else
            reportViolation(clientNum, CCXAC_VIOLATION_SS_BLOCKED, "Screenshot too large");
        return;
    }
    screenshotProgress(clientNum);
    memcpy(pd.ssBuffer + pd.ssDataReceived, data, (size_t)size);
    pd.ssDataReceived += size;
}

/* Capture interrompue par une réentrée du moteur de rendu : ni triche ni preuve. */
static void handleScreenshotFailed(int clientNum, const char* reason) {
    if (!activeHuman(clientNum) || !reason || strcmp(reason, "reentrant") != 0) return;
    PlayerData& pd = playerData[clientNum];
    if (!pd.screenshotPending) return;
    const int now = CCxAC_GGameTime();
    if (pd.ssBuffer) free(pd.ssBuffer);
    pd.ssBuffer = NULL;
    pd.screenshotPending = pd.scheduledScreenshot = false;
    pd.ssDataReceived = pd.ssDataExpected = pd.screenshotRequestTime = 0;
    screenshotLastProgress[clientNum] = 0;
    pd.status &= ~(unsigned int)CCXAC_STATUSFLAG_CLEAN;
    lastScreenshotTime[clientNum] = now;
    ++screenshotsThisHour[clientNum];

    Identity id;
    readIdentity(clientNum, id);
    const char* message = "Screenshot unavailable: reentrant capture (unverified)";
    logAction(clientNum, id.name, message);
    char alert[640];
    snprintf(alert, sizeof(alert), "^9[CCxAC] ^7Client %d (%s): %s\n", clientNum, id.name, message);
    CCxAC_GAlertAdmins(alert);
    finishEvidence(clientNum, "Screenshot unavailable: reentrant capture");
}

/* Fin de capture : validation JPEG, quotas, sauvegarde, clôture de la preuve. */
static void handleScreenshotComplete(int clientNum) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    PlayerData& pd = playerData[clientNum];
    if (!pd.screenshotPending || !pd.ssBuffer) return;
    if (!jpeg::valid(pd.ssBuffer, (size_t)pd.ssDataReceived)) {
        free(pd.ssBuffer);
        pd.ssBuffer = NULL;
        pd.screenshotPending = false;
        if (evidence[clientNum].pending)
            finishEvidence(clientNum, "Screenshot unavailable: invalid JPEG data");
        else
            reportViolation(clientNum, CCXAC_VIOLATION_SS_BLOCKED, "Invalid screenshot data (not JPEG)");
        return;
    }
    lastScreenshotTime[clientNum] = CCxAC_GGameTime();
    ++screenshotsThisHour[clientNum];
    const bool saved = saveScreenshot(clientNum, pd.ssBuffer, pd.ssDataReceived);
    free(pd.ssBuffer);
    pd.ssBuffer = NULL;
    pd.screenshotPending = false;
    finishEvidence(clientNum, saved ? "Screenshot saved" : "Screenshot unavailable: file write failed");
}

/* ---- Transport TCP des captures ---- */
bool Server::screenshotTransferPending(int clientNum, int* requestTime) {
    if (clientNum < 0 || clientNum >= kMaxClients) return false;
    const PlayerData& pd = playerData[clientNum];
    if (!pd.screenshotPending) return false;
    if (requestTime) *requestTime = pd.screenshotRequestTime;
    return true;
}

void Server::screenshotTransferProgress(int clientNum) {
    screenshotProgress(clientNum);
}

void Server::screenshotTransferReceived(int clientNum, const unsigned char* data, int size) {
    handleScreenshotData(clientNum, data, size);
    handleScreenshotComplete(clientNum);
}

/* ---- Battement de cœur ---- */
static void handleHeartbeat(int clientNum) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    PlayerData& pd = playerData[clientNum];
    pd.lastHeartbeat = CCxAC_GGameTime();
    pd.status |= CCXAC_STATUSFLAG_HEARTBEAT;
    pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE] = false;
}

/* ---- Sanctions : kick = trap_DropClient ; ban = séquence de ban d'origine (pont C) ---- */
static void kickPlayer(int clientNum, const char* reason) {
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    gprintf("CCxAC: Kicking client %d: %s\n", clientNum, reason ? reason : "CCxAC Violation");
    CCxAC_GKick(clientNum, reason ? reason : "^9CCxAC VIOLATION");
}

static bool banPlayer(int clientNum, const Identity& id, const char* reason) {
    if (!id.guid[0]) {
        logAction(clientNum, id.name,
                  "Permanent ban NOT saved (guid unavailable); kick only");
        return false;
    }
    if (!CCxAC_GBan(clientNum, id.guid, reason)) {
        logAction(clientNum, id.name,
                  "Permanent ban NOT saved (database unavailable); kick only");
        return false;
    }
    logAction(clientNum, id.name, "Permanent ban submitted");
    return true;
}

/* ---- Violations ---- */
static void recordViolation(int clientNum, int type, const char* details, bool notifyAdmins) {
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    if (clientNum >= CCxAC_GMaxClients() || !CCxAC_GClientConnected(clientNum)) return;
    PlayerData& pd = playerData[clientNum];
    pd.violations++;
    pd.lastViolation = type;
    pd.lastViolationTime = CCxAC_GGameTime();
    pd.status |= CCXAC_STATUSFLAG_FLAGGED;
    pd.status &= ~(unsigned int)CCXAC_STATUSFLAG_CLEAN;

    Identity id;
    readIdentity(clientNum, id);
    char safeDetails[256], text[320];
    md5rules::safeText(details ? details : "", safeDetails, sizeof(safeDetails), 255);
    snprintf(text, sizeof(text), "VIOLATION type %d: %s", type, safeDetails);
    logAction(clientNum, id.name, text);
    if (notifyAdmins) {
        char alert[512];
        snprintf(alert, sizeof(alert), "^9[CCxAC] ^7GAMEHACK: %s (%d): %s\n",
                 id.name, clientNum, safeDetails);
        CCxAC_GAlertAdmins(alert);
    }
}

/* Preuve : capture d'abord, sanction ensuite. */
static void beginEvidence(int clientNum, bool ban, const char* reason, const char* details) {
    if (!activeHuman(clientNum)) return;
    PendingEvidence& action = evidence[clientNum];
    if (action.finished) return;
    if (action.pending) {
        action.ban = action.ban || ban;  /* un verdict plus fort améliore un kick en attente */
        return;
    }
    action.pending = true;
    action.ban = ban;
    readIdentity(clientNum, action.identity);
    md5rules::safeText(reason ? reason : "Cheating detected", action.reason, sizeof(action.reason), 128);
    md5rules::safeText(details ? details : action.reason, action.details, sizeof(action.details), 255);

    PlayerData& pd = playerData[clientNum];
    snprintf(pd.screenshotReason, sizeof(pd.screenshotReason), "%s", action.details);
    pd.scheduledScreenshot = false;
    if (!pd.screenshotPending) sendScreenshotRequest(clientNum, CCXAC_SS_QUALITY_DEFAULT);
    logAction(clientNum, action.identity.name,
              ban ? "Cheat detected: awaiting screenshot before permanent ban"
                  : "Cheat detected: awaiting screenshot before kick");
}

static void finishEvidence(int clientNum, const char* outcome, bool drop, bool refreshIdentity) {
    if (clientNum < 0 || clientNum >= kMaxClients || !evidence[clientNum].pending) return;
    PendingEvidence action = evidence[clientNum];
    const bool connected = clientNum < CCxAC_GMaxClients() && CCxAC_GClientConnected(clientNum);
    if (refreshIdentity && !action.identity.guid[0] && connected)
        readIdentity(clientNum, action.identity);
    evidence[clientNum].pending = false;
    evidence[clientNum].finished = true;
    PlayerData& pd = playerData[clientNum];
    pd.screenshotPending = pd.scheduledScreenshot = false;
    if (pd.ssBuffer) free(pd.ssBuffer);
    pd.ssBuffer = NULL;
    pd.ssDataReceived = pd.ssDataExpected = 0;

    logAction(clientNum, action.identity.name, outcome);
    char full[300];
    snprintf(full, sizeof(full), "^9CCxAC VIOLATION: %s", action.reason);
    bool banned = false;
    if (action.ban && banPlayer(clientNum, action.identity, full)) {
        pd.status |= CCXAC_STATUSFLAG_BANNED;
        banned = true;
    }
    /* L'état est vidé AVANT le drop : le moteur peut rappeler ClientDisconnect. */
    if (drop && !banned && connected) kickPlayer(clientNum, full);
}

static void handleViolation(int clientNum, int type, const char* details) {
    if (type == CCXAC_VIOLATION_GAMEHACK) {
        Server::reportGamehack(clientNum, details);
        return;
    }
    if (clientNum < 0 || clientNum >= kMaxClients || clientNum >= CCxAC_GMaxClients() ||
        !CCxAC_GClientConnected(clientNum) ||
        type <= CCXAC_VIOLATION_NONE || type >= _CCXAC_VIOLATION_MAX) return;
    recordViolation(clientNum, type, details, false);
    /* Un timeout sans rapport ne doit pas interrompre une preuve en cours. */
    if (evidence[clientNum].pending || evidence[clientNum].finished) return;

    const bool ban = cfg.autoBan != 0;
    if (!ban && !cfg.autoKick) return;
    char safe[256], reason[300];
    md5rules::safeText(details ? details : "Cheating detected", safe, sizeof(safe), 255);
    snprintf(reason, sizeof(reason), "^9CCxAC VIOLATION: %s", safe);
    /* Absence de réponse ou de capture : pas une triche confirmée, kick sans ban. */
    if (type == CCXAC_VIOLATION_NO_RESPONSE || type == CCXAC_VIOLATION_SS_BLOCKED)
        kickPlayer(clientNum, reason);
    else
        beginEvidence(clientNum, ban, safe, safe);
}

static void reportViolation(int clientNum, int type, const char* details) {
    if (type == CCXAC_VIOLATION_GAMEHACK) {
        Server::reportGamehack(clientNum, details);
        return;
    }
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    handleViolation(clientNum, type, details);
}

void Server::reportGamehack(int clientNum, const char* details) {
    if (!activeHuman(clientNum) || gamehackReported[clientNum]) return;
    gamehackReported[clientNum] = true;
    char report[300];
    snprintf(report, sizeof(report), "GAMEHACK: %s", details ? details : "Detected game modification");
    recordViolation(clientNum, CCXAC_VIOLATION_GAMEHACK, report, true);
    beginEvidence(clientNum, cfg.autoBan != 0, "GAMEHACK", report);
}

/* ---- Sauvegarde d'une capture : CCxAC/screenshots/<date>_<guid8>.jpg + .txt ---- */
static bool saveScreenshot(int clientNum, const unsigned char* data, int size) {
    if (clientNum < 0 || clientNum >= kMaxClients || !data || size <= 0) return false;
    const int subject = playerData[clientNum].ssBotSlot ? playerData[clientNum].ssBotSlot - 1 : clientNum;
    Identity id;
    readIdentity(subject, id);

    char guid8[9] = "UNKNOWN";
    const size_t gl = strlen(id.guid);
    if (gl >= 8) {
        memcpy(guid8, id.guid + gl - 8, 8);
        guid8[8] = '\0';
        for (int i = 0; i < 8; ++i)
            if (!isalnum((unsigned char)guid8[i])) guid8[i] = '_';
    }

    time_t raw = time(NULL);
    struct tm* ti = localtime(&raw);
    if (!ti) return false;
    char stamp[32], dateStr[32];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", ti);
    strftime(dateStr, sizeof(dateStr), "%m-%d-%y %H:%M:%S", ti);

    char base[96], jpgPath[160], txtPath[160];
    snprintf(base, sizeof(base), "%s_%s", stamp, guid8);
    snprintf(jpgPath, sizeof(jpgPath), "CCxAC/screenshots/%s.jpg", base);
    snprintf(txtPath, sizeof(txtPath), "CCxAC/screenshots/%s.txt", base);

    if (CCxAC_GFileWrite(jpgPath, (const char*)data, size) != size) return false;
    char msg[256];
    snprintf(msg, sizeof(msg), "Screenshot file saved: %s", jpgPath);
    logAction(subject, id.name, msg);

    char ipNoPort[32];
    snprintf(ipNoPort, sizeof(ipNoPort), "%s", id.ip);
    char* colon = strchr(ipNoPort, ':');
    if (colon) *colon = '\0';

    char clientVersion[128];
    CCxAC_GClientInfoValue(clientNum, "cg_etVersion", clientVersion, sizeof(clientVersion));

    const PlayerData& pd = playerData[clientNum];
    const char* reason = pd.screenshotReason[0] ? pd.screenshotReason : "Requested by admin";

    char txt[1024];
    snprintf(txt, sizeof(txt),
             "Date: %s\nFile: %s.jpg\nPlayer: %s\nIP: %s\nGUID: %s\nMAC: %s\nClient: %s\nReason: %s\n",
             dateStr, base, id.name, ipNoPort, id.guid, id.mac, clientVersion, reason);
    CCxAC_GFileWrite(txtPath, txt, (int)strlen(txt));
    return true;
}

/* ---- Surveillance : heartbeat ----
 * Un client sans CCxAC (client Nitmod d'origine, navigateur WASM) n'envoie
 * jamais de HELLO ni de heartbeat : il n'est sanctionné que si n_CCxAC_Require = 1. */
static void checkHeartbeats() {
    int timeout = cfg.heartbeatTimeout;
    if (timeout <= 0) timeout = CCXAC_HEARTBEAT_TIMEOUT;
    const int now = CCxAC_GGameTime();
    const int max = CCxAC_GMaxClients();
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (!activeHuman(i)) continue;
        PlayerData& pd = playerData[i];
        /* Une horloge serveur qui recule ne doit pas garder une échéance future. */
        if (now < pd.lastHeartbeat) {
            pd.lastHeartbeat = now;
            pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE] = false;
        }
        const bool hasClient = (pd.status & (CCXAC_STATUSFLAG_HELLO | CCXAC_STATUSFLAG_HEARTBEAT)) != 0;
        if (!hasClient && !cfg.require) continue;
        /* Les admins (permission 0xd) ne sont pas sanctionnes pour heartbeat manquant. */
        if (cfg.heartbeatAdminExempt && CCxAC_GIsAdmin(i)) continue;
        if (now - pd.lastHeartbeat > timeout &&
            !pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE]) {
            /* Marqué AVANT : le kick vide l'état du joueur. */
            pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE] = true;
            reportViolation(i, CCXAC_VIOLATION_NO_RESPONSE,
                            hasClient ? "Heartbeat timeout" : "CCxAC client required");
        }
    }
}

/* ---- Surveillance : captures bloquées ou interrompues ---- */
static void checkTimeouts() {
    const int now = CCxAC_GGameTime();
    const int max = CCxAC_GMaxClients();
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (!activeHuman(i)) continue;
        PlayerData& pd = playerData[i];
        if (!pd.screenshotPending) continue;
        const int elapsed = now - pd.screenshotRequestTime;
        const int inactive = now - screenshotLastProgress[i];
        if (inactive < 0 || elapsed < 0 || inactive > 30000 || elapsed > 180000) {
            if (pd.ssBuffer) {
                free(pd.ssBuffer);
                pd.ssBuffer = NULL;
            }
            pd.screenshotPending = false;
            if (evidence[i].pending)
                finishEvidence(i, "Screenshot unavailable: upload timeout");
            else
                reportViolation(i, CCXAC_VIOLATION_SS_BLOCKED, "Screenshot request timeout");
        }
    }
}

/* ---- Fichiers de règles ----
 * Contrat du pont : CCxAC_GFileRead renvoie le nombre d'octets lus,
 * -1 si le fichier est absent ou illisible, -2 s'il dépasse la taille du tampon. */
static char ruleBuffer[md5rules::MAX_FILE_BYTES + 1];

static int readRuleFile(const char* path) {
    if (!path || !path[0]) return -1;
    const int n = CCxAC_GFileRead(path, ruleBuffer, (int)md5rules::MAX_FILE_BYTES);
    if (n < 0) return -1;
    ruleBuffer[n] = '\0';
    return n;
}

/* ---- Scan de cvars de triche (cvar,action) ---- */
struct CheatCvar {
    char name[64];
    char action[16];   /* "kick", "ban", "log", "none" */
};
static std::vector<CheatCvar> cheatCvars;

static void loadCheatCvarConfig(const char* filename) {
    const int n = readRuleFile(filename);
    if (n < 0) {
        gprintf("CCxAC: Cannot read cheat CVAR list %s; keeping %d active entries\n",
                filename ? filename : "(none)", (int)cheatCvars.size());
        return;
    }
    std::vector<CheatCvar> parsed;
    for (char* line = strtok(ruleBuffer, "\n"); line; line = strtok(NULL, "\n")) {
        while (*line == ' ' || *line == '\t') ++line;
        if (*line == '/' || *line == '#' || *line == '\r' || *line == '\0') continue;
        CheatCvar c;
        memset(&c, 0, sizeof(c));
        if (sscanf(line, "%63[^,],%15s", c.name, c.action) == 2) parsed.push_back(c);
    }
    cheatCvars.swap(parsed);
    gprintf("CCxAC: Loaded %d cheat CVARs from %s\n", (int)cheatCvars.size(), filename);
}

/* Envoi des noms par lots (séparés par NUL) aux clients qui ont envoyé HELLO. */
static void requestCheatCvarScan(int clientNum) {
    if (!activeHuman(clientNum) || cheatCvars.empty()) return;
    if (!(playerData[clientNum].status & CCXAC_STATUSFLAG_HELLO)) return;
    char buf[CCXAC_CVAR_BATCH * 64];
    size_t used = 0;
    int count = 0;
    for (size_t i = 0; i < cheatCvars.size(); ++i) {
        const size_t len = strlen(cheatCvars[i].name) + 1;
        memcpy(buf + used, cheatCvars[i].name, len);
        used += len;
        if (++count == CCXAC_CVAR_BATCH || i + 1 == cheatCvars.size()) {
            sendMessage(clientNum, CCXAC_MSG_CVAR_REQUEST, buf, (int)used);
            used = 0;
            count = 0;
        }
    }
}

/* Réponse du client : une cvar de triche présente et non vide déclenche l'action. */
static void handleCheatCvarResponse(int clientNum, const char* cvarName, const char* value) {
    if (!activeHuman(clientNum) || !cvarName || !value || evidence[clientNum].finished) return;
    if (!value[0]) return;  /* cvar absente : normal */
    for (size_t i = 0; i < cheatCvars.size(); ++i) {
        const CheatCvar& c = cheatCvars[i];
        if (strcasecmp(c.name, cvarName) != 0) continue;
        char details[256];
        snprintf(details, sizeof(details), "Cheat CVAR detected: '%s' = '%s'", cvarName, value);
        const bool isBan = strcasecmp(c.action, "ban") == 0;
        const bool isKick = strcasecmp(c.action, "kick") == 0;
        if (isBan || isKick) {
            if (!evidence[clientNum].pending)
                recordViolation(clientNum, CCXAC_VIOLATION_CVAR, details, false);
            beginEvidence(clientNum, isBan, "Cheat CVAR detected", details);
        } else if (strcasecmp(c.action, "none") != 0) {
            recordViolation(clientNum, CCXAC_VIOLATION_CVAR, details, false);
        }
        return;
    }
}

/* Défaut (a) corrigé : toute réponse de cvar passe par le scan de triche. */
static void handleCvarResponse(int clientNum, const char* cvarName, const char* value) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients || !cvarName || !value) return;
    handleCheatCvarResponse(clientNum, cvarName, value);
}

/* ---- Signatures de modules (type,nom,sha1,action) ---- */
struct CheatSignature {
    char type[16];      /* "dll", "exe", "process" */
    char name[256];
    char checksum[64];  /* SHA1 hexadécimal ou "*" */
    char action[16];    /* "kick", "ban", "log", "none" */
};
static std::vector<CheatSignature> cheatSignatures;

static void loadCheatDatabase(const char* filename) {
    const int n = readRuleFile(filename);
    if (n < 0) {
        gprintf("CCxAC: Cannot read cheat database %s; keeping %d active signatures\n",
                filename ? filename : "(none)", (int)cheatSignatures.size());
        return;
    }
    std::vector<CheatSignature> parsed;
    int nameOnly = 0, rejected = 0;
    for (char* line = strtok(ruleBuffer, "\n"); line; line = strtok(NULL, "\n")) {
        while (*line == ' ' || *line == '\t') ++line;
        if (*line == '/' || *line == '#' || *line == '\r' || *line == '\0') continue;
        CheatSignature sig;
        memset(&sig, 0, sizeof(sig));
        if (sscanf(line, "%15[^,],%255[^,],%63[^,],%15s", sig.type, sig.name, sig.checksum, sig.action) != 4)
            continue;
        sigrules::trim(sig.type);
        sigrules::trim(sig.name);
        sigrules::trim(sig.checksum);
        const char* error = sigrules::checkRule(sig.type, sig.name, sig.checksum);
        if (error) {
            gprintf("CCxAC: Ignoring cheat rule '%s,%s,%s': %s\n", sig.type, sig.name, sig.checksum, error);
            ++rejected;
            continue;
        }
        if (!strcmp(sig.checksum, "*") &&
            (!strcasecmp(sig.action, "ban") || !strcasecmp(sig.action, "kick"))) {
            /* Nom seul, sans empreinte : jamais de sanction automatique (journal seulement). */
            gprintf("CCxAC: Cheat rule '%s,%s,*,%s' has no SHA1: it will only be logged, never sanctioned\n",
                    sig.type, sig.name, sig.action);
            ++nameOnly;
        }
        parsed.push_back(sig);
    }
    cheatSignatures.swap(parsed);
    gprintf("CCxAC: Loaded %d cheat signatures from %s (%d name-only log-only, %d rejected)\n",
            (int)cheatSignatures.size(), filename, nameOnly, rejected);
}

/* ---- Liste noire MD5 ---- */
static void checkCachedModuleMd5(int clientNum) {
    if (!moduleScanActive(clientNum)) return;
    for (size_t i = 0; i < moduleDigests[clientNum].size(); ++i) {
        const ModuleDigest& m = moduleDigests[clientNum][i];
        const md5rules::Entry* match = md5rules::find(md5Denylist, m.md5.c_str());
        if (!match) continue;
        char name[128], details[300];
        md5rules::safeText(m.name.c_str(), name, sizeof(name), 127);
        if (match->label[0])
            snprintf(details, sizeof(details), "MD5 %s module %s [%s]", m.md5.c_str(), name, match->label);
        else
            snprintf(details, sizeof(details), "MD5 %s module %s", m.md5.c_str(), name);
        Server::reportGamehack(clientNum, details);
        return;
    }
}

static bool loadMd5Config(const char* filename) {
    const int n = readRuleFile(filename);
    if (n < 0) {
        gprintf("CCxAC: Cannot read MD5 list %s (missing, unreadable or over 1 MiB); keeping %u active hashes\n",
                filename ? filename : "(none)", md5Denylist.count);
        return false;
    }
    size_t line = 0;
    const char* error = NULL;
    if (!md5rules::parse(ruleBuffer, n, md5Denylist, line, error)) {
        gprintf("CCxAC: Invalid MD5 list %s:%d: %s; keeping %u active hashes\n",
                filename, (int)line, error ? error : "?", md5Denylist.count);
        return false;
    }
    gprintf("CCxAC: Loaded %u MD5 hashes from %s\n", md5Denylist.count, filename);
    for (int i = 0; i < kMaxClients; ++i) checkCachedModuleMd5(i);
    return true;
}

/* ---- Scan mémoire : état annoncé par le client (information seulement) ---- */
static void handleMemoryStatus(int clientNum, const char* status) {
    if (!moduleScanActive(clientNum) || !status) return;
    MemoryScanState state;
    if (!strcmp(status, "scanning")) state = MEMSCAN_SCANNING;
    else if (!strcmp(status, "complete")) state = MEMSCAN_COMPLETE;
    else if (!strcmp(status, "partial")) state = MEMSCAN_PARTIAL;
    else if (!strcmp(status, "unsupported")) state = MEMSCAN_UNSUPPORTED;
    else return;
    /* Annoncer ses capacités n'est pas une attestation : aucune pénalité de délai. */
    memoryScanState[clientNum] = state;
}

static const char* memoryStatusString(int clientNum) {
    if (clientNum < 0 || clientNum >= kMaxClients) return "invalid";
    switch (memoryScanState[clientNum]) {
        case MEMSCAN_SCANNING:    return "scanning";
        case MEMSCAN_COMPLETE:    return "complete";
        case MEMSCAN_PARTIAL:     return "partial";
        case MEMSCAN_UNSUPPORTED: return "unsupported";
        default:                  return "not reported";
    }
}

/* ---- Signatures de modules ---- */
static void checkModuleSignature(int clientNum, const char* moduleName, const char* checksum) {
    if (!moduleScanActive(clientNum) || !moduleName || !checksum || evidence[clientNum].finished) return;
    char digest[41];
    if (!md5rules::validBasename(moduleName) ||
        !md5rules::normalizeHash(checksum, 40, digest, sizeof(digest))) return;

    /* Une règle confirmée (nom + SHA1) l'emporte sur une règle « nom seul » placée avant elle. */
    const CheatSignature* confirmed = NULL;
    const CheatSignature* unconfirmed = NULL;
    for (size_t i = 0; i < cheatSignatures.size(); ++i) {
        const CheatSignature& sig = cheatSignatures[i];
        const sigrules::Verdict v = sigrules::evaluate(sig.type, sig.name, sig.checksum, moduleName, digest);
        if (v == sigrules::CONFIRMED) { confirmed = &sig; break; }
        if (v == sigrules::LOG_ONLY && !unconfirmed) unconfirmed = &sig;
    }

    char safeName[128], details[512];
    md5rules::safeText(moduleName, safeName, sizeof(safeName), 127);

    if (!confirmed) {
        /* Nom correspondant, empreinte inconnue : détection ambiguë.
         * Journal seulement : ni violation, ni capture, ni kick, ni ban. */
        if (unconfirmed && strcasecmp(unconfirmed->action, "none") != 0) {
            snprintf(details, sizeof(details),
                     "Module %s (SHA1: %s) matches rule name %s but SHA1 is unknown: logged only, no sanction",
                     safeName, digest, unconfirmed->name);
            logAction(clientNum, "", details);
        }
        return;
    }

    snprintf(details, sizeof(details), "Cheat module detected: %s (SHA1: %s)", safeName, digest);
    const bool isBan = strcasecmp(confirmed->action, "ban") == 0;
    const bool isKick = strcasecmp(confirmed->action, "kick") == 0;
    if (isBan || isKick) {
        if (!evidence[clientNum].pending)
            recordViolation(clientNum, CCXAC_VIOLATION_CHECKSUM, details, false);
        beginEvidence(clientNum, isBan, "Cheat module detected", details);
    } else if (strcasecmp(confirmed->action, "none") != 0) {
        recordViolation(clientNum, CCXAC_VIOLATION_CHECKSUM, details, false);
    }
}

/* Module signalé par le client : liste noire MD5 d'abord, puis cache, puis signatures. */
static void handleModuleMd5(int clientNum, const char* md5, const char* sha1, const char* encodedBasename) {
    if (!moduleScanActive(clientNum) || !md5 || !sha1 || !encodedBasename) return;
    char md5n[33], sha1n[41], name[128];
    if (!md5rules::normalizeHash(md5, 32, md5n, sizeof(md5n)) ||
        !md5rules::normalizeHash(sha1, 40, sha1n, sizeof(sha1n)) ||
        !md5rules::decodeBasename(encodedBasename, name, sizeof(name))) return;
    if (validMd5Reports[clientNum] != 0xFFFFFFFFu) ++validMd5Reports[clientNum];

    /* Vérifié avant la mise en cache : un flot d'autres rapports ne cache aucune correspondance. */
    const md5rules::Entry* match = md5rules::find(md5Denylist, md5n);
    if (match) {
        char safe[128], details[300];
        md5rules::safeText(name, safe, sizeof(safe), 127);
        if (match->label[0])
            snprintf(details, sizeof(details), "MD5 %s module %s [%s]", md5n, safe, match->label);
        else
            snprintf(details, sizeof(details), "MD5 %s module %s", md5n, safe);
        Server::reportGamehack(clientNum, details);
        return;
    }
    std::vector<ModuleDigest>& cached = moduleDigests[clientNum];
    for (size_t i = 0; i < cached.size(); ++i)
        if (cached[i].md5 == md5n && cached[i].sha1 == sha1n && cached[i].name == name) return;
    ModuleDigest m;
    m.md5 = md5n;
    m.sha1 = sha1n;
    m.name = name;
    if (cached.size() < MAX_CACHED_MODULES) {
        cached.push_back(m);
    } else {
        cached[nextModuleDigest[clientNum]] = m;
        nextModuleDigest[clientNum] = (nextModuleDigest[clientNum] + 1) % MAX_CACHED_MODULES;
    }
    checkModuleSignature(clientNum, name, sha1n);
}

/* ---- Empreintes mémoire connues (identifiants fixes) ---- */
static void handleMemoryHit(int clientNum, const char* ruleId) {
    if (!moduleScanActive(clientNum) || !ruleId || strlen(ruleId) > 31) return;
    const char* label = memoryrules::knownRuleLabel(ruleId);
    if (!label) return;
    /* Seuls des identifiants fixes traversent le protocole : le texte est fourni par le serveur. */
    char details[128];
    snprintf(details, sizeof(details), "Memory fingerprint %s [%s]", ruleId, label);
    Server::reportGamehack(clientNum, details);
}

/* ---- État annoncé au client : bits + version ---- */
static void sendStatus(int clientNum) {
    char payload[16];
    payload[0] = (char)((cfg.enable ? CCXAC_STATUS_ENABLED : 0) |
                        (cfg.moduleScan ? CCXAC_STATUS_MODULES : 0) |
                        (cfg.antiTamper ? CCXAC_STATUS_ANTITAMPER : 0));
    snprintf(payload + 1, sizeof(payload) - 1, "%s", CCXAC_VERSION_STRING);
    sendMessage(clientNum, CCXAC_MSG_STATUS, payload, 1 + (int)strlen(payload + 1) + 1);
}

/* Prochain scan de cvars de triche, par joueur (remis à zéro à la déconnexion). */
static int cheatCvarScanAt[kMaxClients];

/* HELLO : cgame (re)démarre. Les modules rapportés avant ce point sont périmés. */
static void handleHello(int clientNum) {
    PlayerData& pd = playerData[clientNum];
    const int now = CCxAC_GGameTime();
    pd.status |= CCXAC_STATUSFLAG_CONNECTED | CCXAC_STATUSFLAG_HELLO;
    pd.status &= ~(unsigned int)CCXAC_STATUSFLAG_CLEAN;
    pd.lastHeartbeat = now;
    pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE] = false;
    moduleDigests[clientNum].clear();
    nextModuleDigest[clientNum] = 0;
    validMd5Reports[clientNum] = 0;
    memoryScanState[clientNum] = MEMSCAN_NOT_REPORTED;
    cheatCvarScanAt[clientNum] = now + (cfg.cvarScanWait > 0 ? cfg.cvarScanWait : 10000);
    sendStatus(clientNum);
    startForcedCvars(clientNum);
}

static int findNul(const char* d, int max) {
    for (int i = 0; i < max; ++i)
        if (!d[i]) return i;
    return -1;
}

/* ---- Réception des messages binaires du client ---- */
void Server::handleBinaryMessage(int clientNum, const char* buf, int buflen) {
    if (!initialized || !cfg.enable) return;
    if (clientNum < 0 || clientNum >= kMaxClients || !buf) return;
    if (buflen < (int)sizeof(ccxacBinaryHeader_t)) return;
    /* Pas d'activeHuman ici : HELLO peut arriver avant ClientBegin. */
    if (clientNum >= CCxAC_GMaxClients() || CCxAC_GClientIsBot(clientNum)) return;

    ccxacBinaryHeader_t header;
    memcpy(&header, buf, sizeof(header));
    if (header.magic != CCXAC_BINARY_MAGIC) return;
    if ((int)header.dataLen + (int)sizeof(header) > buflen) return;
    const char* data = buf + sizeof(header);
    const int len = header.dataLen;

    switch (header.type) {
    case CCXAC_MSG_HELLO:
        handleHello(clientNum);
        break;
    case CCXAC_MSG_HEARTBEAT:
        handleHeartbeat(clientNum);
        sendStatus(clientNum);
        break;
    case CCXAC_MSG_SS_DATA:
        handleScreenshotData(clientNum, data, len);
        break;
    case CCXAC_MSG_SS_COMPLETE:
        handleScreenshotComplete(clientNum);
        break;
    case CCXAC_MSG_SS_FAILED:
        if (findNul(data, len) >= 0) handleScreenshotFailed(clientNum, data);
        break;
    case CCXAC_MSG_CVAR_RESPONSE: {
        /* Plusieurs paires nom\0valeur\0 par message. */
        int pos = 0;
        while (pos < len) {
            const int nameEnd = findNul(data + pos, len - pos);
            if (nameEnd < 0) break;
            const char* name = data + pos;
            const int vpos = pos + nameEnd + 1;
            if (vpos >= len) break;
            const int valueEnd = findNul(data + vpos, len - vpos);
            if (valueEnd < 0) break;
            handleCvarResponse(clientNum, name, data + vpos);
            pos = vpos + valueEnd + 1;
        }
        break;
    }
    case CCXAC_MSG_MODULE: {
        /* md5[33] sha1[41] nom-hex terminé par NUL. */
        const int md5Len = 33, sha1Len = 41;
        if (len < md5Len + sha1Len + 1) break;
        if (data[md5Len - 1] || data[md5Len + sha1Len - 1]) break;
        const char* nameHex = data + md5Len + sha1Len;
        if (findNul(nameHex, len - md5Len - sha1Len) < 0) break;
        handleModuleMd5(clientNum, data, data + md5Len, nameHex);
        break;
    }
    case CCXAC_MSG_MODULE_COMPLETE:
        break;
    case CCXAC_MSG_MEMORY_STATUS:
        if (len > 0 && findNul(data, len) >= 0) handleMemoryStatus(clientNum, data);
        break;
    case CCXAC_MSG_MEMORY_HIT:
        if (len > 0 && findNul(data, len) >= 0) handleMemoryHit(clientNum, data);
        break;
    case CCXAC_MSG_VIOLATION: {
        if (len < 4) break;
        int vtype;
        memcpy(&vtype, data, sizeof(vtype));
        /* Le client ne rapporte que GAMEHACK (un seul point d'envoi vérifié). */
        if (vtype != CCXAC_VIOLATION_GAMEHACK || !cfg.antiTamper) break;
        const char* details = "";
        if (len > 4 && findNul(data + 4, len - 4) >= 0) details = data + 4;
        reportGamehack(clientNum, details);
        break;
    }
    default:
        break;
    }
}

/* ---- Affichage ---- */
static void out(int recipient, const char* fmt, ...) {
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (recipient >= 0) CCxAC_GPrintClient(recipient, buf);
    else CCxAC_GPrint(buf);
}

static const char* statusString(int clientNum) {
    if (!initialized || !cfg.enable) return "^3DISABLED";
    if (clientNum < 0 || clientNum >= kMaxClients) return "^1INVALID";
    const PlayerData& pd = playerData[clientNum];
    if (pd.status & CCXAC_STATUSFLAG_BANNED) return "^1BANNED";
    if (pd.status & CCXAC_STATUSFLAG_FLAGGED) return "^3FLAGGED";
    if (pd.status & CCXAC_STATUSFLAG_CONNECTED) {
        if (!(pd.status & (CCXAC_STATUSFLAG_HELLO | CCXAC_STATUSFLAG_HEARTBEAT))) return "^7NOCLIENT";
        if (memoryScanState[clientNum] == MEMSCAN_UNSUPPORTED ||
            memoryScanState[clientNum] == MEMSCAN_PARTIAL) return "^3LIMITED";
        if (memoryScanState[clientNum] != MEMSCAN_NOT_REPORTED || validMd5Reports[clientNum])
            return "^5MONITORED";
        return "^6CONNECTED";
    }
    return "^7UNKNOWN";
}

void Server::printStatus(int clientNum, int recipient) {
    if (!initialized) { out(recipient, "CCxAC: Not initialized\n"); return; }
    if (clientNum < 0 || clientNum >= kMaxClients) { out(recipient, "CCxAC: Invalid client number\n"); return; }
    if (clientNum >= CCxAC_GMaxClients() || !CCxAC_GClientConnected(clientNum)) {
        out(recipient, "CCxAC: Client not connected\n");
        return;
    }
    const PlayerData& pd = playerData[clientNum];
    Identity id;
    readIdentity(clientNum, id);
    out(recipient, "^9CCxAC Status for client %d (%s):\n", clientNum, id.name);
    out(recipient, "  Status: %s\n", statusString(clientNum));
    out(recipient, "  Violations: %d\n", pd.violations);
    out(recipient, "  MD5 module reports: %u, cached modules: %d%s\n", validMd5Reports[clientNum],
        (int)moduleDigests[clientNum].size(),
        validMd5Reports[clientNum] ? "" : " (client support not confirmed)");
    out(recipient, "  Memory scan: %s (client report; not proof of a clean client)\n",
        memoryStatusString(clientNum));
    out(recipient, "  Last Heartbeat: %d ms ago\n", CCxAC_GGameTime() - pd.lastHeartbeat);
    if (pd.lastViolation != CCXAC_VIOLATION_NONE)
        out(recipient, "  Last Violation: Type %d at %d\n", pd.lastViolation, pd.lastViolationTime);
}

static void printStatusAll(int recipient) {
    if (!initialized) { out(recipient, "CCxAC: Not initialized\n"); return; }
    out(recipient, "^9CCxAC Status (v%s) - Enabled: %s\n", CCXAC_VERSION_STRING, cfg.enable ? "YES" : "NO");
    out(recipient, "MD5 denylist: %u hashes; module scanning: %s; cheat CVARs: %d; signatures: %d\n",
        md5Denylist.count, cfg.moduleScan ? "YES" : "NO",
        (int)cheatCvars.size(), (int)cheatSignatures.size());
    out(recipient, "%-4s %-32s %-12s %-10s %-11s %-8s %s\n",
        "Slot", "Name", "Status", "Violations", "MD5 reports", "Cached", "Memory scan (reported)");
    const int max = CCxAC_GMaxClients();
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (!CCxAC_GClientConnected(i)) continue;
        Identity id;
        readIdentity(i, id);
        out(recipient, "%-4d %-32s %-12s %-10d %-11u %-8d %s\n", i, id.name, statusString(i),
            playerData[i].violations, validMd5Reports[i], (int)moduleDigests[i].size(),
            memoryStatusString(i));
    }
}

/* ---- forcecvar : regles imposees au client ---- */
struct ForcedCvar {
    char name[64];
    char value[128];
    int isRange;
    char minText[32];
    char maxText[32];
};
static std::vector<ForcedCvar> forcedCvars;
static bool forcedPending[kMaxClients];
static int forcedNext[kMaxClients];

static bool forcedNameOk(const char* s) {
    if (!s || !*s || strlen(s) >= 64) return false;
    for (; *s; ++s) {
        const char c = *s;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) return false;
    }
    return true;
}

static bool forcedNumOk(const char* s) {
    if (!s || !*s || strlen(s) >= 32) return false;
    char* end = NULL;
    strtod(s, &end);
    return end && *end == '\0';
}

static void forcedLower(char* s) {
    for (; *s; ++s) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32);
}

static void forcedTrim(char* v) {
    size_t l = strlen(v);
    while (l > 0 && (v[l - 1] == ' ' || v[l - 1] == '\t' || v[l - 1] == '\r')) v[--l] = 0;
    if (l >= 2 && v[0] == '\x22' && v[l - 1] == '\x22') {
        memmove(v, v + 1, l - 2);
        v[l - 2] = 0;
    }
}

static void loadForceCvarConfig(const char* filename) {
    const int n = readRuleFile(filename);
    if (n < 0) {
        gprintf("CCxAC: Cannot read forcecvar list %s; keeping %d active entries\n",
                filename ? filename : "(none)", (int)forcedCvars.size());
        return;
    }
    std::vector<ForcedCvar> parsed;
    int skipped = 0;
    for (char* line = strtok(ruleBuffer, "\n"); line; line = strtok(NULL, "\n")) {
        while (*line == ' ' || *line == '\t') ++line;
        if (*line == '/' || *line == '#' || *line == '\r' || *line == '\0') continue;
        if (parsed.size() >= 256) { ++skipped; break; }
        char word[32], name[64], op[32], rest[128];
        word[0] = name[0] = op[0] = rest[0] = '\0';
        ForcedCvar f;
        memset(&f, 0, sizeof(f));
        bool ok = false;
        if (sscanf(line, "%31s", word) != 1) continue;
        forcedLower(word);
        if (!strcmp(word, "forcecvar")) {
            if (sscanf(line, "%*s %63s %127[^\r\n]", name, rest) == 2) {
                forcedTrim(rest);
                if (forcedNameOk(name) && rest[0]) {
                    snprintf(f.name, sizeof(f.name), "%s", name);
                    snprintf(f.value, sizeof(f.value), "%s", rest);
                    ok = true;
                }
            }
        } else if (!strcmp(word, "sv_cvar")) {
            if (sscanf(line, "%*s %63s %31s %127[^\r\n]", name, op, rest) == 3 && forcedNameOk(name)) {
                forcedLower(op);
                forcedTrim(rest);
                snprintf(f.name, sizeof(f.name), "%s", name);
                if (!strcmp(op, "eq") && rest[0]) {
                    snprintf(f.value, sizeof(f.value), "%s", rest);
                    ok = true;
                } else if (!strcmp(op, "in")) {
                    char mn[32], mx[32];
                    mn[0] = mx[0] = '\0';
                    if (sscanf(rest, "%31s %31s", mn, mx) == 2 && forcedNumOk(mn) && forcedNumOk(mx) &&
                        strtod(mn, NULL) <= strtod(mx, NULL)) {
                        f.isRange = 1;
                        snprintf(f.minText, sizeof(f.minText), "%s", mn);
                        snprintf(f.maxText, sizeof(f.maxText), "%s", mx);
                        ok = true;
                    }
                }
            }
        }
        if (ok) parsed.push_back(f); else ++skipped;
    }
    forcedCvars.swap(parsed);
    gprintf("CCxAC: Loaded %d forced CVARs from %s (%d lines ignored)\n",
            (int)forcedCvars.size(), filename, skipped);
}

/* Efface les regles du client puis planifie l'envoi des regles courantes. */
static void startForcedCvars(int clientNum) {
    sendMessage(clientNum, CCXAC_MSG_FC_CLEAR, NULL, 0);
    forcedPending[clientNum] = !forcedCvars.empty();
    forcedNext[clientNum] = 0;
}

/* Envoie au plus 4 regles par appel (une par message). */
static void sendPendingForcedCvars(int clientNum) {
    if (!forcedPending[clientNum]) return;
    for (int sent = 0; sent < 4; ++sent) {
        const int i = forcedNext[clientNum];
        if (i < 0 || i >= (int)forcedCvars.size()) {
            forcedPending[clientNum] = false;
            return;
        }
        const ForcedCvar& f = forcedCvars[(size_t)i];
        char buf[320];
        int used = 0;
        buf[used++] = f.isRange ? 'R' : 'E';
        buf[used++] = 0;
        size_t l = strlen(f.name) + 1;
        memcpy(buf + used, f.name, l);
        used += (int)l;
        if (f.isRange) {
            l = strlen(f.minText) + 1;
            memcpy(buf + used, f.minText, l);
            used += (int)l;
            l = strlen(f.maxText) + 1;
            memcpy(buf + used, f.maxText, l);
            used += (int)l;
        } else {
            l = strlen(f.value) + 1;
            memcpy(buf + used, f.value, l);
            used += (int)l;
        }
        sendMessage(clientNum, CCXAC_MSG_FC_RULE, buf, used);
        forcedNext[clientNum] = i + 1;
    }
}

/* ---- Règles : (re)chargement des trois fichiers ---- */
static bool loadAllRules() {
    char path[256];
    CCxAC_GCvarGet("n_CCxAC_CvarFile", path, sizeof(path));
    loadCheatCvarConfig(path);
    CCxAC_GCvarGet("n_CCxAC_CheatFile", path, sizeof(path));
    loadCheatDatabase(path);
    CCxAC_GCvarGet("n_CCxAC_Md5File", path, sizeof(path));
    const bool md5ok = loadMd5Config(path);
    CCxAC_GCvarGet("n_CCxAC_ForceCvarFile", path, sizeof(path));
    loadForceCvarConfig(path);
    return md5ok;
}

/* ---- Cycle de vie ---- */
void Server::clientDisconnect(int clientNum) {
    if (!initialized) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    /* Le moteur déconnecte déjà ce slot : on garde l'identité capturée,
     * mais on ne rappelle jamais un drop sur un slot peut-être réutilisé. */
    finishEvidence(clientNum, "Screenshot interrupted: disconnect or map shutdown", false);
    if (TcpServer::isRunning()) TcpServer::disconnectClient(clientNum);
    PlayerData& pd = playerData[clientNum];
    if (pd.ssBuffer) {
        free(pd.ssBuffer);
        pd.ssBuffer = NULL;
    }
    memset(&pd, 0, sizeof(pd));
    lastScreenshotTime[clientNum] = screenshotLastProgress[clientNum] = 0;
    screenshotsThisHour[clientNum] = hourStartTime[clientNum] = 0;
    moduleDigests[clientNum].clear();
    nextModuleDigest[clientNum] = 0;
    validMd5Reports[clientNum] = 0;
    gamehackReported[clientNum] = false;
    memset(&evidence[clientNum], 0, sizeof(evidence[clientNum]));
    memoryScanState[clientNum] = MEMSCAN_NOT_REPORTED;
    cheatCvarScanAt[clientNum] = 0;
    forcedPending[clientNum] = false;
    forcedNext[clientNum] = 0;
}

void Server::clientConnect(int clientNum) {
    if (!initialized) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    /* Un slot réutilisé n'hérite ni des envois ni des violations de l'ancien joueur. */
    finishEvidence(clientNum, "Screenshot interrupted: client slot reused", false, false);
    clientDisconnect(clientNum);
    PlayerData& pd = playerData[clientNum];
    pd.clientNum = clientNum;
    pd.status = CCXAC_STATUSFLAG_CONNECTED;
    pd.lastHeartbeat = CCxAC_GGameTime();
}

void Server::clientBegin(int clientNum) {
    if (!initialized) return;
    if (clientNum < 0 || clientNum >= kMaxClients) return;
    /* Ouvre la fenêtre de réponse après le chargement. Les modules rapportés sont
     * conservés (un changement d'équipe rappelle ClientBegin sans recharger cgame). */
    PlayerData& pd = playerData[clientNum];
    pd.lastHeartbeat = CCxAC_GGameTime();
    pd.violationReported[CCXAC_VIOLATION_NO_RESPONSE] = false;
    pd.status |= CCXAC_STATUSFLAG_CONNECTED;
    pd.status &= ~(unsigned int)CCXAC_STATUSFLAG_CLEAN;
}

void Server::init() {
    if (initialized) return;
    gprintf("CCxAC: Initializing CCxAC Server v%s\n", CCXAC_VERSION_STRING);
    srand((unsigned int)time(NULL) ^ (unsigned int)clock());
    announcedEnable = -1;
    refreshSettings();
    memset(playerData, 0, sizeof(playerData));
    memset(gamehackReported, 0, sizeof(gamehackReported));
    memset(evidence, 0, sizeof(evidence));
    memset(nextModuleDigest, 0, sizeof(nextModuleDigest));
    memset(validMd5Reports, 0, sizeof(validMd5Reports));
    memset(cheatCvarScanAt, 0, sizeof(cheatCvarScanAt));
    memset(lastScreenshotTime, 0, sizeof(lastScreenshotTime));
    memset(screenshotLastProgress, 0, sizeof(screenshotLastProgress));
    memset(screenshotsThisHour, 0, sizeof(screenshotsThisHour));
    memset(hourStartTime, 0, sizeof(hourStartTime));
    for (int i = 0; i < kMaxClients; ++i) {
        memoryScanState[i] = MEMSCAN_NOT_REPORTED;
        moduleDigests[i].clear();
    }
    memoryScanEnabled = cfg.enable && cfg.moduleScan;
    lastCvarCheckTime = CCxAC_GGameTime();
    if (CCxAC_GCreateDirectories() == 0) CCxAC_GPrint("CCxAC: WARNING: could not create the CCxAC folder\n");
    loadAllRules();
    {
        char portStr[16];
        CCxAC_GCvarGet("net_port", portStr, sizeof(portStr));
        int port = atoi(portStr);
        if (port <= 0) port = 27960;
        if (TcpServer::start(port)) {
            char msg[96];
            snprintf(msg, sizeof(msg), "CCxAC: TCP server started on port %d (same as net_port)\n", port);
            CCxAC_GPrint(msg);
        } else {
            CCxAC_GPrint("CCxAC: WARNING: TCP server failed to start, screenshot transfer disabled\n");
        }
    }
    initialized = true;
    {
        char logPath[256], stamp[64], entry[160];
        CCxAC_GCvarGet("n_CCxAC_LogFile", logPath, sizeof(logPath));
        if (logPath[0]) {
            time_t now = time(NULL);
            strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));
            snprintf(entry, sizeof(entry), "[%s] CCxAC server v%s started\n", stamp, CCXAC_VERSION_STRING);
            CCxAC_GFileAppend(logPath, entry, (int)strlen(entry));
        }
    }
    CCxAC_GPrint("CCxAC: Server initialized successfully\n");
}

void Server::shutdown() {
    if (!initialized) return;
    CCxAC_GPrint("CCxAC: Shutting down CCxAC Server\n");
    TcpServer::stop();
    /* Libère l'état de chaque slot même si CCxAC était désactivé avant l'arrêt. */
    for (int i = 0; i < kMaxClients; ++i) clientDisconnect(i);
    initialized = false;
}

void Server::reset() {
    if (!initialized) return;
    for (int i = 0; i < kMaxClients; ++i) clientDisconnect(i);
    lastCvarCheckTime = CCxAC_GGameTime();
}

void Server::frame() {
    refreshSettings();
    const bool enabled = cfg.enable != 0;
    if (initialized && !enabled) {
        /* Désactiver CCxAC n'efface pas un verdict qui attend sa preuve. */
        for (int i = 0; i < kMaxClients; ++i)
            finishEvidence(i, "Screenshot interrupted: CCxAC disabled");
    }
    const bool memoryEnabled = enabled && cfg.moduleScan;
    if (memoryEnabled != memoryScanEnabled) {
        memoryScanEnabled = memoryEnabled;
        for (int i = 0; i < kMaxClients; ++i) memoryScanState[i] = MEMSCAN_NOT_REPORTED;
    }
    if (!initialized || !enabled) return;

    TcpServer::frame();

    const int now = CCxAC_GGameTime();
    const int max = CCxAC_GMaxClients();
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (!activeHuman(i)) continue;
        PlayerData& pd = playerData[i];
        if (pd.scheduledScreenshot && now >= pd.scheduledScreenshotTime) {
            const int botSlot = pd.scheduledBotSlot;
            pd.scheduledBotSlot = 0;
            pd.scheduledScreenshot = false;
            if (botSlot && CCxAC_GFindSpectator(botSlot - 1) != i) {
                gprintf("CCxAC: Spectator %d no longer follows bot %d, screenshot cancelled\n", i, botSlot - 1);
            } else {
                sendScreenshotRequest(i, pd.scheduledScreenshotQuality, botSlot);
            }
        }
    }
    for (int i = 0; i < max && i < kMaxClients; ++i) {
        if (forcedPending[i] && activeHuman(i)) sendPendingForcedCvars(i);
    }
    checkHeartbeats();
    checkTimeouts();

    /* Scan de cvars de triche : seulement les clients qui ont envoyé HELLO. */
    if (cfg.cvarScan) {
        const int interval = cfg.cvarScanInterval > 0 ? cfg.cvarScanInterval : CCXAC_CVAR_SCAN_INTERVAL;
        for (int i = 0; i < max && i < kMaxClients; ++i) {
            if (!activeHuman(i) || !(playerData[i].status & CCXAC_STATUSFLAG_HELLO)) continue;
            if (cheatCvarScanAt[i] > 0 && now > cheatCvarScanAt[i]) {
                requestCheatCvarScan(i);
                cheatCvarScanAt[i] = now + interval;
            }
        }
    }
}

bool Server::clientCommand(int clientNum, const char* command) {
    (void)clientNum;
    (void)command;
    return false;  /* aucune commande joueur : tout passe par le canal binaire */
}

/* ---- Commandes console serveur ---- */
static int defaultQuality() {
    return (cfg.screenshotQuality >= CCXAC_SS_QUALITY_MIN && cfg.screenshotQuality <= CCXAC_SS_QUALITY_MAX)
        ? cfg.screenshotQuality : CCXAC_SS_QUALITY_DEFAULT;
}

bool Server::consoleCommand(const char* command) {
    if (!command) return false;
    char name[64] = "";
    int consumed = 0;
    if (sscanf(command, "%63s%n", name, &consumed) < 1) return false;
    const char* args = command + consumed;
    const bool isStatus = strcasecmp(name, "ccxac_status") == 0;
    const bool isSs = strcasecmp(name, "ccxac_ss") == 0;
    const bool isSsAll = strcasecmp(name, "ccxac_ssall") == 0;
    const bool isReload = strcasecmp(name, "ccxac_reload") == 0;
    if (!isStatus && !isSs && !isSsAll && !isReload) return false;
    if (!initialized) {
        CCxAC_GPrint("CCxAC: Not initialized\n");
        return true;
    }
    if (isStatus) {
        int slot;
        if (sscanf(args, "%d", &slot) == 1) printStatus(slot, -1);
        else printStatusAll(-1);
    } else if (isSs) {
        int slot, q = 0;
        const int got = sscanf(args, "%d %d", &slot, &q);
        if (got < 1) CCxAC_GPrint("Usage: ccxac_ss <slot> [quality]\n");
        else requestScreenshot(slot, got >= 2 ? q : defaultQuality(), "Requested from console");
    } else if (isSsAll) {
        int q = 0;
        const int got = sscanf(args, "%d", &q);
        requestScreenshotAll(got >= 1 ? q : defaultQuality(), "Requested from console");
    } else {
        CCxAC_GPrint("CCxAC: Reloading rule files\n");
        loadAllRules();
    }
    return true;
}

/* Drapeaux de usercmd des clients Nitmod d'origine : seul 0x20 (GAMEHACK) est repris. */
void Server::usercmd(int clientNum, unsigned int flags) {
    if (!(flags & 0x20u)) return;
    reportGamehack(clientNum, "Original Nitmod client reported gamehack");
}

} /* namespace ccxac */
