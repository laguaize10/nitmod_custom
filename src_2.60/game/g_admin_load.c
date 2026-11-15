/* Reconstruit depuis nitrox_LoadDBFiles (@0021cbb0), nitmod 2.3.5 x86_64.
   ent  : joueur à qui afficher le résumé (NULL au démarrage)
   mode : -1 = écrire dans le log serveur, sinon envoyer à ent */

extern int   adminSystemEnabled;      /* DAT_030882f0 */
extern void *Levels[];                /* tableau de pointeurs terminé par NULL */

#define DEFAULT_LEVEL0_FLAGS \
    "help listplayers admintest time records gibme about stats spec"

int nitrox_LoadDBFiles(void *ent, int mode)
{
    int nLevels, nCmds, i;
    char *level;

    if (!adminSystemEnabled) return 0;

    nLevels = nitrox_LoadDBFile_levels();

    if (!nitrox_LevelExists(0) || nLevels == 0) {
        G_LogPrintf("! [Admin::LoadLevels] WARNING! Level '0' not found. Automaticly generating...\n");

        /* première case libre (aucune vérification de limite dans l'original) */
        for (i = 0; Levels[i]; i++) ;

        level = (char *)AllocLevel();
        *(int *)level = 0;                                  /* numéro du niveau */
        Q_strncpyz(level + 0x28, DEFAULT_LEVEL0_FLAGS, 0x400);
        Levels[i] = level;
        nitrox_SetLevelPermissions(level);
        nitrox_SetLevelCommandPermissions(level);
        nitrox_SaveDBFile_levels();
    }

    nCmds = nitrox_LoadDBFile_commands();

    if (adminSystemEnabled) {
        const char *sl = (nLevels < 2) ? "" : "s";
        const char *sc = (nCmds   > 1) ? "s" : "";

        if (mode == -1)
            G_LogPrintf("| [Admin::LoadCommands] Loaded %d level%s, %d command%s\n",
                        nLevels, sl, nCmds, sc);
        else
            G_shrubbot_print(ent, va("^xreadconfig: ^9Loaded ^g%d ^9level%s, ^g%d ^9command%s\n",
                                     nLevels, sl, nCmds, sc));

        if (adminSystemEnabled) {
            G_customVoteLoad();
            return 1;
        }
    }
    G_shrubbot_cleanup();
    return 0;
}
