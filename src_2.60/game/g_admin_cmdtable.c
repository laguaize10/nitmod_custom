/* Généré depuis g_shrubbot_cmds (@0x49adc0) de qagame.mp.x86_64.so : 78 commandes. */
#include "g_admin_types.h"

int G_shrubbot_about(void *ent, int skiparg);
int G_shrubbot_admintest(void *ent, int skiparg);
int G_shrubbot_ammopack(void *ent, int skiparg);
int G_shrubbot_ban(void *ent, int skiparg);
int G_shrubbot_banguid(void *ent, int skiparg);
int G_shrubbot_blind(void *ent, int skiparg);
int G_shrubbot_burn(void *ent, int skiparg);
int G_shrubbot_cancelvote(void *ent, int skiparg);
int G_shrubbot_delrecords(void *ent, int skiparg);
int G_shrubbot_disguise(void *ent, int skiparg);
int G_shrubbot_disorient(void *ent, int skiparg);
int G_shrubbot_finger(void *ent, int skiparg);
int G_shrubbot_fling(void *ent, int skiparg);
int G_shrubbot_freeze(void *ent, int skiparg);
int G_shrubbot_gibme(void *ent, int skiparg);
int G_shrubbot_give(void *ent, int skiparg);
int G_shrubbot_glow(void *ent, int skiparg);
int G_shrubbot_help(void *ent, int skiparg);
int G_shrubbot_kick(void *ent, int skiparg);
int G_shrubbot_levadd(void *ent, int skiparg);
int G_shrubbot_levdelete(void *ent, int skiparg);
int G_shrubbot_leveledit(void *ent, int skiparg);
int G_shrubbot_levinfo(void *ent, int skiparg);
int G_shrubbot_levlist(void *ent, int skiparg);
int G_shrubbot_listplayers(void *ent, int skiparg);
int G_shrubbot_lock(void *ent, int skiparg);
int G_shrubbot_lol(void *ent, int skiparg);
int G_shrubbot_medpack(void *ent, int skiparg);
int G_shrubbot_mute(void *ent, int skiparg);
int G_shrubbot_news(void *ent, int skiparg);
int G_shrubbot_nextmap(void *ent, int skiparg);
int G_shrubbot_orient(void *ent, int skiparg);
int G_shrubbot_pants(void *ent, int skiparg);
int G_shrubbot_panzerwar(void *ent, int skiparg);
int G_shrubbot_passvote(void *ent, int skiparg);
int G_shrubbot_pause(void *ent, int skiparg);
int G_shrubbot_pip(void *ent, int skiparg);
int G_shrubbot_poison(void *ent, int skiparg);
int G_shrubbot_pop(void *ent, int skiparg);
int G_shrubbot_putteam(void *ent, int skiparg);
int G_shrubbot_records(void *ent, int skiparg);
int G_shrubbot_rename(void *ent, int skiparg);
int G_shrubbot_reset(void *ent, int skiparg);
int G_shrubbot_resetmyxp(void *ent, int skiparg);
int G_shrubbot_resetxp(void *ent, int skiparg);
int G_shrubbot_revive(void *ent, int skiparg);
int G_shrubbot_seen(void *ent, int skiparg);
int G_shrubbot_setlevel(void *ent, int skiparg);
int G_shrubbot_showbans(void *ent, int skiparg);
int G_shrubbot_shuffle(void *ent, int skiparg);
int G_shrubbot_slap(void *ent, int skiparg);
int G_shrubbot_sniperwar(void *ent, int skiparg);
int G_shrubbot_spec(void *ent, int skiparg);
int G_shrubbot_spec999(void *ent, int skiparg);
int G_shrubbot_splat(void *ent, int skiparg);
int G_shrubbot_splata(void *ent, int skiparg);
int G_shrubbot_stats(void *ent, int skiparg);
int G_shrubbot_swap(void *ent, int skiparg);
int G_shrubbot_swap_restart(void *ent, int skiparg);
int G_shrubbot_time(void *ent, int skiparg);
int G_shrubbot_unban(void *ent, int skiparg);
int G_shrubbot_unblind(void *ent, int skiparg);
int G_shrubbot_unfreeze(void *ent, int skiparg);
int G_shrubbot_unlock(void *ent, int skiparg);
int G_shrubbot_unmute(void *ent, int skiparg);
int G_shrubbot_unpause(void *ent, int skiparg);
int G_shrubbot_uptime(void *ent, int skiparg);
int G_shrubbot_userdelete(void *ent, int skiparg);
int G_shrubbot_useredit(void *ent, int skiparg);
int G_shrubbot_userinfo(void *ent, int skiparg);
int G_shrubbot_userlist(void *ent, int skiparg);
int G_shrubbot_warn(void *ent, int skiparg);
int nitrox_CrazyGravityCmd(void *ent, int skiparg);
int nitrox_LoadDBFiles(void *ent, int skiparg);
int nitrox_SaveDB(void *ent, int skiparg);

