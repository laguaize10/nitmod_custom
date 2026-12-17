# Menu editor

Server owners often ship their own pk3 next to the mod (skins, weapons, sounds). The menu editor adds your own tabs to the main menu and to the in-game (ESC) menu without editing any `.menu` file.

![Menu editor](images/menu-editor.png)

## Use

1. Open `tools/menu-editor/nitmod_menu_editor.html` in a web browser. Nothing has to be installed.
2. Fill in up to 6 tabs:
   - **Name**: up to 12 letters. Color codes work, for example `^7MIN^5IMI^1ZE`.
   - **Action**: *Link* (opens a web address, `https://...`), *Connect* (`ip:port` of a server), *Command* (a console command; separate several with `;`) or *Open a menu* (the name of a game menu, for example `credits_nit`).
   - **Show in**: main menu, in-game menu or both. Each menu shows up to 4 added tabs.
3. Choose the file name (it must start with `zzz`, the game loads pk3 files in alphabetical order and the last one wins) and click **Generate**.
4. Copy the generated pk3 into the mod folder of your server (next to `nitmod_custom.1.0.4.pk3`) and restart the server. Players download it when they connect.

Use **Save my settings** and **Load settings** to keep your configuration and change it later.

## Notes

- The generated pk3 replaces `ui/main.menu` and `ui/ingame_main.menu`. After a new mod version, generate it again with the new editor.
- A link tab minimizes the game and opens the web address in the browser.
- Some console commands do not exist in every game engine; the tab only sends the command.
- To rebuild the editor after changing the menus in `pak/ui`: `python3 tools/menu-editor/make_editor.py /path/to/Anton-Regular.ttf`.
