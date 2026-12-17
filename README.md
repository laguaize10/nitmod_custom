# Nitmod Custom

**An unofficial reconstruction and continued development of the N!tmod mod for Wolfenstein: Enemy Territory.**

Nitmod Custom recreates the N!tmod-specific game, client and UI modules (qagame, cgame, ui). **This repository does not contain the original N!tmod source code or binaries.** Its behavior has been rebuilt through binary analysis, comparison with the original mod and new source implementation. Retained Enemy Territory SDK code and third-party components remain credited to their respective authors.

Current version: **nitmod_custom 1.0.4**, based on N!tmod 2.3.5. This community project is independent of the original N!tmod authors and of the original Enemy Territory developers. It is not an official release and makes no claim of complete behavioral parity.

## Play and configure

Nitmod Custom requires Wolfenstein: Enemy Territory 2.60b or a compatible engine such as ET: Legacy.

- [Installation and upgrades](docs/installation.md)
- [Server setup](docs/server.md)
- [Admin commands](docs/commands.md)
- [CCxAC anti-cheat](docs/ccxac.md)
- [Bots](docs/bots.md)
- [Interface and HUD](docs/interface.md)
- [Menu editor (your own menu tabs)](docs/menu-editor.md)
- [Cvar reference](docs/cvars.md)
- [Changelog, including the original N!tmod history](CHANGELOG.md)
- [Troubleshooting](docs/troubleshooting.md)

## Features

- **CCxAC anti-cheat**, built into the game, client and UI modules and replacing NxAC: forbidden-cvar scan, forced cvars, a client-side wallhack/gamehack detector, player screenshots and client MAC address publishing on Windows and Linux.
- **Bot management commands**: `!minbots`, `!maxbots`, `!botwar` (bots against humans) and five difficulty levels from `!botsveryeasy` to `!botsultra`.
- **Country flags for bots**: choose the flag shown for Axis and Allied bots with `!axisflags` and `!alliesflags`, and restore the original with `!axisflagsoff` and `!alliesflagsoff`.
- **Map commands**: `!map` to choose a map and `!maplist` to list the available maps.
- **Screenshots on demand**: `!ss` takes a screenshot of a player with CCxAC.
- **Compass** moved to the top left of the screen and enlarged.
- **`!help`** grouped in colored categories.
- **New interface design**: anthracite and brass menus, Server Info, loading and download screens, Limbo, scoreboard, end-of-map screens, new fonts and logo, and complete system options pages (see [interface.md](docs/interface.md)).
- **Menu editor**: add your own tabs to the main menu and to the in-game menu from a web page, without editing menu files (see [menu-editor.md](docs/menu-editor.md)).
- **Server browser**: Nitmod servers are recognized by their mod folder name, and servers running CCxAC can be filtered.

See the [changelog](CHANGELOG.md) for the full list of Added, Fixed, Modified and Removed entries.

## Screenshots

### Loading screen

![Loading screen](docs/images/loading.png)

*Map picture, welcome text, server feature icons and progress bar.*

### Download screen

![Download screen](docs/images/download.jpg)

*File name, speed, downloaded size and remaining time.*

### N!tmod options menu

![N!tmod options menu](docs/images/menu-nitmod-options.jpg)

*The `N!tmod custom` menu, reached from OPTIONS.*

### System page

![System page](docs/images/menu-system.jpg)

*Display, quality, audio, network and download settings on one page.*

### Limbo menu

![Limbo menu](docs/images/limbo.jpg)

*Command map, player setup, classes and objectives.*

### Map vote and end of map

![Map vote](docs/images/mapvote.jpg)

![End of map scoreboard](docs/images/endmap-scoreboard.jpg)

*The map vote and the scoreboard shown at the end of the map.*

### Custom menu tabs

![MAIN menu with a custom MINIMIZE tab](docs/images/menu-custom-tab.jpg)

![Menu editor](docs/images/menu-editor.png)

*Server owners can add their own tabs with the [menu editor](docs/menu-editor.md). Here, a MINIMIZE tab added to the in-game menu.*

### Scoreboard (TAB)

![Scoreboard](docs/images/scoreboard-tab.jpg)

*Mission time, map name, team totals, classes, ranks, K/D, XP and ping, with the bot country flags.*

### Scoreboard with bot country flags

![Scoreboard with bot country flags](docs/images/team.png)

