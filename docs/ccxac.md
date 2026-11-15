# CCxAC anti-cheat

CCxAC is the anti-cheat of Nitmod Custom. It is built into the game (qagame), client (cgame) and UI modules and replaces NxAC, which has been removed. CCxAC is built from JxAC.

## What it does

- **Forbidden cvar scan.** The server checks the cvars of connected clients against a list of forbidden cvars, read from `CCxAC/ccxac_cvars.cfg`.
- **Known cheat database.** Executables, DLLs and processes are matched against a database of known cheats, by name and SHA1 checksum, with an action (`kick`, `ban` or `log`).
- **MD5 denylist.** Loaded native game modules are recognized by their file contents, never by their file name. For a detected game hack, CCxAC tries a screenshot first, then bans permanently when auto ban is enabled, otherwise kicks.
- **Forced cvars.** The server can force cvar values on clients, from `CCxAC/ccxac_forcecvar.cfg`.
- **Wallhack / gamehack detector.** A client-side detector reports suspicious behavior to the server.
- **Player screenshots.** An administrator can take a screenshot of a player with `!ss`.
- **MAC address publishing.** The client publishes its MAC address, on Windows and on Linux.
- **Heartbeat.** The server expects a regular signal from the client (see `n_CCxAC_HeartbeatTimeout`).

## Files

The rule files are in the `CCxAC` folder of `nitmod_custom.zip`, to be placed in the `nitmod_custom` folder of the server. Each file is set by a cvar, with this default path:

| File | Cvar | Content |
| --- | --- | --- |
| `ccxac_cvars.cfg` | `n_CCxAC_CvarFile` | Forbidden cvars checked by the cvar scan. |
| `ccxac_cheats.cfg` | `n_CCxAC_CheatFile` | Known cheat database: type (`exe`, `dll` or `process`), name pattern, SHA1 checksum and action (`kick`, `ban` or `log`). |
| `ccxac_md5.cfg` | `n_CCxAC_Md5File` | MD5 denylist of native game modules: one 32-character MD5 per line, with an optional label. |
| `ccxac_forcecvar.cfg` | `n_CCxAC_ForceCvarFile` | Cvars forced on clients: `forcecvar <cvar> <value>` for an exact value, `sv_cvar <cvar> IN <min> <max>` for an allowed range, `sv_cvar <cvar> EQ <value>` for a required value. |
| `ccxac_cvarscan.cfg` | | Known cheat cvars with the action to take: `cvar_name,action` (`kick`, `ban` or `log`). |

At runtime the server creates a second `CCxAC` folder in the mod folder of the engine home path, with the player screenshots and `CCxAC_Violations.log`. See [installation.md](installation.md#ccxac-folders).

## Settings

| Cvar | Description |
| --- | --- |
| `n_CCxAC` | Enable CCxAC. |
| `n_CCxAC_ModuleScan` | Module scan. |
| `n_CCxAC_AntiTamper` | Anti-tamper checks. |
| `n_CCxAC_AutoBan` | Automatically ban detected cheaters. |
| `n_CCxAC_AutoKick` | Automatically kick detected cheaters. |
| `n_CCxAC_Require` | Require CCxAC on clients. |
| `n_CCxAC_CvarScan` | Forbidden-cvar scan. |
| `n_CCxAC_CvarScanWait` | Delay before the first cvar scan. |
| `n_CCxAC_CvarScanInterval` | Interval between cvar scans. |
| `n_CCxAC_CvarFile` | Rule file of the forbidden-cvar scan (default `CCxAC/ccxac_cvars.cfg`). |
| `n_CCxAC_CheatFile` | Known cheat database (default `CCxAC/ccxac_cheats.cfg`). |
| `n_CCxAC_Md5File` | MD5 denylist (default `CCxAC/ccxac_md5.cfg`). |
| `n_CCxAC_ForceCvarFile` | File of forced cvars (default `CCxAC/ccxac_forcecvar.cfg`). |
| `n_CCxAC_HeartbeatTimeout` | Client heartbeat timeout in milliseconds (default 60000). |
| `n_CCxAC_HeartbeatAdminExempt` | Exempt administrators from the heartbeat check. |
| `sv_CCxAC` | Read-only server info flag, set to 1 or 0 from `n_CCxAC`. Shown in the server browser and on the loading screen. |

See [cvars.md](cvars.md) for the values of the provided `nitmod_custom.cfg`.

## Commands

| Command | Description |
| --- | --- |
| `!ss` | Take a screenshot of a player. |

## Server browser

Servers running CCxAC advertise it with `sv_CCxAC`. The server browser can filter them with the `ui_browserCCxAConly` setting.

## Notes

CCxAC replaces NxAC: the NxAC cvars (`n_NxAC`, `sv_NxAC`, `ui_browserNxAConly`) are renamed `n_CCxAC`, `sv_CCxAC` and `ui_browserCCxAConly`.
