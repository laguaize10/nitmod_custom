#ifndef G_NITMOD_ADMIN_H
#define G_NITMOD_ADMIN_H
void G_NITMOD_AdminInit(void);
int G_NITMOD_LoadAdminLevels(void);
int G_NITMOD_LoadAdminCommands(void);
int G_NITMOD_LoadAdminVotes(void);
int G_NITMOD_CustomVoteCount(void);
const char *G_NITMOD_CustomVoteName(int index);
const char *G_NITMOD_CustomVoteMessage(int index);
const char *G_NITMOD_CustomVoteHelp(int index);
const char *G_NITMOD_CustomVoteExec(int index);
const char *G_NITMOD_CustomVotePassText(int index);
int G_NITMOD_CustomVoteAllowed(int index,int level);
void G_NITMOD_SetCustomVoteIndex(int index);
int G_NITMOD_GetCustomVoteIndex(void);
int G_NITMOD_AdminAllowed(int clientNum,const char *command);
int G_NITMOD_AdminCommand(int clientNum,const char *command);
int G_NITMOD_AdminPrivilege(int clientNum,const char *privilege);
int G_NITMOD_AdminLevelsReady(void);
void G_NITMOD_AdminGreeting(int clientNum);
const char *G_NITMOD_AdminLevelName(int clientNum);
int G_NITMOD_AdminLevel(int clientNum);
int G_NITMOD_ResolveTargets(const char *text,int *matches);
void G_NITMOD_MatchOnePlayerText(const int *matches,int count,char *out,int outSize);
#endif
