# Administrator commands

Commands added or changed by Nitmod Custom. They are listed in `!help`, grouped by category and colored. Usage: `!command [arguments]` in chat, or `command` from the server console.

## Maps

| Command | Description |
| --- | --- |
| `!maplist` | List the maps (`.bsp` files) found in the `etmain` folder, shown without `.bsp`. Use these names with `!map`. |
| `!map <mapname>` | Start the chosen map. Use the name shown by `!maplist`, without `.bsp`. |

## Bots

| Command | Description |
| --- | --- |
| `!maxbots` | Set the maximum number of bots on the server. |
| `!minbots` | Set the minimum number of bots on the server. |
| `!botwar` | Bots against humans: 1 = Allies, 2 = Axis (example: `!botwar 1 2 3`). `!botwar -1` disables the mode. |
| `!botsveryeasy` | Set bot difficulty to 2. |
| `!botseasy` | Set bot difficulty to 3. |
| `!botsmed` | Set bot difficulty to 4. |
| `!botshard` | Set bot difficulty to 5. |
| `!botsultra` | Set bot difficulty to 6. |

The difficulty commands change the strength of the bots during the game. When the map changes, the bots return to the settings configured in Omni-bot.

`!maxbots` and `!minbots` are built in and appear in `!help`. Before, they had to be declared by hand in `commands.db`.

## Bot country flags

| Command | Description |
| --- | --- |
| `!axisflags` | Set the country flag shown for Axis bots (no argument = list of countries). |
| `!alliesflags` | Set the country flag shown for Allies bots (no argument = list of countries). |
| `!axisflagsoff` | Axis bots use their original flag again. |
| `!alliesflagsoff` | Allies bots use their original flag again. |

## Panzer war

| Command | Description |
| --- | --- |
| `!panzerwar 1` | From the next game, the bots switch to the soldier class. Human players keep the equipment of their class. |
| `!panzerwar 2` | Everyone gets the panzerfaust immediately, on the current map. |
| `!panzerwar 3` | Everyone returns to their class immediately and gets their normal weapons back. |

When the map ends and the next map starts, bots and players get their normal weapons back.

## Anti-cheat

| Command | Description |
| --- | --- |
| `!ss` | Take a screenshot of a player (CCxAC). |
