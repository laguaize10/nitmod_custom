+ = Added
* = Fixed
~ = Modified
- = Removed


====================================================
[ nitmod_custom.1.0.4 - Dec. 17th 2026 ]
====================================================
+ New interface design (anthracite and brass): main menu, in-game menu, OPTIONS menu, N!tmod custom options, Server Info, loading screen, connecting and download screen, Limbo, scoreboard (TAB) and end-of-map windows (map vote, chat and buttons)
+ Server Info page redesigned, with a scrollable list of all the server settings
+ Connecting screen: while a map downloads, file name, speed, downloaded size and remaining time are shown; tips are shown when the server has no message
+ Limbo: larger player face, nickname and XP in framed boxes, the 7 medals are shown as icons with their name on mouse over, weapon statistics (shots, hits, accuracy) in framed rows, OK and CANCEL buttons at the bottom
+ New options pages "N!tmod system" and "N!tmod system extended": display, quality presets, screenshots, audio, network, downloads, IRC client, console, demo, EDV and multiview settings, modeled on the ET Legacy system options
+ New in-game bitmap fonts (Liberation Sans Bold and Liberation Mono Bold) with accented characters (Latin-1)
+ New logo (menus, loading screens, console background)
+ Menu editor (tools/menu-editor/nitmod_menu_editor.html): server owners can add their own tabs to the main menu and to the in-game menu and generate a separate pk3 (see docs/menu-editor.md)
* The minimize command now minimizes the game window on Windows (it only printed an error message)
~ Version number changed from 1.0.3 to 1.0.4


====================================================
[ nitmod_custom.1.0.3 - Dec. 5th 2026 ]
====================================================
* Fixed chat messages containing '=', '%' or accented characters being sent twice or displayed as codes
* Fixed bots being removed and re-added during warmup when a map config runs 'botwar -1' while botwar is already off
~ Version number changed from 1.0.2 to 1.0.3


====================================================
[ nitmod_custom.1.0.2 - Nov. 29th 2026 ]
====================================================
* Fixed the delayed admin greeting sound and message when joining a server
~ Version number changed from 1.0.1 to 1.0.2


====================================================
[ nitmod_custom.1.0.1 - Nov. 24th 2026 ]
====================================================
* Level and XP are no longer lost when switching between N!tmod and nitmod_custom: the player
  identifier cvar is now nc_guid (it was n_guid, shared with N!tmod)
~ Version number changed from 1.0.0 to 1.0.1


====================================================
[ nitmod_custom.1.0.0 - Nov. 9th 2026 ]
====================================================
Unofficial custom version based on N!tmod 2.3.5 (not an official N!tmod release).

+ CCxAC, an in-house anti-cheat replacing NxAC, built directly into qagame/cgame/ui
+ CCxAC: forbidden cvars scan (165 rules, CCxAC/cvars.cfg) and forcecvar support
+ CCxAC: client-side wallhack/gamehack detector
+ CCxAC: player screenshots
+ CCxAC: client MAC address publishing (Windows and Linux)
+ CCxAC cvars: sv_CCxAC, n_CCxAC, n_CCxAC_ModuleScan, n_CCxAC_AntiTamper, n_CCxAC_AutoBan,
  n_CCxAC_AutoKick, n_CCxAC_Require, n_CCxAC_CvarScan, n_CCxAC_CvarScanWait,
  n_CCxAC_CvarScanInterval, n_CCxAC_ForceCvarFile, n_CCxAC_HeartbeatTimeout,
  n_CCxAC_HeartbeatAdminExempt
+ VPN guard (online provider checks, local database vpnguard.sqlite, log file vpnguard.log
  with IP, n_guid, name, MAC and total)
+ VPN guard cvars: g_vpnGuardEnabled, g_vpnGuardApiKey1, g_vpnGuardApiKey2,
  g_vpnGuardMaxLevel, g_vpnGuardBanMessageVPN, g_vpnGuardBanMessageBlacklist,
  g_vpnGuardDBPath
+ g_vpnGuardMaxLevel: if the highest level in levels.db is 12 and this is set to 10, every
  player with no level or up to level 10 who uses a VPN is refused on the server
+ New admin commands (listed in !help):
  !ss - Takes a screenshot of a player (CCxAC)
  !map - Choose a map with !map mapname
  !maplist - List all maps without .bsp (use the name with !map)
  !maxbots - Sets the maximum number of bots on the server
  !minbots - Sets the minimum number of bots on the server
  !botwar - Bots against humans: 1=Allies 2=Axis (example: !botwar 1 2 3)
  !botsveryeasy - Sets bot difficulty to 2
  !botseasy - Sets bot difficulty to 3
  !botsmed - Sets bot difficulty to 4
  !botshard - Sets bot difficulty to 5
  !botsultra - Sets bot difficulty to 6
  !vpn - Manage the VPN guard or queue fresh background checks
  !whitelist - Manage persistent VPN IPv4 exemptions and ranges
  !blacklist - Manage persistent VPN IPv4 blocks and ranges
  !nguidlist - Manage persistent VPN exemptions by NGUID
  !vpn-check - Check one public IPv4 address against local rules and online providers
  !axisflags - Sets the country flag shown for Axis bots (no argument = list of countries)
  !alliesflags - Sets the country flag shown for Allies bots (no argument = list of countries)
  !axisflagsoff - Axis bots use their original flag again
  !alliesflagsoff - Allies bots use their original flag again
