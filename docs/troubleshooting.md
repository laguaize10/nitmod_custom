# Troubleshooting

## The server shows a "?" icon in the server browser

The in-game server browser recognizes Nitmod servers from the mod folder name. The folder must contain `nitmod` (`nitmod_custom`) and the server must be started with `+set fs_game nitmod_custom`.

## CCxAC does not load its rules

The `CCxAC` folder from `nitmod_custom.zip` must be placed manually in the `nitmod_custom` folder of the server. The server does not create it. See [installation.md](installation.md#ccxac-folders).

## Where are the CCxAC screenshots and log?

On the first start the server creates a `CCxAC` folder in the mod folder of the engine home path (for example `~/.etlegacy/nitmod_custom/CCxAC` on Linux). It contains the player screenshots and `CCxAC_Violations.log`.

## The mod settings are not applied

Make sure `server.cfg` or `etlserver.cfg`, in the `etmain` folder, contains `exec nitmod_custom.cfg`. See [server.md](server.md#loading-the-mod-settings).

## Bot settings are back to their original values after a map change

This is expected. After a bot command (difficulty, `!botwar`), the values of `omni-bot.cfg` are restored on the next map. Change `omni-bot.cfg` to keep a value permanently.

## Client identity file (nckey.dat)

The client identity is stored in `nckey.dat` in the mod folder. It is created at the first connection and must be kept: deleting it creates a new identity, so a new level and XP on the servers. The file is separate from the `nkey.dat` used by N!tmod, so playing on both mods does not interfere.

## Map configs or map scripts are not used

Check that `g_mapConfigs` and `g_mapScriptDirectory` contain only a folder name (for example `mapConfigs`), not a full path. The server log shows `Nitmod: map configs queued` when the map config is found. The config file name must match the map name exactly.

## Reporting a problem

Open an issue with the Nitmod Custom version, the engine and version, the operating system, the architecture, the map and the steps to reproduce. Remove passwords and personal information from the console output you include.
