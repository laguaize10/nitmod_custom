// Network work stays on the background worker; policy and engine calls stay here.
// Version Nitmod : aucun acces direct au jeu, tout passe par vpn_gbridge.h.
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif
#include "vpn_service.h"
#include "vpn_policy.h"
#include "vpn_globals.h"
#include "vpn_gbridge.h"

#if defined(__clang__)
#define VPN_NO_DESTROY [[clang::no_destroy]]
#else
#define VPN_NO_DESTROY
#endif

namespace vpnblocker {
namespace {
constexpr int MaxSlots = 64;
struct Pending {
    std::uint64_t id = 0;
    std::string ip;
    bool done = false;
    bool blocked = false;
    bool blacklist = false;
    bool exempt = false;
    Verdict verdict = Verdict::Unknown;
    bool refresh = false;
    bool began = false;
    std::uint32_t beginTime = 0;
    std::uint32_t retryTime = 0;
};
struct Inspection {
    std::uint64_t id = 0;
    int requester = -1;
    std::string guid;
    std::string ip;
    std::uint32_t began = 0;
};
VPN_NO_DESTROY std::array<Pending, MaxSlots> pending;
VPN_NO_DESTROY std::array<Inspection, MaxSlots + 1> inspections;
VPN_NO_DESTROY std::unique_ptr<Service> worker;
std::uint64_t nextId = 0;
VPN_NO_DESTROY Config config;
bool enabled = false;
int maxLevel = 0;
bool configured = false;
bool policyConfigured = false;
VPN_NO_DESTROY std::string policyPath;
VPN_NO_DESTROY std::string policyError;
std::uint64_t policyGeneration = 0;
std::uint32_t lastConfigure = 0;
constexpr std::uint32_t AUTH_GRACE_MS = 15000;
constexpr std::uint32_t INSPECTION_TIMEOUT_MS = 30000;

void say(const std::string& text) { VPN_GPrint(text.c_str()); }
std::string cvarString(const char* name) {
    char buf[512];
    buf[0] = 0;
    VPN_GCvarString(name, buf, sizeof(buf));
    return std::string(buf);
}
int cvarInt(const char* name) { return std::atoi(cvarString(name).c_str()); }
std::uint32_t nowMs() { return static_cast<std::uint32_t>(VPN_GMilliseconds()); }
bool validSlot(int n) { return n >= 0 && n < MaxSlots; }
int state(int n) { return validSlot(n) ? VPN_GClientState(n) : 0; }
bool active(int n) { return state(n) >= 2; }
std::string rawIp(int n) {
    char raw[128];
    raw[0] = 0;
    if (!validSlot(n) || !VPN_GClientIp(n, raw, sizeof(raw))) return std::string();
    return std::string(raw);
}
bool clientIp(int n, std::string& ip) {
    ip.clear();
    return NormalizeAddress(rawIp(n), ip);
}
bool confirmed(int n, std::string* guid = nullptr, int* level = nullptr) {
    if (!active(n)) return false;
    char g[64];
    int lv = 0;
    g[0] = 0;
    if (!VPN_GClientIdentity(n, g, sizeof(g), &lv)) return false;
    const std::string normalized = policy::normalizeGuid(g);
    if (normalized.empty()) return false;
    if (guid) *guid = normalized;
    if (level) *level = lv;
    return true;
}
bool exempt(int n) {
    std::string guid;
    int level = 0;
    return confirmed(n, &guid, &level) && (level > maxLevel || policy::containsGuid(guid));
}
bool providersReady() {
    return worker && enabled && (!config.apiKey1.empty() || !config.apiKey2.empty());
}
void forgetRequest(Pending& p) {
    if (worker && p.id) worker->cancel(p.id);
    p.id = 0;
}
void forgetInspection(Inspection& request) {
    if (worker && request.id) worker->cancel(request.id);
    request = Inspection();
}
void queue(int n, std::uint32_t now) {
    Pending& p = pending[n];
    if (!enabled || p.ip.empty() || p.done || p.id) return;
    if (exempt(n)) {
        p.done = true; p.exempt = true; p.verdict = Verdict::Allowed; return;
    }
    const policy::Decision decision = policy::lookupIp(p.ip);
    if (decision != policy::Decision::None) {
        p.done = true; p.blacklist = decision == policy::Decision::Blacklist;
        p.blocked = p.blacklist;
        p.verdict = p.blocked ? Verdict::Blocked : Verdict::Allowed;
        return;
    }
    if (!providersReady()) { p.done = true; return; }
    if (p.retryTime && static_cast<std::int32_t>(now - p.retryTime) < 0) return;
    const std::uint64_t id = ++nextId;
    if (worker->submit(id, p.ip, config, p.refresh)) {
        p.id = id; p.retryTime = 0;
    } else {
        p.retryTime = now + 1000;
    }
}
bool component(const std::string& value) {
    if (value.empty() || value == "." || value == "..") return false;
    for (char c : value) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    return true;
}
bool directory(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) == 0) return (st.st_mode & S_IFDIR) != 0;
#ifdef _WIN32
    return _mkdir(path.c_str()) == 0;
#else
    return mkdir(path.c_str(), 0755) == 0;
#endif
}
std::string databasePath(const std::string& relative) {
    if (relative.empty() || relative.size() > 200) return std::string();
    std::vector<std::string> parts;
    size_t begin = 0;
    do {
        const size_t slash = relative.find('/', begin);
        const std::string part = relative.substr(begin, slash == std::string::npos ? slash : slash - begin);
        if (!component(part)) return std::string();
        parts.push_back(part);
        if (slash == std::string::npos) break;
        begin = slash + 1;
    } while (begin <= relative.size());
    const std::string home = cvarString("fs_homepath");
    const std::string game = cvarString("fs_game");
    const std::string mod = game.empty() ? std::string("etmain") : game;
    if (home.empty() || !component(mod)) return std::string();
    std::string path = home + "/" + mod;
    if (!directory(path)) return std::string();
    for (size_t n = 0; n < parts.size(); ++n) {
        path += "/" + parts[n];
        if (n + 1 < parts.size() && !directory(path)) return std::string();
    }
    return path;
}
void configure() {
    const std::string dbPath = cvarString("g_vpnBlockerDBPath");
    if (!policyConfigured || policyPath != dbPath) {
        policy::close();
        policyPath = dbPath;
        policyConfigured = true;
        policyError.clear();
        if (!policyPath.empty()) {
            const std::string physical = databasePath(policyPath);
            if (physical.empty()) policyError = "Invalid or inaccessible VPN database path; use a path relative to the mod directory.";
            else policy::open(physical, policyError);
            if (!policyError.empty()) say("[VPN Blocker] " + policyError + "\n");
        }
    }
    const bool wanted = cvarInt("g_vpnBlockerEnabled") > 0;
    const int level = cvarInt("g_vpnBlockerMaxLevel");
    const int threshold = level < 0 ? 0 : level;
    const std::string key1 = cvarString("g_vpnBlockerApiKey1");
    const std::string key2 = cvarString("g_vpnBlockerApiKey2");
    if (configured && wanted == enabled && threshold == maxLevel &&
        policyGeneration == policy::revision() && config.apiKey1 == key1 &&
        config.apiKey2 == key2) return;
    enabled = wanted; maxLevel = threshold;
    config.apiKey1 = key1;
    config.apiKey2 = key2;
    configured = true;
    policyGeneration = policy::revision();
    for (auto& inspection : inspections) forgetInspection(inspection);
    for (int n = 0; n < MaxSlots; ++n) {
        forgetRequest(pending[n]); pending[n] = Pending();
        if (active(n)) clientIp(n, pending[n].ip);
    }
    if (enabled && !worker)
        say("[VPN Blocker] Online lookups are unavailable on this server platform.\n");
    else if (enabled && config.apiKey1.empty() && config.apiKey2.empty())
        say("[VPN Blocker] No API key configured; only local policy rules are active.\n");
}
bool inspectionAuthorized(int requester, std::string* identity = nullptr) {
    if (requester == -1) return true;
    std::string guid;
    if (!validSlot(requester) || !confirmed(requester, &guid) || state(requester) != 3) return false;
    if (!VPN_GAdminAllowed(requester, "vpn-check")) return false;
    if (identity) *identity = guid;
    return true;
}
void inspectionReply(int requester, const std::string& ip, const char* decision) {
    VPN_GReply(requester, ("^gvpn-check: ^7" + ip + " ^9- ^7" + decision + "\n").c_str());
}
}