+ Bot country flags cvars: g_botFlagAxis, g_botFlagAllies (0-250, -1 = original flag)
+ !botwar -1 disables the botwar mode
~ Compass moved to the top left of the screen and enlarged
~ Fireteam overlay moved to the top right of the screen (the compass now takes the top left)
~ The client identity file is now nckey.dat instead of nkey.dat, so it no longer interferes with the nkey.dat of N!tmod (players who play on both keep a separate identity on each)
~ !help: the command list is now grouped by category and colored
~ sv_NxAC replaced by sv_CCxAC, n_NxAC replaced by n_CCxAC
~ ui_browserNxAConly replaced by ui_browserCCxAConly
* !map: the server stayed on the current map instead of changing to the new one
- NxAC removed (cvar scan, checksums, screenshot/file transfer, TCP)

====================================================
[ N!tmod 2.3.5 - Feb. 14th 2023]
====================================================
* Players losing all their XP after a map change or reconnect
* Players losing XP in some skills (mainly CovertOps skill) after reaching a very high XP amount
+ Intermission visual hit regions
* Potential client crash when invalid weapon number was passed to the 'class' command.
* Cancel vote when intermission starts
~ Setting n_NxAC to 0 on the server will not report violations at all
~ NxAC version 2.3 - Fix compatibility with recent ET:Legacy updates 

====================================================
[ N!tmod 2.3.4 Beta 4 ]
====================================================

