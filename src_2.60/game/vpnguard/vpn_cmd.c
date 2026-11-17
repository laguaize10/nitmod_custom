/*
 * vpnguard/vpn_cmd.c
 *
 * Commandes admin du module VPN : !vpn, !whitelist, !blacklist, !nguidlist
 * et !vpn-check. C90 strict, thread moteur uniquement.
 *
 * Toutes les reponses passent par VPN_GReply(). Aucun appel a VpnNet_Poll(),
 * aucune attente reseau, aucune ecriture SQLite hors des fonctions VpnDb_*
 * prevues pour le thread moteur.
 *
 * Les messages sont ceux de l'ancien module, octet pour octet. Les messages
 * du coeur viennent de vpn_core.h ; ceux de la base viennent de vpn_db.h.
 * Aucune cle API n'est lue ni affichee ici.
 */
#include "vpn_bridge.h"
#include "vpn_core.h"
#include "vpn_db.h"
#include "vpn_util.h"

/* Chaque appel VPN_GReply est une seule ligne. Le plus long appel direct est
 * le succes de !vpn check cible : 251 octets theoriques avec un nom de 127
 * octets, 160 avec MAX_NETNAME 36. Une entree IP atteint 177 octets, une
 * entree NGUID 174, un en-tete de page 79, une ligne de statut 130. 256
 * suffit et garde chaque appel sous 300 octets. */
#define VPN_CMD_LINE_MAX 256

/* Les contrats de vpn_core.h et vpn_db.h garantissent moins de 128 octets. */
#define VPN_CMD_ERROR_MAX VPN_CORE_ERROR_MAX

/* Raison jointe : 100 octets valides au maximum. Le tampon est plus grand
 * que 101 pour qu'une raison trop longue soit refusee par ValidReason au
 * lieu d'etre silencieusement ramenee a 100 octets. */
#define VPN_CMD_REASON_MAX (VPNUTIL_REASON_MAX + 32)

/* VpnUtil_DisplayReason ecrit au plus 120 octets suivis de "...". */
#define VPN_CMD_DISPLAY_MAX (VPNUTIL_REASON_DISPLAY_MAX + 8)

#define VPN_CMD_NAME_MAX 128
#define VPN_CMD_USAGE_TEXT_MAX 160
#define VPN_CMD_USAGE_REPLY_MAX 160

static const char *VpnCmdArg(const char *const *argv, int argc, int index)
{
    if (!argv || index < 0 || index >= argc || !argv[index]) return "";
    return argv[index];
}

static const char *VpnCmdYesNo(int value)
{
    return value ? "yes" : "no";
}

static void VpnCmdUsage(int clientNum, const char *text)
{
    char reply[VPN_CMD_USAGE_REPLY_MAX];

    VpnUtil_Copy(reply, (int)sizeof(reply), "^9usage: ^g");
    VpnUtil_Append(reply, (int)sizeof(reply), text);
    VpnUtil_Append(reply, (int)sizeof(reply), "^7\n");
    VPN_GReply(clientNum, reply);
}

static void VpnCmdFail(int clientNum, const char *name, const char *message)
{
    char reply[VPN_CMD_LINE_MAX];

    VpnUtil_Copy(reply, (int)sizeof(reply), "^1");
    VpnUtil_Append(reply, (int)sizeof(reply), name);
    VpnUtil_Append(reply, (int)sizeof(reply), ": ^9");
    VpnUtil_Append(reply, (int)sizeof(reply), message);
    VpnUtil_Append(reply, (int)sizeof(reply), "\n");
    VPN_GReply(clientNum, reply);
}

static void VpnCmdSay(int clientNum, const char *name, const char *message)
{
    char reply[VPN_CMD_LINE_MAX];

    VpnUtil_Copy(reply, (int)sizeof(reply), "^x");
    VpnUtil_Append(reply, (int)sizeof(reply), name);
    VpnUtil_Append(reply, (int)sizeof(reply), ": ^9");
    VpnUtil_Append(reply, (int)sizeof(reply), message);
    VpnUtil_Append(reply, (int)sizeof(reply), "\n");
    VPN_GReply(clientNum, reply);
}

