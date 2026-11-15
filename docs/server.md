# Server setup

This page summarizes the files of a Nitmod Custom server. The installation steps are in [installation.md](installation.md).

## Mod folder

The mod folder is `nitmod_custom` and the server is started with `+set fs_game nitmod_custom`. It replaces the old `nitmod` folder.

## Files

| File | Purpose |
| --- | --- |
| `nitmod_custom.1.0.0.pk3` | Mod package. |
| `qagame.mp.x86_64.so`, `qagame.mp.i386.so`, `qagame_mp_x86.dll`, `qagame_mac` | Server module of your platform. |
| `nitmod_custom.cfg` | Mod settings. |
| `CCxAC/` | Anti-cheat rule files (see [ccxac.md](ccxac.md)). |
| `mapscripts/` | Map scripts. |
| `levels.db`, `commands.db`, `votes.db` | Databases used by the mod. |
| `GeoIP.dat` | GeoIP data file. |

## Loading the mod settings

Add these lines to `server.cfg` or `etlserver.cfg`, in the `etmain` folder:

```
// MOD CFG - put mod related vars in an own config
exec nitmod_custom.cfg
```

## Settings

The settings of the mod are cvars set in `nitmod_custom.cfg`. See [cvars.md](cvars.md) for the cvars added by Nitmod Custom and [commands.md](commands.md) for the administrator commands.

## Bots

Bots use Omni-bot and read the `omni-bot.cfg` of your server. See [bots.md](bots.md).

## Anti-cheat

CCxAC is controlled by `n_CCxAC`. See [ccxac.md](ccxac.md).