void init(Service* service) {
    shutdown();
    try {
        if (service) worker.reset(service);
        else if (supported()) worker.reset(new Service());
    } catch (...) {
        worker.reset();
    }
    configured = false;
}
void shutdown() {
    if (worker) worker->stop();
    worker.reset();
    for (auto& p : pending) p = Pending();
    for (auto& request : inspections) request = Inspection();
    policy::close(); policyConfigured = false; policyPath.clear(); policyError.clear();
    config = Config(); enabled = false; configured = false;
}
void clientDisconnect(int clientNum) {
    if (!validSlot(clientNum)) return;
    forgetRequest(pending[clientNum]); pending[clientNum] = Pending();
    forgetInspection(inspections[clientNum]);
}
void clientConnect(int clientNum, const std::string& ip, bool isBot) {
    if (!validSlot(clientNum)) return;
    clientDisconnect(clientNum);
    if (isBot || state(clientNum) == 1) return;
    configure();
    NormalizeAddress(ip, pending[clientNum].ip);
    queue(clientNum, nowMs());
}
Status status() {
    configure();
    Status result;
    result.available = worker != nullptr;
    result.enabled = enabled;
    result.provider1 = !config.apiKey1.empty(); result.provider2 = !config.apiKey2.empty();
    result.maxLevel = maxLevel;
    const policy::Counts lists = policy::counts();
    result.database = lists.available; result.ipWhitelist = lists.whitelist;
    result.ipBlacklist = lists.blacklist; result.guidWhitelist = lists.guids;
    result.legacyGuids = lists.legacyGuids; result.databaseError = policyError;
    for (int n = 0; n < MaxSlots; ++n) {
        if (state(n) == 0) continue;
        const Pending& p = pending[n];
        if (!active(n) || p.ip.empty()) ++result.skipped;
        else if (exempt(n)) ++result.exempt;
        else if (!enabled) continue;
        else if (!p.done) ++result.queued;
        else if (p.blocked) ++result.blocked;
        else if (p.verdict == Verdict::Allowed) ++result.allowed;
        else if (p.verdict == Verdict::Unknown) ++result.unavailable;
    }
    return result;
}
void setEnabled(bool wanted) {
    VPN_GCvarSet("g_vpnBlockerEnabled", wanted ? "1" : "0");
    configure();
}
bool reloadPolicy(std::string& error) {
    configure();
    if (!policy::counts().available) {
        policyConfigured = false; configure();
        error = policyError.empty() ? std::string("VPN policy database is disabled.") : policyError;
        if (!policy::counts().available) return false;
    }
    if (!policy::reload(error)) { policyError = error; return false; }
    policyError.clear(); configure(); return true;
}
Recheck recheck(int clientNum) {
    configure();
    if (!enabled) return Recheck::Disabled;
    const int s = state(clientNum);
    if (s == 0 || s == 2) return Recheck::Disconnected;
    if (s == 1) return Recheck::Skipped;
    std::string ip;
    if (!clientIp(clientNum, ip)) return Recheck::Skipped;
    if (exempt(clientNum)) return Recheck::Exempt;
    if (policy::lookupIp(ip) == policy::Decision::None) {
        if (!worker) return Recheck::Unavailable;
        if (config.apiKey1.empty() && config.apiKey2.empty()) return Recheck::NoProvider;
    }
    forgetRequest(pending[clientNum]); pending[clientNum] = Pending();
    pending[clientNum].ip = ip; pending[clientNum].refresh = true;
    queue(clientNum, nowMs());
    return Recheck::Queued;
}
bool requestIpCheck(int requester, const std::string& raw, std::string& error) {
    error.clear(); configure();
    std::string guid, ip;
    if (!inspectionAuthorized(requester, &guid)) { error = "Confirmed NGUID and vpn-check permission are required."; return false; }
    if (!enabled) { error = "The VPN blocker is disabled."; return false; }
    if (!NormalizeAddress(raw, ip)) { error = "Use a public numeric IP address; local/private/reserved addresses are skipped."; return false; }
    const policy::Decision local = policy::lookupIp(ip);
    if (local != policy::Decision::None) {
        inspectionReply(requester, ip, local == policy::Decision::Whitelist ? "allowed by IP whitelist." : "blocked by IP blacklist.");
        return true;
    }
    if (!providersReady()) { error = "No online provider is available for this address."; return false; }
    Inspection& request = inspections[requester < 0 ? MaxSlots : requester];
    if (request.id) { error = "An IP check is already pending for you."; return false; }
    const std::uint64_t id = ++nextId;
    if (!worker->submit(id, ip, config, true)) { error = "VPN checker queue is busy; try again shortly."; return false; }
    request.id = id; request.requester = requester; request.guid = guid; request.ip = ip;
    request.began = nowMs();
    inspectionReply(requester, ip, "fresh background check queued; this command does not disconnect a player.");
    return true;
}
void frame() {
    const std::uint32_t now = nowMs();
    if (!configured || now - lastConfigure >= 250) { configure(); lastConfigure = now; }
    if (!enabled) return;
    if (worker) for (const Result& result : worker->poll()) {
        for (auto& inspection : inspections) {
            if (!inspection.id || inspection.id != result.id || inspection.ip != result.ip) continue;
            std::string guid;
            if (inspectionAuthorized(inspection.requester, &guid) && guid == inspection.guid)
                inspectionReply(inspection.requester, inspection.ip,
                    result.verdict == Verdict::Allowed ? "online providers report allowed."
                    : result.verdict == Verdict::Blocked ? "online providers report VPN/proxy."
                    : "provider unavailable; no decision was made.");
            inspection = Inspection(); break;
        }
        for (int n = 0; n < MaxSlots; ++n) {
            Pending& p = pending[n];
            if (!p.id || p.id != result.id || p.ip != result.ip) continue;
            p.done = true; p.verdict = result.verdict; p.blocked = result.verdict == Verdict::Blocked;
            if (result.verdict == Verdict::Unknown)
                say("[VPN Blocker] Client " + std::to_string(n) + ": lookup unavailable; connection retained.\n");
            break;
        }
    }
    for (auto& inspection : inspections) {
        if (!inspection.id) continue;
        std::string guid;
        if (!inspectionAuthorized(inspection.requester, &guid) || guid != inspection.guid) {
            forgetInspection(inspection); continue;
        }
        if (now - inspection.began >= INSPECTION_TIMEOUT_MS) {
            inspectionReply(inspection.requester, inspection.ip, "check timed out; no decision was made.");
            forgetInspection(inspection);
        }
    }
    for (int n = 0; n < MaxSlots; ++n) {
        Pending& p = pending[n];
        if (!active(n)) { clientDisconnect(n); continue; }
        if (exempt(n)) {
            forgetRequest(p); p.blocked = false; p.exempt = true; p.done = true; p.verdict = Verdict::Allowed;
            continue;
        }
        if (p.exempt) {
            const std::string ip = p.ip; p = Pending(); p.ip = ip;
        }
        queue(n, now);
        if (!p.blocked) continue;
        std::string currentIp;
        if (!clientIp(n, currentIp) || currentIp != p.ip) {
            clientConnect(n, rawIp(n), false); continue;
        }
        if (state(n) != 3) continue;
        if (!p.began) { p.began = true; p.beginTime = now; }
        if (!confirmed(n) && now - p.beginTime < AUTH_GRACE_MS) continue;
        std::string reason = p.blacklist ? cvarString("g_vpnBlockerBanMessageBlacklist") : cvarString("g_vpnBlockerBanMessageVPN");
        if (reason.empty()) reason = p.blacklist ? std::string("This address is blocked by the server's VPN policy.")
            : std::string("VPN/proxy connections are not allowed on this server.");
        p.blocked = false;
        say("[VPN Blocker] Client " + std::to_string(n) + ": " + (p.blacklist ? "IP blacklist match" : "VPN/proxy detected") + "; disconnecting.\n");
        VPN_GDrop(n, reason.c_str());
    }
}
}

extern "C" {
void VPN_Init(void) { vpnblocker::init(); }
void VPN_Shutdown(void) { vpnblocker::shutdown(); }
void VPN_Frame(void) { vpnblocker::frame(); }
void VPN_ClientConnect(int clientNum, const char* ip, int isBot) {
    vpnblocker::clientConnect(clientNum, ip ? std::string(ip) : std::string(), isBot != 0);
}
void VPN_ClientDisconnect(int clientNum) { vpnblocker::clientDisconnect(clientNum); }
}