static void VpnCmdStatus(int clientNum)
{
    VpnCoreStatus status;
    char line[VPN_CMD_LINE_MAX];

    status = VpnCore_Status();

    VpnUtil_Copy(line, (int)sizeof(line), "^xVPNGUARD\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line), "^9Enabled: ^7");
    VpnUtil_Append(line, (int)sizeof(line),
                   VpnCmdYesNo(status.enabled));
    VpnUtil_Append(line, (int)sizeof(line),
                   "^9; platform available: ^7");
    VpnUtil_Append(line, (int)sizeof(line),
                   VpnCmdYesNo(status.available));
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line),
                 "^9Providers: vpnapi.io=^7");
    VpnUtil_Append(line, (int)sizeof(line),
                   VpnCmdYesNo(status.provider1));
    VpnUtil_Append(line, (int)sizeof(line), "^9, ipapi.is=^7");
    VpnUtil_Append(line, (int)sizeof(line),
                   VpnCmdYesNo(status.provider2));
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line),
                 "^9Exempt admin levels: above ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.maxLevel);
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line), "^9Queued: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.queued);
    VpnUtil_Append(line, (int)sizeof(line), "^9; allowed: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.allowed);
    VpnUtil_Append(line, (int)sizeof(line), "^9; blocked: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.blocked);
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line), "^9Unavailable: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.unavailable);
    VpnUtil_Append(line, (int)sizeof(line), "^9; exempt: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.exempt);
    VpnUtil_Append(line, (int)sizeof(line),
                   "^9; bots/local/private: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.skipped);
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line), "^9Database: ^7");
    VpnUtil_Append(line, (int)sizeof(line),
                   status.db.available ? "loaded" : "unavailable/disabled");
    VpnUtil_Append(line, (int)sizeof(line),
                   "^9; IP whitelist: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.db.whitelist);
    VpnUtil_Append(line, (int)sizeof(line),
                   "^9; IP blacklist: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.db.blacklist);
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    VpnUtil_Copy(line, (int)sizeof(line),
                 "^9NGUID exceptions: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line), status.db.guids);
    VpnUtil_Append(line, (int)sizeof(line),
                   "^9; inactive legacy entries: ^7");
    VpnUtil_AppendInt(line, (int)sizeof(line),
                      status.db.legacyGuids);
    VpnUtil_Append(line, (int)sizeof(line), "\n");
    VPN_GReply(clientNum, line);

    if (status.databaseError[0]) {
        VpnUtil_Copy(line, (int)sizeof(line), "^1");
        VpnUtil_Append(line, (int)sizeof(line),
                       status.databaseError);
        VpnUtil_Append(line, (int)sizeof(line), "\n");
        VPN_GReply(clientNum, line);
    }
}

static void VpnCmdCheck(int clientNum, int argc, const char *const *argv)
{
    VpnCoreStatus status;
    VpnCoreRecheck result;
    const char *targetText;
    char reply[VPN_CMD_LINE_MAX];
    char name[VPN_CMD_NAME_MAX];
    int target;
    int max;
    int i;
    int queued;
    int skipped;
    int unavailable;

    targetText = VpnCmdArg(argv, argc, 2);
    status = VpnCore_Status();
    if (!status.enabled) {
        VpnCmdFail(clientNum, "vpn",
                   "vpnGuard is disabled. Use !vpn on.");
        return;
    }

    if (VpnUtil_EqualNoCase(targetText, "all")) {
        queued = 0;
        skipped = 0;
        unavailable = 0;
        max = VPN_GMaxClients();
        for (i = 0; i < max; ++i) {
            if (VPN_GClientState(i) != 3) continue;
            result = VpnCore_Recheck(i);
            if (result == VPN_CORE_RECHECK_QUEUED) {
                ++queued;
            } else if (result == VPN_CORE_RECHECK_UNAVAILABLE ||
                       result == VPN_CORE_RECHECK_NO_PROVIDER) {
                ++unavailable;
            } else {
                ++skipped;
            }
        }
        VpnUtil_Copy(reply, (int)sizeof(reply), "^xvpn: ^9");
        VpnUtil_AppendInt(reply, (int)sizeof(reply), queued);
        VpnUtil_Append(reply, (int)sizeof(reply),
                       " checks queued; ");
        VpnUtil_AppendInt(reply, (int)sizeof(reply), skipped);
        VpnUtil_Append(reply, (int)sizeof(reply),
                       " exempt/bot/local skipped; ");
        VpnUtil_AppendInt(reply, (int)sizeof(reply), unavailable);
        VpnUtil_Append(reply, (int)sizeof(reply),
                       " without local rule or online provider.\n");
        VPN_GReply(clientNum, reply);
        return;
    }

    target = VPN_GResolveTarget(targetText);
    if (target < 0) {
        VpnCmdFail(clientNum, "vpn", "No unique player");
        return;
    }

    result = VpnCore_Recheck(target);
    if (result != VPN_CORE_RECHECK_QUEUED) {
        if (result == VPN_CORE_RECHECK_DISABLED) {
            VpnCmdFail(clientNum, "vpn",
                       "vpnGuard is disabled. Use !vpn on.");
        } else if (result == VPN_CORE_RECHECK_EXEMPT) {
            VpnCmdFail(clientNum, "vpn",
                       "This player is exempt by admin level or NGUID whitelist.");
        } else if (result == VPN_CORE_RECHECK_SKIPPED) {
            VpnCmdFail(clientNum, "vpn",
                       "Bots and local/private/reserved addresses are not checked.");
        } else if (result == VPN_CORE_RECHECK_UNAVAILABLE ||
                   result == VPN_CORE_RECHECK_NO_PROVIDER) {
            VpnCmdFail(clientNum, "vpn",
                       "No matching local policy rule or online provider is available.");
        } else {
            VpnCmdFail(clientNum, "vpn",
                       "The player cannot currently be checked.");
        }
        return;
    }

    name[0] = '\0';
    VPN_GClientName(target, name, (int)sizeof(name));
    VpnUtil_Copy(reply, (int)sizeof(reply),
                 "^xvpn: ^9fresh background check queued for ^7");
    VpnUtil_Append(reply, (int)sizeof(reply), name);
    VpnUtil_Append(reply, (int)sizeof(reply),
                   "^9. A positive result disconnects this player under the usual exemption rules.\n");
    VPN_GReply(clientNum, reply);
}

static void VpnCmdVpn(int clientNum, int argc, const char *const *argv)
{
    const char *action;
    VpnCoreStatus status;
    char reply[VPN_CMD_LINE_MAX];
    char error[VPN_CMD_ERROR_MAX];
    int enabled;

    action = (argc > 1) ? VpnCmdArg(argv, argc, 1) : "status";

    if (VpnUtil_EqualNoCase(action, "status")) {
        if (argc > 2) {
            VpnCmdUsage(clientNum,
                        "!vpn [status|on|off|reload]  /  !vpn check [name|slot#|all]");
            return;
        }
        VpnCmdStatus(clientNum);
        return;
    }

    if (VpnUtil_EqualNoCase(action, "on") ||
        VpnUtil_EqualNoCase(action, "off")) {
        if (argc != 2) {
            VpnCmdUsage(clientNum, "!vpn [status|on|off|reload]");
            return;
        }
        enabled = VpnUtil_EqualNoCase(action, "on");
        VpnCore_SetEnabled(enabled);
        status = VpnCore_Status();
        VpnUtil_Copy(reply, (int)sizeof(reply),
                     status.enabled ? "enabled." : "disabled.");
        if (status.enabled && !status.available) {
            VpnUtil_Append(reply, (int)sizeof(reply),
                           " Online lookups are unavailable on this platform.");
        } else if (status.enabled && !status.provider1 &&
                   !status.provider2) {
            VpnUtil_Append(reply, (int)sizeof(reply),
                           " No API provider is configured; only local policy rules are active.");
        }
        VpnCmdSay(clientNum, "vpn", reply);
        return;
    }

    if (VpnUtil_EqualNoCase(action, "reload")) {
        if (argc != 2) {
            VpnCmdUsage(clientNum, "!vpn reload");
            return;
        }
        if (!VpnCore_ReloadPolicy(error, (int)sizeof(error))) {
            VpnCmdFail(clientNum, "vpn", error);
            return;
        }
        VpnCmdSay(clientNum, "vpn",
                  "policy database reloaded; connected players will be re-evaluated.");
        return;
    }

    if (!VpnUtil_EqualNoCase(action, "check") || argc != 3) {
        VpnCmdUsage(clientNum,
                    "!vpn [status|on|off|reload]  /  !vpn check [name|slot#|all]");
        return;
    }

    VpnCmdCheck(clientNum, argc, argv);
}

static void VpnCmdIpList(int clientNum, int argc, const char *const *argv,
                         VpnDbList list, const char *name,
                         const char *title)
{
    const char *action;
    VpnDbIpEntry entries[VPN_DB_PAGE_SIZE];
    char line[VPN_CMD_LINE_MAX];
    char error[VPN_CMD_ERROR_MAX];
    char reason[VPN_CMD_REASON_MAX];
    char display[VPN_CMD_DISPLAY_MAX];
    char first[VPNUTIL_ADDRESS_TEXT_MAX];
    char last[VPNUTIL_ADDRESS_TEXT_MAX];
    char usageText[VPN_CMD_USAGE_TEXT_MAX];
    int page;
    int total;
    int count;
    int i;
    int id;
    int isRange;
    int reasonStart;
    int hasLast;
    unsigned int firstAddress;
    unsigned int lastAddress;

    (void)VpnCore_Status();
    action = (argc > 1) ? VpnCmdArg(argv, argc, 1) : "show";

    if (VpnUtil_EqualNoCase(action, "show")) {
        page = 1;
        if (argc > 3 ||
            (argc == 3 &&
             !VpnUtil_ParsePositiveInt(VpnCmdArg(argv, argc, 2), &page))) {
            VpnUtil_Copy(usageText, (int)sizeof(usageText), "!");
            VpnUtil_Append(usageText, (int)sizeof(usageText), name);
            VpnUtil_Append(usageText, (int)sizeof(usageText),
                           " show [page]");
            VpnCmdUsage(clientNum, usageText);
            return;
        }

        total = 0;
        if (!VpnDb_ListIps(list, page, entries, VPN_DB_PAGE_SIZE,
                           &total, error, (int)sizeof(error))) {
            VpnCmdFail(clientNum, name, error);
            return;
        }
        count = total - (page - 1) * VPN_DB_PAGE_SIZE;
        if (count > VPN_DB_PAGE_SIZE) count = VPN_DB_PAGE_SIZE;
        if (count < 0) count = 0;

        VpnUtil_Copy(line, (int)sizeof(line), "^x");
        VpnUtil_Append(line, (int)sizeof(line), title);
        VpnUtil_Append(line, (int)sizeof(line), " ^9page ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), page);
        VpnUtil_Append(line, (int)sizeof(line), "/");
        VpnUtil_AppendInt(line, (int)sizeof(line),
                          VpnUtil_PageCount(total));
        VpnUtil_Append(line, (int)sizeof(line), "^9; ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), total);
        VpnUtil_Append(line, (int)sizeof(line), " ^9entries\n");
        VPN_GReply(clientNum, line);

        for (i = 0; i < count; ++i) {
            VpnUtil_FormatIpv4(entries[i].first, first,
                               (int)sizeof(first));
            VpnUtil_FormatIpv4(entries[i].last, last,
                               (int)sizeof(last));
            VpnUtil_DisplayReason(entries[i].reason, display,
                                  (int)sizeof(display));
            VpnUtil_Copy(line, (int)sizeof(line), "^7");
            VpnUtil_AppendInt(line, (int)sizeof(line), entries[i].id);
            VpnUtil_Append(line, (int)sizeof(line), "  ^g");
            VpnUtil_Append(line, (int)sizeof(line), first);
            if (entries[i].last != entries[i].first) {
                VpnUtil_Append(line, (int)sizeof(line), " - ");
                VpnUtil_Append(line, (int)sizeof(line), last);
            }
            VpnUtil_Append(line, (int)sizeof(line), "  ^9");
            VpnUtil_Append(line, (int)sizeof(line), display);
            VpnUtil_Append(line, (int)sizeof(line), "\n");
            VPN_GReply(clientNum, line);
        }
        return;
    }

    if (VpnUtil_EqualNoCase(action, "add-ip") ||
        VpnUtil_EqualNoCase(action, "add-ip-range")) {
        isRange = VpnUtil_EqualNoCase(action, "add-ip-range");
        reasonStart = isRange ? 4 : 3;
        if (argc <= reasonStart) {
            VpnUtil_Copy(usageText, (int)sizeof(usageText), "!");
            VpnUtil_Append(usageText, (int)sizeof(usageText), name);
            VpnUtil_Append(usageText, (int)sizeof(usageText),
                           " add-ip [ip] [reason]  /  !");
            VpnUtil_Append(usageText, (int)sizeof(usageText), name);
            VpnUtil_Append(usageText, (int)sizeof(usageText),
                           " add-ip-range [start] [end] [reason]");
            VpnCmdUsage(clientNum, usageText);
            return;
        }

        if (!VpnUtil_ParseIpv4(VpnCmdArg(argv, argc, 2),
                               &firstAddress)) {
            VpnCmdFail(clientNum, name,
                       "Use dotted IPv4 addresses without a port.");
            return;
        }
        hasLast = isRange;
        if (isRange) {
            if (!VpnUtil_ParseIpv4(VpnCmdArg(argv, argc, 3),
                                   &lastAddress)) {
                VpnCmdFail(clientNum, name,
                           "Use dotted IPv4 addresses without a port.");
                return;
            }
            if (firstAddress > lastAddress) {
                VpnCmdFail(clientNum, name,
                           "The first IPv4 address must not exceed the last.");
                return;
            }
        } else {
            lastAddress = firstAddress;
        }

        VpnUtil_JoinArgs(argv, reasonStart, argc, reason,
                         (int)sizeof(reason));
        if (!VpnUtil_ValidReason(reason)) {
            VpnCmdFail(clientNum, name,
                       "A reason of 1 to 100 printable bytes is required.");
            return;
        }

        id = 0;
        if (!VpnDb_AddIp(list, firstAddress, lastAddress, hasLast,
                         reason, &id, error, (int)sizeof(error))) {
            VpnCmdFail(clientNum, name, error);
            return;
        }
        VpnUtil_Copy(line, (int)sizeof(line), "saved entry ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), id);
        VpnCmdSay(clientNum, name, line);
        return;
    }

    if (VpnUtil_EqualNoCase(action, "remove-entry")) {
        id = 0;
        if (argc != 3 ||
            !VpnUtil_ParsePositiveInt(VpnCmdArg(argv, argc, 2), &id)) {
            VpnUtil_Copy(usageText, (int)sizeof(usageText), "!");
            VpnUtil_Append(usageText, (int)sizeof(usageText), name);
            VpnUtil_Append(usageText, (int)sizeof(usageText),
                           " remove-entry [id]");
            VpnCmdUsage(clientNum, usageText);
            return;
        }
        if (!VpnDb_RemoveIp(list, id, error, (int)sizeof(error))) {
            VpnCmdFail(clientNum, name, error);
            return;
        }
        VpnUtil_Copy(line, (int)sizeof(line), "removed entry ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), id);
        VpnCmdSay(clientNum, name, line);
        return;
    }

    VpnUtil_Copy(usageText, (int)sizeof(usageText), "!");
    VpnUtil_Append(usageText, (int)sizeof(usageText), name);
    VpnUtil_Append(usageText, (int)sizeof(usageText),
                   " show [page]  /  add-ip  /  add-ip-range  /  remove-entry");
    VpnCmdUsage(clientNum, usageText);
}

static void VpnCmdNguidList(int clientNum, int argc,
                            const char *const *argv)
{
    const char *action;
    VpnDbGuidEntry entries[VPN_DB_PAGE_SIZE];
    char line[VPN_CMD_LINE_MAX];
    char error[VPN_CMD_ERROR_MAX];
    char reason[VPN_CMD_REASON_MAX];
    char display[VPN_CMD_DISPLAY_MAX];
    char normalized[VPNUTIL_NGUID_LEN + 1];
    int page;
    int total;
    int count;
    int i;

    (void)VpnCore_Status();
    action = (argc > 1) ? VpnCmdArg(argv, argc, 1) : "show";

    if (VpnUtil_EqualNoCase(action, "show")) {
        page = 1;
        if (argc > 3 ||
            (argc == 3 &&
             !VpnUtil_ParsePositiveInt(VpnCmdArg(argv, argc, 2), &page))) {
            VpnCmdUsage(clientNum, "!nguidlist show [page]");
            return;
        }

        total = 0;
        if (!VpnDb_ListGuids(page, entries, VPN_DB_PAGE_SIZE,
                             &total, error, (int)sizeof(error))) {
            VpnCmdFail(clientNum, "nguidlist", error);
            return;
        }
        count = total - (page - 1) * VPN_DB_PAGE_SIZE;
        if (count > VPN_DB_PAGE_SIZE) count = VPN_DB_PAGE_SIZE;
        if (count < 0) count = 0;

        VpnUtil_Copy(line, (int)sizeof(line),
                     "^xVPN NGUID WHITELIST ^9page ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), page);
        VpnUtil_Append(line, (int)sizeof(line), "/");
        VpnUtil_AppendInt(line, (int)sizeof(line),
                          VpnUtil_PageCount(total));
        VpnUtil_Append(line, (int)sizeof(line), "^9; ^7");
        VpnUtil_AppendInt(line, (int)sizeof(line), total);
        VpnUtil_Append(line, (int)sizeof(line), " ^9entries\n");
        VPN_GReply(clientNum, line);

        for (i = 0; i < count; ++i) {
            VpnUtil_DisplayReason(entries[i].reason, display,
                                  (int)sizeof(display));
            VpnUtil_Copy(line, (int)sizeof(line), "^7");
            VpnUtil_Append(line, (int)sizeof(line), entries[i].guid);
            if (entries[i].legacy) {
                VpnUtil_Append(line, (int)sizeof(line),
                               " ^1[inactive] ^9");
            } else {
                VpnUtil_Append(line, (int)sizeof(line), " ^9");
            }
            VpnUtil_Append(line, (int)sizeof(line), display);
            VpnUtil_Append(line, (int)sizeof(line), "\n");
            VPN_GReply(clientNum, line);
        }
        return;
    }

    if (VpnUtil_EqualNoCase(action, "add-nguid")) {
        if (argc < 4) {
            VpnCmdUsage(clientNum,
                        "!nguidlist add-nguid [nguid] [reason]");
            return;
        }
        if (!VpnUtil_NormalizeNguid(VpnCmdArg(argv, argc, 2),
                                    normalized,
                                    (int)sizeof(normalized))) {
            VpnCmdFail(clientNum, "nguidlist",
                       "Use a complete 32-character Nitmod NGUID.");
            return;
        }
        VpnUtil_JoinArgs(argv, 3, argc, reason, (int)sizeof(reason));
        if (!VpnUtil_ValidReason(reason)) {
            VpnCmdFail(clientNum, "nguidlist",
                       "A reason of 1 to 100 printable bytes is required.");
            return;
        }
        if (!VpnDb_AddGuid(normalized, reason, error,
                           (int)sizeof(error))) {
            VpnCmdFail(clientNum, "nguidlist", error);
            return;
        }
        VpnCmdSay(clientNum, "nguidlist",
                  "saved NGUID exemption.");
        return;
    }

    if (VpnUtil_EqualNoCase(action, "remove-nguid")) {
        if (argc != 3) {
            VpnCmdUsage(clientNum,
                        "!nguidlist remove-nguid [nguid]");
            return;
        }
        if (!VpnDb_RemoveGuid(VpnCmdArg(argv, argc, 2), error,
                              (int)sizeof(error))) {
            VpnCmdFail(clientNum, "nguidlist", error);
            return;
        }
        VpnCmdSay(clientNum, "nguidlist",
                  "removed NGUID exemption.");
        return;
    }

    VpnCmdUsage(clientNum,
                "!nguidlist show [page]  /  add-nguid  /  remove-nguid");
}

static void VpnCmdVpnCheck(int clientNum, int argc,
                           const char *const *argv)
{
    char error[VPN_CMD_ERROR_MAX];

    if (argc != 2) {
        VpnCmdUsage(clientNum, "!vpn-check [ip]");
        return;
    }
    if (!VpnCore_RequestIpCheck(clientNum,
                                VpnCmdArg(argv, argc, 1),
                                error, (int)sizeof(error))) {
        VpnCmdFail(clientNum, "vpn-check", error);
    }
}

int VPN_Command(int clientNum, const char *name, int argc,
                const char *const *argv)
{
    if (VpnUtil_EqualNoCase(name, "vpn")) {
        VpnCmdVpn(clientNum, argc, argv);
        return 1;
    }
    if (VpnUtil_EqualNoCase(name, "whitelist")) {
        VpnCmdIpList(clientNum, argc, argv, VPN_DB_LIST_WHITELIST,
                     "whitelist", "VPN WHITELIST");
        return 1;
    }
    if (VpnUtil_EqualNoCase(name, "blacklist")) {
        VpnCmdIpList(clientNum, argc, argv, VPN_DB_LIST_BLACKLIST,
                     "blacklist", "VPN BLACKLIST");
        return 1;
    }
    if (VpnUtil_EqualNoCase(name, "nguidlist")) {
        VpnCmdNguidList(clientNum, argc, argv);
        return 1;
    }
    if (VpnUtil_EqualNoCase(name, "vpn-check")) {
        VpnCmdVpnCheck(clientNum, argc, argv);
        return 1;
    }
    return 0;
}