* g_fixedPhysics was broken (since version 2.2)
* UI_Alloc crash on Linux/MacOS x86_64
* Empty awards during intermission
* Empty crashlogs on Linux x86_64
~ Separate server crash logs (crash_mapname_date_time.log)
~ MAX_CUSTOM_COMMANDS from 64 to 96 (on request for a server that had too many, but I don't recommend it)
~ Optimized ClientUserInfoChanged checks and log messages when dropping a client
~ SQLite errors are now logged to g_log
~ NxAC version 2.2 - Improved stability
+ EXPERIMENTAL - Compatibility with ET:Legacy server demos (some crashes are still to be fixed)

====================================================
[ N!tmod 2.3.4 Beta 3 ]
====================================================

* Fixed a remaining crash/freeze issue reported right after 2.3.4-b2 release

====================================================
[ N!tmod 2.3.4 Beta 2 -- !!DEPRECATED / NOT RECOMMENDED!!
====================================================

* Increased MAX_MENUS and MAX_MENUITEMS to fix some server's custom menus not loading
* Don't activate triggers (escort vehicles for example) when playing dead
* First blood and First headshot announces (broken in 2.3.4-b1)
* Vote message sometimes staying on screen (untested, very tricky to reproduce, but should no longer happen)
* Crash/freeze on Windows after vid_restart/map change due to NxAC
* Faster SQLite queries
+ Re-enabled MacOS 32 bit support (untested)
+ MacOS server library (qagame_mac) AKA it is now possible to host a N!tmod server on MacOS !
+ It is now possible to find users by IP address or MAC address with !userlist
+ Players muted through votes will be muted for g_defaultMute seconds
+ /csinfo 'dumpall' argument (server side, for debugging purposes)
+ Server's NxAC status icon on map loading screen
~ Modified some N!tmod specific menus
~ Enabled "configstrings" command again (client side, for debugging purposes)
~ Nicer shoutcaster/spectator names above players
~ Modified MacOS Minimum version to 10.8 (was 10.12 in 2.3.4-b1)
~ More code cleanup and compiler warnings fixed
~ Some critical parts of the NxAC code on Windows have been rewritten from scratch
- Server's Punkbuster status icon on map loading screen

====================================================
[ N!tmod 2.3.4 Beta 1 ]
====================================================

+ Linux 64 bit support (client + server)
+ MacOS 64 bit support (client)
+ Support for Omni-Bot 64 bit (if server is running x86_64)
+ Missing class menus files
+ "mod_build" serverinfo cvar
+ Build CPU type in !about output, crashlogs, G_InitGame
+ Don't use "screenshotJPEG" when using ET:Legacy and cg_useScreenshotJPEG = 1
+ !about now shows buil-in SQLite API version
+ "humans" statusResponse key (used by UI serverlist)
+ Ingame serverlist will now hide serverfacades and server returning no or invalid statusResponse
+ cg_pmSounds: 0 - Disable sound notification for PM/Adminchat | 1 - Enable
+ Ingame serverlist now displays real human counts based on statusResponse "humans" key (also compatible with ET:Legacy "humans" infoResponse key, if server and client are running ET:Legacy. Otherwise based on ping)
+ Experimental widescreen support for UI and modified menu files accordingly
- MacOS PPC support
- MacOS 32 bit support
- Ingame serverlist "TR" column
~ Built-in SQLite Interface updated to version 3.35.5 (previously 3.8.5)
~ g_hitboxes now doesn't uses any extra entities
~ Code cleanup and fixed many compiler warnings
~ Code optimizations for faster game frame processing
* cg_autoaction demo recording, for good
* "Wounded names" were sometimes drawn for current player when dying
* Potential bug where CG_RegisterClients would fail on connect/vid_restart/map_restart, resulting in missing players info until their userinfo was changed
* Potential (unconfirmed) client crash/freeze when connecting/switching maps
* "EV_BULLET_HIT_WALL" on players bbox with g_hitboxes enabled
* cg_autoaction stats dump generating bad file/folder names
* g_GUIDChecks could potentially allow players with an invalid/spoofed NGUID
* First poison hit had no effect on teammates if g_friendlyFire flag 2 (half damage) was set
* Revive hitbox height was sometimes wrong, revives should be easier now
* revive/knife/poison hitbox height was too small with g_hitboxes enabled
* Self poisoning with g_hitboxes enabled
* Flackjecket powerup didn't reduce tripmine damage taken
* some commands feedback typos
* Players sometimes respawning in enemy spawnpoints when none were available (on servers with a lot of players)
* Loading 'levels.db' instead of 'votes.db' after automatically creating default 'votes.db' if it didn't exist
* Potential server crash with error message "nitrox_CSIndex: overflow" due to alternative configstrings system introduced in version 2.2 (never reported, but happened on the test server a few times)
* et_ClientUserinfoChanged LUA callback was sometimes not called
* LUA et.gentity_get "sess.muted" field was always returning -1
* NxAC Faster screenshot file transfer
* NxAC Fixed empty/black/corrupted screenshots
* NxAC bug where it could ban bots/players connecting after another player was automatically banned
* NxAC bug where a player could escape an automatic ban if the server was still waiting for the auto screenshot

====================================================
[ N!tmod 2.3.2 (Build 20210131) ]
====================================================

+ g_disableComplaints flag 8 (Disable complaints for tripmines teamkills)
+ Some global awards
+ g_artilleryHints (0 - Disable | 1 - Enable team artillery zone hints)
+ cg_artilleryHints (0 - Disable | 1 - Display team artillery zone hints, if enabled on server)
+ 'nopm' admin flag - Disable private messages for levels or users with this flag
* Global Backstabs stats were incremented when backstabing a teammate
* Bug with mortar cam frame staying on screen during whole map
* /team exploit allowing players to spawn with other classes weapons if g_pickAnyWeapon was enabled
* HUD XP was no longer flashing yellow after increasing since recent builds
* Players could walk with scoped weapons if global stats were displayed on screen
* cg_autoaction demo recording sometimes not working
~ HUD BS/HS stats now flash green for a short time when they increase
~ Renamed some global awards
~ Notifications popups (top right of the screen for awards, private messages...)
~ Global stats window size and opacity
~ Code optimizations
~ Loading screen progress bar
- "globalstats" command is no longer bound to N key by default

====================================================
[ N!tmod 2.3.2 (Build 20201231) ]
====================================================

* Mod couldn't load on Linux/MacOS (MacOS Remains untested because I don't have a Mac at home...)
* Something was wrong with shuffle by K/D Ratio

====================================================
[ N!tmod 2.3.2 (Build 20201228-1) ]
====================================================
* Self-stab bug with g_hitboxes enabled (Thanks to eG clan for help with debugging).
* Announcer ("prepare to fight", etc) was sometimes corrupted
~ Announcer font (kill assistance, etc...)
+ Objectives announces on screen (when planting, destroying, damaging, etc...)
* Typo when tripmine was set
+ Intermission Awards 'emojis'
+ LUA et_obituary can now replace the default obituaries with it's return value (Request #54)
* Typo when tripmine was set
* BUG #73 Satchel bug where satchel would only damage players but not objectives around
* Satchel bug where satchel wouldnt drop (related to BUG #73)
* BUG #70 Medics couldn't pick Sten at all when g_pickAnyWeapon was enabled (except if g_weapons 512 flag was set)
~ Avoid flooding client with server commands when arming/disarming dyna/mines
+ Objective hints, makes it easier to find objectives to construct/destroy (experimental)
+ cg_objectiveHints client cvar
+ 'cg_drawHUDStats' cvar (0/1): toggle drawing N!tmod's HUD stats
~ Reworked some HUD text elements to make them easier to read on bright maps
+ 'cg_woundedNames' cvar (0/1): Draw names above wounded players when playing as a medic. Wounded players will also see nearby medics names.
+ 'cg_drawBanners' cvar (0/1): Allow disabling drawing of server banners (requested on Facebook and bug tracker).
+ !seen output now displas UserID (NGUID last 8 chars)
