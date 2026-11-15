#include <cstdlib>
#include <string>
#include <vector>
#include "vpn_globals.h"
#include "vpn_policy.h"
#include "vpn_gbridge.h"

namespace {
using vpnblocker::policy::List;

void reply(int n, const std::string& s) { VPN_GReply(n, s.c_str()); }
void usage(int n, const std::string& s) { reply(n, std::string("^9usage: ^g") + s + "^7\n"); }
void fail(int n, const std::string& name, const std::string& s) { reply(n, std::string("^1") + name + ": ^9" + s + "\n"); }
void say(int n, const std::string& name, const std::string& s) { reply(n, std::string("^x") + name + ": ^9" + s + "\n"); }
std::string lower(std::string t) { for (char& c : t) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return t; }
std::string yesno(bool v) { return v ? "yes" : "no"; }
std::string num(int v) { return std::to_string(v); }
std::string pages(int total) { return num(total ? (total + 7) / 8 : 1); }
bool positiveNumber(const std::string& text, int& value) {
    if (text.empty()) return false;
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9' || value > (2147483647 - (c - '0')) / 10) return false;
        value = value * 10 + c - '0';
    }
    return value > 0;
}
std::string reasonFrom(const std::vector<std::string>& a, size_t first) {
    std::string reason;
    for (size_t i = first; i < a.size(); ++i) {
        if (i != first) reason += ' ';
        reason += a[i];
    }
    return reason;
}
std::string displayReason(const std::string& reason) {
    std::string result;
    for (unsigned char c : reason) {
        if (result.size() >= 120) { result += "..."; break; }
        result += (c < 32 || c == 127) ? ' ' : static_cast<char>(c);
    }
    return result;
}

void cmdVpn(int n, const std::vector<std::string>& a) {
    const std::string name = "vpn";
    const std::string action = a.size() > 1 ? lower(a[1]) : std::string("status");
    if (action == "status") {
        if (a.size() > 2) { usage(n, "!vpn [status|on|off|reload]  /  !vpn check [name|slot#|all]"); return; }
        const vpnblocker::Status s = vpnblocker::status();
        std::string t = "^xVPN BLOCKER\n";
        t += "^9Enabled: ^7" + yesno(s.enabled) + "^9; platform available: ^7" + yesno(s.available) + "\n";
        t += "^9Providers: vpnapi.io=^7" + yesno(s.provider1) + "^9, ipapi.is=^7" + yesno(s.provider2) + "\n";
        t += "^9Exempt admin levels: above ^7" + num(s.maxLevel) + "\n";
        t += "^9Queued: ^7" + num(s.queued) + "^9; allowed: ^7" + num(s.allowed) + "^9; blocked: ^7" + num(s.blocked) + "\n";
        t += "^9Unavailable: ^7" + num(s.unavailable) + "^9; exempt: ^7" + num(s.exempt) + "^9; bots/local/private: ^7" + num(s.skipped) + "\n";
        t += "^9Database: ^7" + std::string(s.database ? "loaded" : "unavailable/disabled") + "^9; IP whitelist: ^7" + num(s.ipWhitelist) + "^9; IP blacklist: ^7" + num(s.ipBlacklist) + "\n";
        t += "^9NGUID exceptions: ^7" + num(s.guidWhitelist) + "^9; inactive legacy entries: ^7" + num(s.legacyGuids) + "\n";
        if (!s.databaseError.empty()) t += "^1" + s.databaseError + "\n";
        reply(n, t);
        return;
    }
    if (action == "on" || action == "off") {
        if (a.size() != 2) { usage(n, "!vpn [status|on|off|reload]"); return; }
        vpnblocker::setEnabled(action == "on");
        const vpnblocker::Status s = vpnblocker::status();
        std::string t = s.enabled ? "enabled." : "disabled.";
        if (s.enabled && !s.available) t += " Online lookups are unavailable on this platform.";
        else if (s.enabled && !s.provider1 && !s.provider2) t += " No API provider is configured; only local policy rules are active.";
        say(n, name, t);
        return;
    }
    if (action == "reload") {
        if (a.size() != 2) { usage(n, "!vpn reload"); return; }
        std::string error;
        if (!vpnblocker::reloadPolicy(error)) { fail(n, name, error); return; }
        say(n, name, "policy database reloaded; connected players will be re-evaluated.");
        return;
    }
    if (action != "check" || a.size() != 3) { usage(n, "!vpn [status|on|off|reload]  /  !vpn check [name|slot#|all]"); return; }
    if (!vpnblocker::status().enabled) { fail(n, name, "The VPN blocker is disabled. Use !vpn on."); return; }
    if (lower(a[2]) == "all") {
        int queued = 0, skipped = 0, unavailable = 0;
        const int max = VPN_GMaxClients();
        for (int i = 0; i < max; ++i) {
            if (VPN_GClientState(i) != 3) continue;
            const vpnblocker::Recheck r = vpnblocker::recheck(i);
            if (r == vpnblocker::Recheck::Queued) ++queued;
            else if (r == vpnblocker::Recheck::NoProvider || r == vpnblocker::Recheck::Unavailable) ++unavailable;
            else ++skipped;
        }
        say(n, name, num(queued) + " checks queued; " + num(skipped) + " exempt/bot/local skipped; " + num(unavailable) + " without local rule or online provider.");
        return;
    }
    const int target = VPN_GResolveTarget(a[2].c_str());
    if (target < 0) { fail(n, name, "No unique player"); return; }
    const vpnblocker::Recheck r = vpnblocker::recheck(target);
    if (r != vpnblocker::Recheck::Queued) {
        fail(n, name, r == vpnblocker::Recheck::Exempt ? "This player is exempt by admin level or NGUID whitelist."
            : r == vpnblocker::Recheck::Skipped ? "Bots and local/private/reserved addresses are not checked."
            : (r == vpnblocker::Recheck::NoProvider || r == vpnblocker::Recheck::Unavailable) ? "No matching local policy rule or online provider is available."
            : "The player cannot currently be checked.");
        return;
    }
    char pname[128];
    VPN_GClientName(target, pname, sizeof(pname));
    say(n, name, std::string("fresh background check queued for ^7") + pname + "^9. A positive result disconnects this player under the usual exemption rules.");
}

