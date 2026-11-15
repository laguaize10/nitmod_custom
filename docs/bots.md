# Bots

Nitmod Custom uses [Omni-bot](https://github.com/jswigart/omni-bot) for its bots. Each server keeps its own `omni-bot.cfg`; the mod reads its values (difficulty, maximum number of bots, versus mode) and restores them on the next map after a bot command.

## Number of bots

| Command | Description |
| --- | --- |
| `!minbots` | Set the minimum number of bots on the server. |
| `!maxbots` | Set the maximum number of bots on the server. |

## Difficulty

| Command | Difficulty |
| --- | --- |
| `!botsveryeasy` | 2 |
| `!botseasy` | 3 |
| `!botsmed` | 4 |
| `!botshard` | 5 |
| `!botsultra` | 6 |

On the next map, the difficulty from `omni-bot.cfg` is back.

## Bots against humans

`!botwar` puts the bots against the humans. Teams: 1 = Allies, 2 = Axis. Example: `!botwar 1 2 3`. Use `!botwar -1` to disable the mode. On the next map, the versus setting of `omni-bot.cfg` is back.

## Country flags

The flag shown for bots on the scoreboard can be chosen for each team. Human players are not affected.

| Command | Description |
| --- | --- |
| `!axisflags` | Set the country flag of Axis bots. Without argument, lists the countries. |
| `!alliesflags` | Set the country flag of Allied bots. Without argument, lists the countries. |
| `!axisflagsoff` | Axis bots use their original flag again. |
| `!alliesflagsoff` | Allied bots use their original flag again. |

| Cvar | Description |
| --- | --- |
| `g_botFlagAxis` | Flag of Axis bots, 0 to 250. -1 = original flag. |
| `g_botFlagAllies` | Flag of Allied bots, 0 to 250. -1 = original flag. |

See [commands.md](commands.md) for all administrator commands and [cvars.md](cvars.md) for the cvars.
