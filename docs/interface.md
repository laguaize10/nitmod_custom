# Interface and HUD

## Compass

The compass is displayed at the top left of the screen and is larger than in the original N!tmod.

## Fireteam overlay

The fireteam overlay, shown when you join or create a fireteam (F1), is displayed at the top right of the screen so that it is not hidden by the compass, which is at the top left.

## Help

`!help` lists the commands grouped by category, in colors.

## Loading screen

The loading screen shows the status of the server features as icons, including CCxAC (see [ccxac.md](ccxac.md)), and the mod name `N!tmod custom` at the bottom of the screen.

## Credits

The mod has its own credits menu, `credits_custom.menu`. The original N!tmod credits menu is kept; both are available from the N!tmod options menu.

## Logo

A custom logo is displayed under the warmup countdown.

## Server browser

- Nitmod servers are recognized from their mod folder name, which must contain `nitmod` (see [installation.md](installation.md)).
- Servers running CCxAC can be filtered with the CCxAC-only filter (`ui_browserCCxAConly`).

## Design (1.0.4)

The menus and the main screens use one design: anthracite panels with brass accents. Labels and decorations are images in `pak/ui/assets`; dynamic text uses the game fonts.

- **Main menu and in-game menu (ESC)**: narrow button columns, footer with the version and the CCxAC status, link to the project site.
- **OPTIONS and N!tmod custom options**: same style. The `SYSTEM` entry opens two pages, *N!tmod system* (display, quality, screenshots, audio, network, downloads) and *N!tmod system extended* (IRC client, console, demo, EDV, multiview). Their layout follows the ET Legacy system options; settings that need an ET Legacy engine feature are not included.
- **Server Info**: general information, mod information and a scrollable list of all the server settings.
- **Loading and connecting screens**: map picture, briefing, server message, feature icons and a progress bar. While a map downloads, the file name, speed, downloaded size and remaining time are shown.
- **Limbo (L)**, **scoreboard (TAB)** and **end-of-map windows** (map vote, chat, buttons) use the same colors.
- **Fonts**: `pak/fonts` replaces the four game fonts (`ariblk_16`, `ariblk_27`, `courbd_21`, `courbd_30`) with bitmap fonts generated from Liberation Sans Bold and Liberation Mono Bold by `tools/design/make_fonts.py`. Accented characters (Latin-1) are included.
- **Minimize**: the `minimize` console command minimizes the game window on Windows.

## Custom menu tabs

Server owners can add their own tabs to the main menu and to the in-game menu with the menu editor, see [menu-editor.md](menu-editor.md).
