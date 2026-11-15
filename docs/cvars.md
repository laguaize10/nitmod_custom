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

## Lua

| Setting | In `nitmod_custom.cfg` | Description |
| --- | --- | --- |
| `lua_modules` | empty | Lua modules loaded by the server, for example `set lua_modules "dynamite_counter.lua"`. |
