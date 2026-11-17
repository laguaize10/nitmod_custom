# Cvar reference

Cvars added by Nitmod Custom. Set them in `nitmod_custom.cfg`. The "In `nitmod_custom.cfg`" column shows the value written in the file provided in `nitmod_custom.zip`. An empty value (`""`) means the file leaves it empty; the comments in the file describe the accepted values.

## Bot country flags

| Cvar | In `nitmod_custom.cfg` | Description |
| --- | --- | --- |
| `g_botFlagAxis` | empty | Flag shown for Axis bots: 0 to 250, -1 = original flag. Set with `!axisflags`. |
| `g_botFlagAllies` | empty | Flag shown for Allied bots: 0 to 250, -1 = original flag. Set with `!alliesflags`. |

## CCxAC anti-cheat

| Cvar | In `nitmod_custom.cfg` | Description |
| --- | --- | --- |
| `n_CCxAC` | empty | Enable CCxAC. |
| `sv_CCxAC` | not set | Read-only server info flag (1 or 0) set automatically from `n_CCxAC`. Shown in the server browser and on the loading screen. |
| `n_CCxAC_ModuleScan` | empty | Enable the client module scan. |
| `n_CCxAC_AntiTamper` | empty | Enable anti-tamper checks. |
| `n_CCxAC_AutoBan` | empty | Automatically ban detected cheaters. |
| `n_CCxAC_AutoKick` | empty | Automatically kick detected cheaters. |
| `n_CCxAC_Require` | empty | Require CCxAC on clients. |
| `n_CCxAC_CvarScan` | `1` | Enable the forbidden-cvar scan. |
| `n_CCxAC_CvarScanWait` | `10000` | Delay before the first cvar scan. |
| `n_CCxAC_CvarScanInterval` | `300000` | Interval between cvar scans. |
| `n_CCxAC_ForceCvarFile` | not set | File of cvars forced on clients. The built-in default is `CCxAC/ccxac_forcecvar.cfg`. |
| `n_CCxAC_HeartbeatTimeout` | `3600000` | Client heartbeat timeout in milliseconds. The built-in default is 60000. |
| `n_CCxAC_HeartbeatAdminExempt` | empty | Exempt administrators from the heartbeat check. |

## vpnGuard

vpnGuard blocks players who connect through a VPN or proxy. Each player IP is checked against local whitelist/blacklist lists and optional online checks. Players above `g_vpnGuardMaxLevel`, and NGUIDs in the NGUID whitelist, are never blocked.

| Cvar | In `nitmod_custom.cfg` | Description |
| --- | --- | --- |
| `g_vpnGuardEnabled` | `` | Enable vpnGuard. `1` = active, `0` = disabled. Can also be changed in game with `!vpn on` / `!vpn off`. |
| `g_vpnGuardApiKey1` | `` | API key used for the first online VPN/proxy check. Without an API key, only local whitelist/blacklist lists are used. |
| `g_vpnGuardApiKey2` | `` | API key used for the second online VPN/proxy check. |
| `g_vpnGuardMaxLevel` | `10` | Players with an admin level above this value are never blocked. |
| `g_vpnGuardBanMessageVPN` | `VPN : VPN et proxy interdits sur ce serveur` | Message shown to a player refused because their IP is detected as a VPN or proxy. |
| `g_vpnGuardBanMessageBlacklist` | `Liste noire : Votre adresse IP est bannie de ce serveur` | Message shown to a player whose IP address is present in the vpnGuard blacklist. |

## Lua

| Setting | In `nitmod_custom.cfg` | Description |
| --- | --- | --- |
| `lua_modules` | empty | Lua modules loaded by the server, for example `set lua_modules "dynamite_counter.lua"`. |