*Country flags for the bots: German for the Axis and French for the Allies, set with `!axisflags` and `!alliesflags`.*

### Compass

![Compass at the top left of the screen](docs/images/ingame.png)

*The compass is displayed at the top left of the screen and is larger than in the original N!tmod.*

### Help

![Help command in the console](docs/images/help.png)

*`!help` lists the commands grouped by colored categories.*

## Downloads

The [Releases page](../../releases) provides:

| File | Purpose |
| --- | --- |
| `nitmod_custom.1.0.4.pk3` | Client and server package with the mod assets and the client modules for all platforms. |
| `nitmod_custom.zip` | The `nitmod_custom` server folder with the configuration files. |
| `qagame.mp.x86_64.so` | Server module, Linux x86_64. |
| `qagame.mp.i386.so` | Server module, Linux i386. |
| `qagame_mp_x86.dll` | Server module, Windows x86. |
| `qagame_mac` | Server module, macOS (untested). |

The [installation guide](docs/installation.md) explains where each file goes. The mod folder is named `nitmod_custom` and replaces the old `nitmod` folder.

## Platforms

| Platform | Client modules | Server module | How to build |
| --- | --- | --- | --- |
| Linux x86_64 | `cgame.mp.x86_64.so`, `ui.mp.x86_64.so` | `qagame.mp.x86_64.so` | [BUILDING.md](BUILDING.md#linux-x86_64-native) |
| Linux i386 | `cgame.mp.i386.so`, `ui.mp.i386.so` | `qagame.mp.i386.so` | [BUILDING.md](BUILDING.md#linux-i386-native-multilib) |
| Windows x86 | `cgame_mp_x86.dll`, `ui_mp_x86.dll` | `qagame_mp_x86.dll` | [BUILDING.md](BUILDING.md#windows-x86-mingw-w64-cross-compile) |
| macOS | `cgame_mac`, `ui_mac` | `qagame_mac` | [BUILDING.md](BUILDING.md#macos-cross-compiled-with-zig) |

Cross-compilation scripts (zig for Linux and macOS, MinGW-w64 for Windows) are in `tools/toolchains/`. Each platform requires a matching engine host. The macOS modules are untested.

## Build from source

Use CMake 3.20 or newer and a C/C++ toolchain.

```sh
cmake -S src_2.60 -B build/x86_64 -DCMAKE_BUILD_TYPE=Release -DNITMOD_ARCH=x86_64 -DBUILD_TESTING=OFF
cmake --build build/x86_64 -j4
```

[BUILDING.md](BUILDING.md) covers every platform, builds that run on older Linux distributions and the packaging of the pk3 with `tools/make_pk3.sh`.

## Repository layout

| Folder | Content |
| --- | --- |
| `src_2.60/` | Source code of the game (qagame), client (cgame) and UI modules, with the bundled Lua and SQLite sources and the Omni-bot interface. |
| `pak/` | Mod assets packed into the pk3: menus, shaders, scripts, textures and icons. |
| `tools/` | CMake helpers, cross-compilation toolchains and `make_pk3.sh`. |
| `docs/` | The documentation of the mod. |

## Credits and origins

| Contributor / project | Contribution or origin |
| --- | --- |
| **La-Co@sT** | Maintainer of nitmod_custom: administrator commands, interface changes, replacement of NxAC with CCxAC. |
| **ETc\|#.Jay.#** | Author of JxAC, the anti-cheat code CCxAC is built from. |
| **N!trox\***, **Nico$**, **77Killer** | Original N!tmod development. |
| **id Software, Splash Damage, Activision** | [Enemy Territory technology and source](https://github.com/id-Software/Enemy-Territory). |
| **Omni-bot contributors** | [Omni-bot](https://github.com/jswigart/omni-bot) bot framework used for the bots. |
| **ET Legacy** | The scoreboard (TAB screen) is inspired by the ET Legacy mod. |
| **Lua and SQLite authors** | Scripting and database components bundled in the source tree. |

Special thanks to YCN-Hosting, to everyone who reported bugs and gave new ideas, to blINk, and to the NoQuarter and ETPub teams. The [full credits and provenance](docs/credits.md) list every contributor and the license boundaries.

## License

The source code is distributed under the GNU General Public License, version 3 or later. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).

## Reporting issues

Report problems in the issue tracker with the Nitmod Custom version, engine and version, operating system, architecture, map and reproducible steps. Include relevant console output with passwords and personal information removed.
