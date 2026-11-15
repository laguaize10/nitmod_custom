#include "g_local.h"
#include "g_nitmod_admin.h"
#include "g_nitmod_shoutcaster.h"

static int Enabled(char *password, int size) {
    trap_Cvar_VariableStringBuffer("shoutcastPassword",password,size);
    return *password && strcmp(password,"none");
}
/* The reference build embeds the whole server command in the literal. */
static void Reply(int client,const char *command) {
    if(client<0) G_Printf("%s",command);
    else trap_SendServerCommand(client,command);
}
static void SetStatus(int n,int enabled,int announce) {
    gentity_t *ent=&g_entities[n];
    if(enabled) {
        if(ent->client->sess.sessionTeam!=TEAM_SPECTATOR)
            SetTeam(ent,"spectator",qtrue,-1,-1,qfalse);
        ent->client->sess.shoutcaster=1;
        ent->client->sess.spec_invite=TEAM_AXIS|TEAM_ALLIES;
    } else {
        ent->client->sess.shoutcaster=0;
        if(!ent->client->sess.referee) ent->client->sess.spec_invite=0;
    }
    if(announce) trap_SendServerCommand(-1,enabled ?
        va("cp \"%s\n^3has become a shoutcaster\n\"",ent->client->pers.netname) :
        va("cp \"%s\n^3has been stripped of his shoutcaster status\n\"",ent->client->pers.netname));
    ClientUserinfoChanged(n);
}
int G_NITMOD_ShoutcasterCommand(int client,const char *command) {
    int login=!Q_stricmp(command,"sclogin"),logout=!Q_stricmp(command,"sclogout");
    int make=!Q_stricmp(command,"makeshoutcaster"),remove=!Q_stricmp(command,"removeshoutcaster");
    char password[MAX_CVAR_VALUE_STRING],argument[MAX_TOKEN_CHARS]; int target,count,matches[MAX_CLIENTS];
    if(client>=0) {
        if(!login && !logout) return 0; /* Grant/removal commands are server-console only. */
        if(client>=level.maxclients || !g_entities[client].client) return 1;
        if(logout) {
            if(!g_entities[client].client->sess.shoutcaster) Reply(client,"print \"^1You are not a Shoutcaster.\n\"");
            else SetStatus(client,0,0);
            return 1;
        }
        if(g_entities[client].client->sess.shoutcaster) { Reply(client,"print \"^1You are already shoutcaster.\n\""); return 1; }
        if(!Enabled(password,sizeof(password))) { Reply(client,"print \"^1Shoutcaster status is disabled on this server.\n\""); return 1; }
        if(trap_Argc()<2) { Reply(client,"print \"^xusage: ^gsclogin [password]\n\""); return 1; }
        trap_Argv(1,argument,sizeof(argument));
        if(strcmp(argument,password)) Reply(client,"print \"^1Shoutcaster error: ^9Invalid Password.\n\"");
        else SetStatus(client,1,1);
        return 1;
    }
    if(!make && !remove) return 0;
    if(!Enabled(password,sizeof(password))) { G_Printf("^1Shoutcaster status is disabled on this server.\n"); return 1; }
    if(trap_Argc()<2) {
        G_Printf(make ? "^9usage: ^gmakeshoutcaster ^7[name|slot#]^7\n" : "^9usage: ^gremoveshoutcaster ^7[name|slot#]^7\n");
        return 1;
    }
    trap_Argv(1,argument,sizeof(argument));
    count=G_NITMOD_ResolveTargets(argument,matches);
    if(count!=1) {
        char error[1024];
        G_NITMOD_MatchOnePlayerText(matches,count,error,sizeof(error));
        G_Printf(make ? "^1makeshoutcaster %s\n" : "^1removeshoutcaster %s\n",error);
        return 1;
    }
    target=matches[0];
    if(target<0 || target>=MAX_CLIENTS || !g_entities[target].client) return 1;
    if(!!g_entities[target].client->sess.shoutcaster==make) {
        G_Printf(make ? "%s ^1is already a shoutcaster.\n" : "%s ^1is not a shoutcaster.\n",
            g_entities[target].client->pers.netname);
    } else SetStatus(target,make,1);
    return 1;
}