void cmdIpList(int n, const std::vector<std::string>& a, bool blacklist) {
    const std::string name = blacklist ? "blacklist" : "whitelist";
    const List list = blacklist ? List::Blacklist : List::Whitelist;
    vpnblocker::status();
    const std::string action = a.size() > 1 ? lower(a[1]) : std::string("show");
    std::string error;
    const std::string u = std::string("!") + name;
    if (action == "show") {
        int page = 1;
        if (a.size() > 3 || (a.size() == 3 && !positiveNumber(a[2], page))) { usage(n, u + " show [page]"); return; }
        std::vector<vpnblocker::policy::IpEntry> entries;
        int total = 0;
        if (!vpnblocker::policy::listIps(list, page, entries, total, error)) { fail(n, name, error); return; }
        std::string t = std::string("^x") + (blacklist ? "VPN BLACKLIST" : "VPN WHITELIST") + " ^9page ^7" + num(page) + "/" + pages(total) + "^9; ^7" + num(total) + " ^9entries\n";
        for (const auto& e : entries) {
            t += "^7" + num(e.id) + "  ^g" + e.first;
            if (e.last != e.first && !e.last.empty()) t += " - " + e.last;
            t += "  ^9" + displayReason(e.reason) + "\n";
        }
        reply(n, t);
        return;
    }
    if (action == "add-ip" || action == "add-ip-range") {
        const size_t reasonStart = action == "add-ip" ? 3 : 4;
        if (a.size() <= reasonStart) { usage(n, u + " add-ip [ip] [reason]  /  " + u + " add-ip-range [start] [end] [reason]"); return; }
        int id = 0;
        if (!vpnblocker::policy::addIp(list, a[2], reasonStart == 4 ? a[3] : std::string(), reasonFrom(a, reasonStart), id, error)) { fail(n, name, error); return; }
        say(n, name, "saved entry ^7" + num(id));
        return;
    }
    if (action == "remove-entry") {
        int id = 0;
        if (a.size() != 3 || !positiveNumber(a[2], id)) { usage(n, u + " remove-entry [id]"); return; }
        if (!vpnblocker::policy::removeIp(list, id, error)) { fail(n, name, error); return; }
        say(n, name, "removed entry ^7" + num(id));
        return;
    }
    usage(n, u + " show [page]  /  add-ip  /  add-ip-range  /  remove-entry");
}

void cmdNguidList(int n, const std::vector<std::string>& a) {
    const std::string name = "nguidlist";
    vpnblocker::status();
    const std::string action = a.size() > 1 ? lower(a[1]) : std::string("show");
    std::string error;
    if (action == "show") {
        int page = 1;
        if (a.size() > 3 || (a.size() == 3 && !positiveNumber(a[2], page))) { usage(n, "!nguidlist show [page]"); return; }
        std::vector<vpnblocker::policy::GuidEntry> entries;
        int total = 0;
        if (!vpnblocker::policy::listGuids(page, entries, total, error)) { fail(n, name, error); return; }
        std::string t = "^xVPN NGUID WHITELIST ^9page ^7" + num(page) + "/" + pages(total) + "^9; ^7" + num(total) + " ^9entries\n";
        for (const auto& e : entries)
            t += "^7" + e.guid + (e.legacy ? " ^1[inactive] ^9" : " ^9") + displayReason(e.reason) + "\n";
        reply(n, t);
        return;
    }
    if (action == "add-nguid") {
        if (a.size() < 4) { usage(n, "!nguidlist add-nguid [nguid] [reason]"); return; }
        if (!vpnblocker::policy::addGuid(a[2], reasonFrom(a, 3), error)) { fail(n, name, error); return; }
        say(n, name, "saved NGUID exemption.");
        return;
    }
    if (action == "remove-nguid") {
        if (a.size() != 3) { usage(n, "!nguidlist remove-nguid [nguid]"); return; }
        if (!vpnblocker::policy::removeGuid(a[2], error)) { fail(n, name, error); return; }
        say(n, name, "removed NGUID exemption.");
        return;
    }
    usage(n, "!nguidlist show [page]  /  add-nguid  /  remove-nguid");
}

void cmdVpnCheck(int n, const std::vector<std::string>& a) {
    if (a.size() != 2) { usage(n, "!vpn-check [ip]"); return; }
    std::string error;
    if (!vpnblocker::requestIpCheck(n, a[1], error)) fail(n, "vpn-check", error);
}
}

extern "C" int VPN_Command(int n, const char* name, int argc, const char* const* argv) {
    std::vector<std::string> a;
    for (int i = 0; i < argc; ++i) a.push_back(argv[i] ? argv[i] : "");
    const std::string cmd = lower(name ? name : "");
    if (cmd == "vpn") cmdVpn(n, a);
    else if (cmd == "whitelist") cmdIpList(n, a, false);
    else if (cmd == "blacklist") cmdIpList(n, a, true);
    else if (cmd == "nguidlist") cmdNguidList(n, a);
    else if (cmd == "vpn-check") cmdVpnCheck(n, a);
    else return 0;
    return 1;
}
