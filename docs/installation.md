# Installation

Nitmod Custom is a mod for Wolfenstein: Enemy Territory (2.60b or a compatible engine such as ET: Legacy). It is installed in a mod folder named `nitmod_custom`.

The folder name matters: it must contain `nitmod`, because the in-game server browser recognizes Nitmod servers from the mod folder name and shows the Nit icon.

## Downloads

All files are on the Releases page.

| File | Purpose |
| --- | --- |
| `nitmod_custom.1.0.3.pk3` | Client and server package: mod assets and the client modules (cgame, ui) for all platforms. |
| `nitmod_custom.zip` | The `nitmod_custom` folder with the server configuration files (`nitmod_custom.cfg`, `CCxAC/`, `mapscripts/`, `levels.db`, `commands.db`, `votes.db`, `GeoIP.dat`). |
| `qagame.mp.x86_64.so` | Server module, Linux x86_64. |
| `qagame.mp.i386.so` | Server module, Linux i386. |
| `qagame_mp_x86.dll` | Server module, Windows x86. |
| `qagame_mac` | Server module, macOS (untested). |

## Client

Copy `nitmod_custom.1.0.3.pk3` into the `nitmod_custom` folder of your game. Remove older Nitmod pk3 files from that folder, then start the game and select the mod.

## Server

The `nitmod_custom` folder holds the server configuration files. It replaces the old `nitmod` folder, so do not keep using a `nitmod` folder next to it.

1. Extract `nitmod_custom.zip` in the game folder of the server. It creates the `nitmod_custom` folder.
2. Copy these files into the `nitmod_custom` folder:
   - `nitmod_custom.1.0.3.pk3`
   - the server module for the server platform: `qagame.mp.x86_64.so`, `qagame.mp.i386.so`, `qagame_mp_x86.dll` or `qagame_mac`
3. Move your own settings from the old `nitmod` folder into `nitmod_custom`.
4. Load the mod settings from your main server configuration. Open `server.cfg` or `etlserver.cfg` in the `etmain` folder and add:

```
// MOD CFG - put mod related vars in an own config
exec nitmod_custom.cfg
```

5. Start the server with `+set fs_game nitmod_custom`.

## CCxAC folders

CCxAC uses two different folders named `CCxAC`.

- **Rules folder (manual).** The `CCxAC` folder inside `nitmod_custom` (from `nitmod_custom.zip`) contains the anti-cheat rule files: `ccxac_cheats.cfg`, `ccxac_cvars.cfg`, `ccxac_cvarscan.cfg`, `ccxac_forcecvar.cfg` and `ccxac_md5.cfg`. You must put it there yourself; the server does not create it.
- **Runtime folder (automatic).** On the first start, the server creates a `CCxAC` folder in the mod folder of the engine home path (for example `~/.etlegacy/nitmod_custom/CCxAC` on Linux). It receives the player screenshots and the `CCxAC_Violations.log` file.

The anti-cheat is controlled by `n_CCxAC` (see [cvars.md](cvars.md)).

## Omni-bot

Bots use Omni-bot. Each server keeps its own `omni-bot.cfg`; Nitmod Custom reads its values (difficulty, maximum number of bots, versus mode) and restores them on the next map after `!botwar` or a difficulty command.

## Upgrading

Replace the old pk3 and the server module with the new ones and restart the server. Keep your own configuration file and databases (`nitmod_custom.cfg`, `levels.db`, `commands.db`, `votes.db`): do not overwrite them when you extract a new `nitmod_custom.zip`.

## Build the pk3 yourself

The pk3 contains the mod assets from `pak/` and the client modules (cgame and ui) for every platform.

1. Build the modules for each platform (see [BUILDING.md](../BUILDING.md)).
2. Put the client modules in one folder: `cgame.mp.x86_64.so`, `ui.mp.x86_64.so`, `cgame.mp.i386.so`, `ui.mp.i386.so`, `cgame_mp_x86.dll`, `ui_mp_x86.dll`, `cgame_mac`, `ui_mac`.
3. From the repository root, run:

```sh
tools/make_pk3.sh <folder with the modules>
```

The package is created in `build/nitmod_custom.1.0.3.pk3`. `zip` must be installed.