shrubbotCmd_t g_shrubbot_cmds[] = {
    { "readconfig", 0, nitrox_LoadDBFiles,
      "Reloads levels and commands database files (levels.db and commands.db)",
      "" },
    { "time", 1, G_shrubbot_time,
      "displays server's local time",
      "" },
    { "setlevel", 2, G_shrubbot_setlevel,
      "sets the admin level of a player",
      "[name|slot#] [level]" },
    { "kick", 3, G_shrubbot_kick,
      "kick a player with an optional reason",
      "[name|slot#] (reason)" },
    { "ban", 4, G_shrubbot_ban,
      "ban a player by IP NGUID and MAC Address with an optional expiration time (seconds) and reason",
      "[name|slot#] (time) (reason)" },
    { "unban", 5, G_shrubbot_unban,
      "unbans a player specified ban number as seen in ^2!showbans",
      "[ban#]" },
    { "put", 6, G_shrubbot_putteam,
      "move a player to a specified team",
      "[name|slot#] [r|b|s]" },
    { "pause", 7, G_shrubbot_pause,
      "pauses the game for all players",
      "" },
    { "unpause", 8, G_shrubbot_unpause,
      "unpauses the game if it had been paused by ^2!pause",
      "" },
    { "listplayers", 9, G_shrubbot_listplayers,
      "display a list of connected players, their slot numbers as well as their admin levels",
      "" },
    { "records", 10, G_shrubbot_records,
      "display spree and frag records of the current map",
      "" },
    { "mute", 11, G_shrubbot_mute,
      "mutes a player",
      "[name|slot#]" },
    { "unmute", 12, G_shrubbot_unmute,
      "unmutes a muted player",
      "[name|slot#]" },
    { "showbans", 13, G_shrubbot_showbans,
      "display a (partial) list of active bans",
      "(start at ban#) ((banner) (banner's name)) ((find) (banned player)) ((reason) (reason for ban))" },
    { "help", 14, G_shrubbot_help,
      "display commands available to you or help on a specific command",
      "(command)" },
    { "gibme", 15, G_shrubbot_gibme,
      "Instagib yourself, funny alternative to /kill",
      "" },
    { "admintest", 16, G_shrubbot_admintest,
      "display your current admin level",
      "" },
    { "cancelvote", 17, G_shrubbot_cancelvote,
      "cancels the vote currently taking place",
      "" },
    { "passvote", 18, G_shrubbot_passvote,
      "passes the vote currently taking place",
      "" },
    { "spec999", 19, G_shrubbot_spec999,
      "moves 999 pingers to the spectator team",
      "" },
    { "shuffle", 20, G_shrubbot_shuffle,
      "shuffle the teams to try and even them",
      "" },
    { "rename", 21, G_shrubbot_rename,
      "renames a player",
      "[name|slot#] [new name]" },
    { "splat", 22, G_shrubbot_splat,
      "insantly gibs a player",
      "[name|slot#]" },
    { "splata", 23, G_shrubbot_splata,
      "insantly gibs every player",
      "" },
    { "slap", 24, G_shrubbot_slap,
      "give a player a specified amount of damage",
      "[name|slot#] (damage)" },
    { "burn", 25, G_shrubbot_burn,
      "burns a player taking some of his health",
      "[name|slot#]" },
    { "warn", 26, G_shrubbot_warn,
      "warns a player by displaying the reason",
      "[name|slot#] [reason]" },
    { "news", 27, G_shrubbot_news,
      "play the map's news reel or another map's news reel if specified",
      "(mapname)" },
    { "lock", 28, G_shrubbot_lock,
      "lock one or all of the teams from players joining",
      "[r|b|s|all]" },
    { "unlock", 29, G_shrubbot_unlock,
      "unlock one or all locked teams",
      "[r|b|s|all]" },
    { "nade", 30, G_shrubbot_lol,
      "makes a player drop a bunch of grenades or all players",
      "[name|slot#|-1] (grenades)" },
    { "pip", 31, G_shrubbot_pip,
      "show sparks around a player or all players",
      "[name|slot#|-1]" },
    { "pop", 32, G_shrubbot_pop,
      "pops the helmets of a player or all players",
      "[name|slot#|-1]" },
    { "restart", 33, G_shrubbot_reset,
      "restarts the current map",
      "" },
    { "reset", 34, G_shrubbot_reset,
      "resets the current match",
      "" },
    { "fling", 35, G_shrubbot_fling,
      "flings a player or all players (if none specified) in a random direction",
      "(name|slot#)" },
    { "throw", 36, G_shrubbot_fling,
      "throws a player or all players (if none specified) forward",
      "(name|slot#)" },
    { "launch", 37, G_shrubbot_fling,
      "launch a player or all players (if none specified) vertically",
      "(name|slot#)" },
    { "disorient", 38, G_shrubbot_disorient,
      "flips a player's view",
      "[name|slot#]" },
    { "orient", 39, G_shrubbot_orient,
      "unflips a disoriented player's view",
      "[name|slot#]" },
    { "resetxp", 40, G_shrubbot_resetxp,
      "reset a player's XP",
      "[name|slot#] (reason)" },
    { "resetmyxp", 41, G_shrubbot_resetmyxp,
      "resets your own XP",
      "" },
    { "nextmap", 42, G_shrubbot_nextmap,
      "loads the next map",
      "" },
    { "swap", 43, G_shrubbot_swap,
      "swap teams",
      "" },
    { "swap_restart", 44, G_shrubbot_swap_restart,
      "swap teams and restart the map",
      "" },
    { "revive", 45, G_shrubbot_revive,
      "revives player",
      "[name|slot#]" },
    { "panzerwar", 46, G_shrubbot_panzerwar,
      "enable/disable panzerwar",
      "(1|on|0|off)" },
    { "sniperwar", 47, G_shrubbot_sniperwar,
      "enable/disable sniperwar",
      "(1|on|0|off)" },
    { "disguise", 48, G_shrubbot_disguise,
      "gives a player a disguise of the specified class",
      "[name|slot#] (class letter/number)" },
    { "poison", 49, G_shrubbot_poison,
      "poisons a player",
      "[name|slot#]" },
    { "ammopack", 50, G_shrubbot_ammopack,
      "an ammo pack will spawn out of the player if they have enough chargebar",
      "[name|slot#]" },
    { "medpack", 51, G_shrubbot_medpack,
      "a health pack will spawn out of the player if they have enough chargebar",
      "[name|slot#]" },
    { "pants", 52, G_shrubbot_pants,
      "removes a player's pants!",
      "(name|slot#)" },
    { "give", 53, G_shrubbot_give,
      "gives a player something...",
      "[name|slot#] [item/thing]" },
    { "finger", 54, G_shrubbot_finger,
      "gives specific information about a player",
      "[name|slot#]" },
    { "uptime", 55, G_shrubbot_uptime,
      "displays server uptime",
      "" },
    { "glow", 56, G_shrubbot_glow,
      "makes player(s) glow",
      "[name|slot#|-1]" },
    { "freeze", 57, G_shrubbot_freeze,
      "freezes player(s) move",
      "[name|slot#|-1]" },
    { "unfreeze", 58, G_shrubbot_unfreeze,
      "makes player(s) moving again",
      "[name|slot#|-1]" },
    { "blind", 59, G_shrubbot_blind,
      "makes a player blind",
      "[name|slot#|-1]" },
    { "unblind", 60, G_shrubbot_unblind,
      "unblind a player",
      "[name|slot#|-1]" },
    { "about", 61, G_shrubbot_about,
      "Prints informations about the Server mod",
      "" },
    { "stats", 62, G_shrubbot_stats,
      "Displays stats for connected players (SMG only)",
      "" },
    { "levedit", 63, G_shrubbot_leveledit,
      "Allow to modify levels",
      "([level] [grant|revoke|name|gtext|gsound] [arguments]" },
    { "levinfo", 64, G_shrubbot_levinfo,
      "Displays informations of the specicied level",
      "[level]" },
    { "levlist", 65, G_shrubbot_levlist,
      "Displays a list of the levels",
      "" },
    { "spec", 66, G_shrubbot_spec,
      "Move to spectators and start following the specified player",
      "[name|slot#]" },
    { "banguid", 67, G_shrubbot_banguid,
      "Ban a player using his 8 last NGUID characters (UserID)",
      "[UserID]" },
    { "userlist", 68, G_shrubbot_userlist,
      "List users",
      "[name|level|ip|mac] [argument] (page)\n^xOR\nSyntax: !userlist [page]" },
    { "useredit", 69, G_shrubbot_useredit,
      "Edit an user",
      "[UserID] [grant|revoke|level|gtext|gsound] [arguments]" },
    { "userinfo", 70, G_shrubbot_userinfo,
      "Display user details",
      "[UserID]" },
    { "seen", 71, G_shrubbot_seen,
      "Display last time the user was on this server",
      "[UserID]" },
    { "delrecords", 72, G_shrubbot_delrecords,
      "Delete frag and spree records for a specified map, or clear all the records in database",
      "[map_name|DELETEALL]" },
    { "dbsave", 73, nitrox_SaveDB,
      "Saves the current 'in memory' database into the remote MySQL database",
      "" },
    { "userdelete", 74, G_shrubbot_userdelete,
      "Deletes user from database (XP and Admin level will be lost. If the user is banned, the ban will NOT be removed)",
      "[UserID]" },
    { "levdelete", 75, G_shrubbot_levdelete,
      "Deletes a level and migrates its users to level 0 OR to the 2nd level specified",
      "[level#] (MigrateUsersToLevel#)" },
    { "levadd", 76, G_shrubbot_levadd,
      "Adds a level",
      "[level#]" },
    { "crazygravity", 77, nitrox_CrazyGravityCmd,
      "Toggle Crazy Gravity",
      "[0|1]" },
    { "", -1, 0, 0, 0 }      /* terminateur */
};
