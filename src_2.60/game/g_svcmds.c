#include "g_nitmod_lua.h"
#include "g_nitmod_accounts.h"



// this file holds commands that can be executed by the server console, but not remote clients

#include "g_local.h"
#include "ccxac/ccxac_gserver.h"
#include "g_nitmod_restrictions.h"
#include "g_nitmod_omnibot.h"
#include "g_nitmod_etbot_lifecycle.h"
#include "g_nitmod_legacy_cvars.h"
#include "g_nitmod_matchconfig.h"
#include "g_nitmod_server_cvars.h"
#include <limits.h>


/*
==============================================================================

PACKET FILTERING
 

You can add or remove addresses from the filter list with:

addip <ip>
removeip <ip>

The ip address is specified in dot format, and you can use '*' to match any value
so you can specify an entire class C network with "addip 192.246.40.*"

Removeip will only remove an address specified exactly the same way.  You cannot addip a subnet, then removeip a single host.

listip
Prints the current list of filters.

g_filterban <0 or 1>

If 1 (the default), then ip addresses matching the current list will be prohibited from entering the game.  This is the default setting.

If 0, then only addresses matching the list will be allowed.  This lets you easily set up a private game, or a game that only allows players from your local network.

TTimo NOTE: GUID functions are copied over from the model of IP banning,
used to enforce max lives independently from server reconnect and team changes (Xian)

TTimo NOTE: for persistence, bans are stored in g_banIPs cvar MAX_CVAR_VALUE_STRING
The size of the cvar string buffer is limiting the banning to around 20 masks
this could be improved by putting some g_banIPs2 g_banIps3 etc. maybe
still, you should rely on PB for banning instead

==============================================================================
*/

typedef struct ipGUID_s
{
	char		compare[33];
} ipGUID_t;

#define	MAX_IPFILTERS	1024

#define	MAX_XPSTORAGEITEMS	MAX_CLIENTS
typedef struct ipXPStorageList_s {
	ipXPStorage_t	ipFilters[MAX_XPSTORAGEITEMS];
} ipXPStorageList_t;

typedef struct ipFilterList_s {
	ipFilter_t	ipFilters[MAX_IPFILTERS];
	int			numIPFilters;
	char		cvarIPList[32];
} ipFilterList_t;

static ipFilterList_t		ipFilters;
static ipFilterList_t		ipMaxLivesFilters;
#ifdef USEXPSTORAGE
static ipXPStorageList_t	ipXPStorage;
#endif

/* Original Nitmod XPSave contract recovered from nitrox_XPSave_LoadXP:
 * bit 1 enables persistence and bit 4 makes entries permanent.  The old ET
 * reconnect cache used an unrelated hard-coded five minute lifetime. */
static qboolean G_XPBackupEnabled( void ) {
	return ( g_XPSave.integer & 1 ) != 0;
}

static int G_XPBackupMaxAge( void ) {
	if( g_XPSave.integer & 4 ) {
		return INT_MAX;
	}
	if( g_XPSaveMaxAge.integer <= 0 ) {
		return 0;
	}
	if( g_XPSaveMaxAge.integer > INT_MAX / 1000 ) {
		return INT_MAX;
	}
	return g_XPSaveMaxAge.integer * 1000;
}

static qboolean G_XPBackupExpired( const ipXPStorage_t *storage ) {
	int maxAge;

	if( !storage->timeadded ) {
		return qtrue;
	}
	maxAge = G_XPBackupMaxAge();
	return maxAge != INT_MAX && level.time - storage->timeadded > maxAge;
}

static ipGUID_t		guidMaxLivesFilters[MAX_IPFILTERS];
static int			numMaxLivesFilters = 0;

/*
=================
StringToFilter
=================
*/
qboolean StringToFilter( const char *s, ipFilter_t *f )
{
	char	num[128];
	int		i, j;
	byte	b[4];
	byte	m[4];
	
	for (i=0 ; i<4 ; i++)
	{
		b[i] = 0;
		m[i] = 0;
	}
	
	for (i=0 ; i<4 ; i++)
	{
		if (*s < '0' || *s > '9')
		{
			if (*s == '*') // 'match any'
			{
				// b[i] and m[i] to 0
				s++;
				if (!*s)
					break;
				s++;
				continue;
			}
			G_Printf( "Bad filter address: %s\n", s );
			return qfalse;
		}
		
		j = 0;
		while (*s >= '0' && *s <= '9')
		{
			num[j++] = *s++;
		}
		num[j] = 0;
		b[i] = atoi(num);
		m[i] = 255;

		if (!*s)
			break;
		s++;
	}
	
	f->mask = *(unsigned *)m;
	f->compare = *(unsigned *)b;
	
	return qtrue;
}

/*
=================
UpdateIPBans
=================
*/
static void UpdateIPBans( ipFilterList_t *ipFilterList )
{
	byte	b[4];
	byte	m[4];
	int		i,j;
	char	iplist_final[MAX_CVAR_VALUE_STRING];
	char	ip[64];

	*iplist_final = 0;
	for (i = 0 ; i < ipFilterList->numIPFilters ; i++)
	{
		if( ipFilterList->ipFilters[i].compare == 0xffffffff )
			continue;

		*(unsigned *)b = ipFilterList->ipFilters[i].compare;
		*(unsigned *)m = ipFilterList->ipFilters[i].mask;
		*ip = 0;
		for( j = 0; j < 4 ; j++ ) {
			if( m[j] != 255 )
				Q_strcat(ip, sizeof(ip), "*");
			else
				Q_strcat(ip, sizeof(ip), va("%i", b[j]));
			Q_strcat(ip, sizeof(ip), (j<3) ? "." : " ");
		}		
		if( strlen(iplist_final)+strlen(ip) < MAX_CVAR_VALUE_STRING )
		{
			Q_strcat( iplist_final, sizeof(iplist_final), ip);
		}
		else
		{
			Com_Printf( "%s overflowed at MAX_CVAR_VALUE_STRING\n", ipFilterList->cvarIPList );
			break;
		}
	}

	trap_Cvar_Set( ipFilterList->cvarIPList, iplist_final );
}

void PrintMaxLivesGUID ()
{
	int		i;

	for (i = 0 ; i < numMaxLivesFilters ; i++)
	{
		G_LogPrintf( "%i. %s\n", i, guidMaxLivesFilters[i].compare );
	}
	G_LogPrintf ( "--- End of list\n");
}

/*
=================
G_FindIpData
=================
*/

ipXPStorage_t* G_FindIpData( ipXPStorageList_t *ipXPStorageList, char *from ) {
	int		i;
	unsigned	in;
	byte m[4];
	char *p;

	i = 0;
	p = from;
	while (*p && i < 4) {
		m[i] = 0;
		while (*p >= '0' && *p <= '9') {
			m[i] = m[i]*10 + (*p - '0');
			p++;
		}
		if (!*p || *p == ':')
			break;
		i++, p++;
	}
	
	/* Do not type-pun a byte array: its alignment is not guaranteed on WASM. */
	memcpy( &in, m, sizeof( in ) );

	for( i = 0; i < MAX_XPSTORAGEITEMS; i++ ) {
		if( G_XPBackupExpired( &ipXPStorageList->ipFilters[ i ] ) ) {
			continue;
		}

		if( (in & ipXPStorageList->ipFilters[ i ].filter.mask) == ipXPStorageList->ipFilters[ i ].filter.compare) {
			return &ipXPStorageList->ipFilters[ i ];
		}
	}

	return NULL;
}

/*
=================
G_FilterPacket
=================
*/
qboolean G_FilterPacket( ipFilterList_t *ipFilterList, char *from )
{
	int		i;
	unsigned	in;
	byte m[4];
	char *p;

	i = 0;
	p = from;
	while (*p && i < 4) {
		m[i] = 0;
		while (*p >= '0' && *p <= '9') {
			m[i] = m[i]*10 + (*p - '0');
			p++;
		}
		if (!*p || *p == ':')
			break;
		i++, p++;
	}
	
	in = *(unsigned *)m;

	for( i = 0; i < ipFilterList->numIPFilters; i++ )
		if( (in & ipFilterList->ipFilters[i].mask) == ipFilterList->ipFilters[i].compare)
 			return g_filterBan.integer != 0;

	return g_filterBan.integer == 0;
}

qboolean G_FilterIPBanPacket( char *from )
{
	return( G_FilterPacket( &ipFilters, from ) );
}

qboolean G_FilterMaxLivesIPPacket( char *from )
{
	return( G_FilterPacket( &ipMaxLivesFilters, from ) );
}

#ifdef USEXPSTORAGE
ipXPStorage_t* G_FindXPBackup( char *from ) {
	ipXPStorage_t* storage;

	if( !G_XPBackupEnabled() ) {
		return NULL;
	}
	storage = G_FindIpData( &ipXPStorage, from );

	if( storage ) {
		storage->timeadded = 0;
	}

	return storage;
}
#endif // USEXPSTORAGE

/*
 Check to see if the user is trying to sneak back in with g_enforcemaxlives enabled
*/
qboolean G_FilterMaxLivesPacket( char *from )
{
	int		i;

	for( i = 0; i < numMaxLivesFilters; i++ )
	{
		if ( !Q_stricmp( guidMaxLivesFilters[i].compare, from ) )
			return 1;
	}
	return 0;
}

#ifdef USEXPSTORAGE
void G_StoreXPBackup( void ) {
	int i;
	char s[MAX_STRING_CHARS];

	for( i = 0; i < MAX_XPSTORAGEITEMS; i++ ) {
		if( !G_XPBackupEnabled() || G_XPBackupExpired( &ipXPStorage.ipFilters[ i ] ) ) {
			trap_Cvar_Set( va( "xpbackup%i", i ), "" );
			continue;
		}

		Com_sprintf( s, sizeof( s ), "%u %u %f %f %f %f %f %f %f",
			ipXPStorage.ipFilters[ i ].filter.compare,
			ipXPStorage.ipFilters[ i ].filter.mask,
			ipXPStorage.ipFilters[ i ].skills[ 0 ],
			ipXPStorage.ipFilters[ i ].skills[ 1 ],
			ipXPStorage.ipFilters[ i ].skills[ 2 ],
			ipXPStorage.ipFilters[ i ].skills[ 3 ],
			ipXPStorage.ipFilters[ i ].skills[ 4 ],
			ipXPStorage.ipFilters[ i ].skills[ 5 ],
			ipXPStorage.ipFilters[ i ].skills[ 6 ] );

		trap_Cvar_Set( va( "xpbackup%i", i ), s );
	}
}

void G_ReadXPBackup( void ) {
	int i;
	char s[MAX_STRING_CHARS];

	if( !G_XPBackupEnabled() ) {
		return;
	}

	for( i = 0; i < MAX_XPSTORAGEITEMS; i++ ) {
		trap_Cvar_VariableStringBuffer( va( "xpbackup%i", i ), s, sizeof( s ) );

		if( !*s ) {
			continue;
		}

		sscanf( s, "%u %u %f %f %f %f %f %f %f",
			&ipXPStorage.ipFilters[ i ].filter.compare,
			&ipXPStorage.ipFilters[ i ].filter.mask,
			&ipXPStorage.ipFilters[ i ].skills[ 0 ],
			&ipXPStorage.ipFilters[ i ].skills[ 1 ],
			&ipXPStorage.ipFilters[ i ].skills[ 2 ],
			&ipXPStorage.ipFilters[ i ].skills[ 3 ],
			&ipXPStorage.ipFilters[ i ].skills[ 4 ],
			&ipXPStorage.ipFilters[ i ].skills[ 5 ],
			&ipXPStorage.ipFilters[ i ].skills[ 6 ] );

		ipXPStorage.ipFilters[ i ].timeadded = level.time;
	}
}

void G_ClearXPBackup( void ) {
	int i;

	for( i = 0; i < MAX_XPSTORAGEITEMS; i++ ) {
		ipXPStorage.ipFilters[ i ].timeadded = 0;
	}
}

void G_AddXPBackup( gentity_t* ent ) {
	int i;
	int best = -1;
	int besttime;
	const char* str;
	char userinfo[MAX_INFO_STRING];

	if( !G_XPBackupEnabled() || !ent || !ent->client ) {
		return;
	}

	trap_GetUserinfo( ent - g_entities, userinfo, sizeof( userinfo ) );
	str = Info_ValueForKey( userinfo, "ip" );

	for( i = 0; i < MAX_XPSTORAGEITEMS; i++ ) {
		if( !ipXPStorage.ipFilters[ i ].timeadded ) {
			best = i;
			break;
		}

		if( best == -1 || ipXPStorage.ipFilters[ i ].timeadded < besttime ) {
			besttime = ipXPStorage.ipFilters[ i ].timeadded;
			best = i;
			continue;
		}
	}

	ipXPStorage.ipFilters[ best ].timeadded = level.time;
	if( !StringToFilter( str, &ipXPStorage.ipFilters[ best ].filter ) ) {
		ipXPStorage.ipFilters[ best ].filter.compare = 0xffffffffu;
	}

	for( i = 0; i < SK_NUM_SKILLS; i++ ) {
		ipXPStorage.ipFilters[ best ].skills[ i ] = ent->client->sess.skillpoints[ i ];
	}
}
#endif // USEXPSTORAGE


/*
=================
AddIP
=================
*/
void AddIP( ipFilterList_t *ipFilterList, const char *str )
{
	int		i;

	for( i = 0; i < ipFilterList->numIPFilters; i++ ) {
		if(  ipFilterList->ipFilters[i].compare == 0xffffffff )
			break;		// free spot
	}

	if( i == ipFilterList->numIPFilters ) {
		if( ipFilterList->numIPFilters == MAX_IPFILTERS ) {
			G_Printf( "IP filter list is full\n" );
			return;
		}
		ipFilterList->numIPFilters++;
	}
	
	if( !StringToFilter( str, &ipFilterList->ipFilters[i] ) )
		ipFilterList->ipFilters[i].compare = 0xffffffffu;

	UpdateIPBans( ipFilterList );
}

void AddIPBan( const char *str )
{
	AddIP( &ipFilters, str );
}

void AddMaxLivesBan( const char *str )
{
	AddIP( &ipMaxLivesFilters, str );
}

/*
=================
AddMaxLivesGUID
Xian - with g_enforcemaxlives enabled, this adds a client GUID to a list
that prevents them from quitting and reconnecting
=================
*/
void AddMaxLivesGUID( char *str )
{
	if( numMaxLivesFilters == MAX_IPFILTERS ) {
		G_Printf( "MaxLives GUID filter list is full\n" );
		return;
	}
	Q_strncpyz( guidMaxLivesFilters[numMaxLivesFilters].compare, str, 33 );
	numMaxLivesFilters++;
}

/*
=================
G_ProcessIPBans
=================
*/
void G_ProcessIPBans(void) 
{
	char *s, *t;
	char str[MAX_CVAR_VALUE_STRING];

	ipFilters.numIPFilters = 0;
	Q_strncpyz( ipFilters.cvarIPList, "g_banIPs", sizeof(ipFilters.cvarIPList) );

	Q_strncpyz( str, g_banIPs.string, sizeof(str) );

	for( t = s = g_banIPs.string; *t; /* */ ) {
		s = strchr(s, ' ');
		if( !s )
			break;
		while( *s == ' ' )
			*s++ = 0;
		if( *t )
			AddIP( &ipFilters, t );
		t = s;
	}
}

/*
=================
Svcmd_AddIP_f
=================
*/
void Svcmd_AddIP_f (void)
{
	char		str[MAX_TOKEN_CHARS];

	if ( trap_Argc() < 2 ) {
		G_Printf( "Usage:  addip <ip-mask>\n" );
		return;
	}

	trap_Argv( 1, str, sizeof( str ) );

	AddIP( &ipFilters, str );

}

/*
=================
Svcmd_RemoveIP_f
=================
*/
void Svcmd_RemoveIP_f (void)
{
	ipFilter_t	f;
	int			i;
	char		str[MAX_TOKEN_CHARS];

	if ( trap_Argc() < 2 ) {
		G_Printf("Usage:  removeip <ip-mask>\n");
		return;
	}

	trap_Argv( 1, str, sizeof( str ) );

	if( !StringToFilter( str, &f ) )
		return;

	for (i=0 ; i< ipFilters.numIPFilters ; i++) {
		if( ipFilters.ipFilters[i].mask == f.mask	&&
			ipFilters.ipFilters[i].compare == f.compare ) {
			ipFilters.ipFilters[i].compare = 0xffffffffu;
			G_Printf( "Removed.\n" );

			UpdateIPBans( &ipFilters );
			return;
		}
	}

	G_Printf( "Didn't find %s.\n", str );
}

/*
 Xian - Clears out the entire list maxlives enforcement banlist
*/
void ClearMaxLivesBans ()
{
	int i;
	
	for( i = 0; i < numMaxLivesFilters; i++ ) {
		guidMaxLivesFilters[i].compare[0] = '\0';
	}
	numMaxLivesFilters = 0;

	ipMaxLivesFilters.numIPFilters = 0;
	Q_strncpyz( ipMaxLivesFilters.cvarIPList, "g_maxlivesbanIPs", sizeof(ipMaxLivesFilters.cvarIPList) );
}

/*
===================
Svcmd_EntityList_f
===================
*/
void	Svcmd_EntityList_f (void) {
	int			e;
	gentity_t		*check;

	check = g_entities+1;
	for (e = 1; e < level.num_entities ; e++, check++) {
		if ( !check->inuse ) {
			continue;
		}
		G_Printf("%3i:", e);
		switch ( check->s.eType ) {
		case ET_GENERAL:
			G_Printf("ET_GENERAL          ");
			break;
		case ET_PLAYER:
			G_Printf("ET_PLAYER           ");
			break;
		case ET_ITEM:
			G_Printf("ET_ITEM             ");
			break;
		case ET_MISSILE:
			G_Printf("ET_MISSILE          ");
			break;
		case ET_MOVER:
			G_Printf("ET_MOVER            ");
			break;
		case ET_BEAM:
			G_Printf("ET_BEAM             ");
			break;
		case ET_PORTAL:
			G_Printf("ET_PORTAL           ");
			break;
		case ET_SPEAKER:
			G_Printf("ET_SPEAKER          ");
			break;
		case ET_PUSH_TRIGGER:
			G_Printf("ET_PUSH_TRIGGER     ");
			break;
		case ET_CONCUSSIVE_TRIGGER:
			G_Printf("ET_CONCUSSIVE_TRIGGR");
			break;
		case ET_TELEPORT_TRIGGER:
			G_Printf("ET_TELEPORT_TRIGGER ");
			break;
		case ET_INVISIBLE:
			G_Printf("ET_INVISIBLE        ");
			break;
		case ET_EXPLOSIVE:
			G_Printf("ET_EXPLOSIVE        ");
			break;
		case ET_EF_SPOTLIGHT:
			G_Printf("ET_EF_SPOTLIGHT     ");
			break;
		case ET_ALARMBOX:
			G_Printf("ET_ALARMBOX          ");
			break;
		default:
			G_Printf("%3i                 ", check->s.eType);
			break;
		}

		if ( check->classname ) {
			G_Printf("%s", check->classname);
		}
		G_Printf("\n");
	}
}

// fretn, note: if a player is called '3' and there are only 2 players
// on the server (clientnum 0 and 1)
// this function will say 'client 3 is not connected'
// solution: first check for usernames, if none is found, check for slotnumbers
gclient_t	*ClientForString( const char *s ) {
	gclient_t	*cl;
	int			i;
	int			idnum;

	// check for a name match
	for ( i=0 ; i < level.maxclients ; i++ ) {
		cl = &level.clients[i];
		if ( cl->pers.connected == CON_DISCONNECTED ) {
			continue;
		}
		if ( !Q_stricmp( cl->pers.netname, s ) ) {
			return cl;
		}
	}

	// numeric values are just slot numbers
	if ( s[0] >= '0' && s[0] <= '9' ) {
		idnum = atoi( s );
		if ( idnum < 0 || idnum >= level.maxclients ) {
			Com_Printf( "Bad client slot: %i\n", idnum );
			return NULL;
		}

		cl = &level.clients[idnum];
		if ( cl->pers.connected == CON_DISCONNECTED ) {
			G_Printf( "Client %i is not connected\n", idnum );
			return NULL;
		}
		return cl;
	}

	G_Printf( "User %s is not on the server\n", s );

	return NULL;
}

// fretn

static qboolean G_Is_SV_Running( void ) {

	char		cvar[MAX_TOKEN_CHARS];

	trap_Cvar_VariableStringBuffer( "sv_running", cvar, sizeof( cvar ) );
	return (qboolean)atoi( cvar );
}

/*
==================
G_GetPlayerByNum
==================
*/
gclient_t	*G_GetPlayerByNum( int clientNum ) {
	gclient_t	*cl;

	
	// make sure server is running
	if ( !G_Is_SV_Running() ) {
		return NULL;
	}

	if ( trap_Argc() < 2 ) {
		G_Printf( "No player specified.\n" );
		return NULL;
	}

	if ( clientNum < 0 || clientNum >= level.maxclients ) {
		Com_Printf( "Bad client slot: %i\n", clientNum );
		return NULL;
	}

	cl = &level.clients[clientNum];
	if ( cl->pers.connected == CON_DISCONNECTED ) {
		G_Printf( "Client %i is not connected\n", clientNum );
		return NULL;
	}

	if (cl)
		return cl;

	
	G_Printf( "User %d is not on the server\n", clientNum );

	return NULL;
}

/*
==================
G_GetPlayerByName
==================
*/
gclient_t *G_GetPlayerByName( char *name ) {

	int			i;
	gclient_t	*cl;
	char		cleanName[64];

	// make sure server is running
	if ( !G_Is_SV_Running() ) {
		return NULL;
	}

	if ( trap_Argc() < 2 ) {
		G_Printf( "No player specified.\n" );
		return NULL;
	}

	for (i = 0; i < level.numConnectedClients; i++) {
		
		cl = &level.clients[i];
		
		if (!Q_stricmp(cl->pers.netname, name)) {
			return cl;
		}

		Q_strncpyz( cleanName, cl->pers.netname, sizeof(cleanName) );
		Q_CleanStr( cleanName );
		if ( !Q_stricmp( cleanName, name ) ) {
			return cl;
		}
	}

	G_Printf( "Player %s is not on the server\n", name );

	return NULL;
}

// -fretn

/*
===================
Svcmd_ForceTeam_f

forceteam <player> <team>
===================
*/

void Svcmd_ForceTeam_f( void ) {
	gclient_t	*cl;
	char		str[MAX_TOKEN_CHARS];

	// find the player
	trap_Argv( 1, str, sizeof( str ) );
	cl = ClientForString( str );
	if ( !cl ) {
		return;
	}

	// set the team
	trap_Argv( 2, str, sizeof( str ) );
	SetTeam( &g_entities[cl - level.clients], str, qfalse, cl->sess.playerWeapon, cl->sess.playerWeapon2, qtrue );
}

/*
============
Svcmd_StartMatch_f

NERVE - SMF - starts match if in tournament mode
============
*/
void Svcmd_StartMatch_f(void)
{
/*	if ( !g_noTeamSwitching.integer ) {
		trap_SendServerCommand( -1, va("print \"g_noTeamSwitching not activated.\n\""));
		return;
	}
*/

	G_refAllReady_cmd(NULL);

/*
	if ( level.numPlayingClients <= 1 ) {
		trap_SendServerCommand( -1, va("print \"Not enough playing clients to start match.\n\""));
		return;
	}

	if ( g_gamestate.integer == GS_PLAYING ) {
		trap_SendServerCommand( -1, va("print \"Match is already in progress.\n\""));
		return;
	}

	if ( g_gamestate.integer == GS_WARMUP ) {
		trap_SendConsoleCommand( EXEC_APPEND, va( "map_restart 0 %i\n", GS_PLAYING ) );
	}
*/
}

/*
==================
Svcmd_ResetMatch_f

OSP - multiuse now for both map restarts and total match resets
==================
*/
void Svcmd_ResetMatch_f(qboolean fDoReset, qboolean fDoRestart)
{
	int i;

	for(i=0; i<level.numConnectedClients; i++) {
		g_entities[level.sortedClients[i]].client->pers.ready = 0;
	}

	if(fDoReset) {
		G_resetRoundState();
		G_resetModeState();
	}

	if(fDoRestart) {
		trap_SendConsoleCommand(EXEC_APPEND, va("map_restart 0 %i\n",
			(g_gamestate.integer == GS_PLAYING || g_gamestate.integer == GS_INTERMISSION) ? GS_WARMUP : GS_RESET));
	}
	trap_Cvar_Set("g_reset", "1");
}

/*
============
Svcmd_SwapTeams_f

NERVE - SMF - swaps all clients to opposite team
============
*/
void Svcmd_SwapTeams_f(void)
{
	G_resetRoundState();

	if ( (g_gamestate.integer == GS_INITIALIZE) ||
		 (g_gamestate.integer == GS_WARMUP) ||
		 (g_gamestate.integer == GS_RESET) ) {
		G_swapTeams();
		return;
	}

	G_resetModeState();

	trap_Cvar_Set( "g_swapteams", "1" );
	Svcmd_ResetMatch_f(qfalse, qtrue);
}


/*
====================
Svcmd_ShuffleTeams_f

OSP - randomly places players on teams
====================
*/
void Svcmd_ShuffleTeams_f(void)
{
	G_resetRoundState();
	G_shuffleTeams();

	if((g_gamestate.integer == GS_INITIALIZE) ||
	  (g_gamestate.integer == GS_WARMUP) ||
	  (g_gamestate.integer == GS_RESET)) {
		return;
	}

	G_resetModeState();
	Svcmd_ResetMatch_f(qfalse, qtrue);
}

void Svcmd_Campaign_f(void) {
	char	str[MAX_TOKEN_CHARS];
	int		i;
	g_campaignInfo_t *campaign = NULL;

	// find the campaign
	trap_Argv( 1, str, sizeof( str ) );
	
	for( i = 0; i < level.campaignCount; i++ ) {
		campaign = &g_campaigns[i];

		if( !Q_stricmp( campaign->shortname, str ) ) {
			break;
		}
	}

	if( i == level.campaignCount || !(campaign->typeBits & (1 << GT_WOLF) ) ) {
		G_Printf( "Can't find campaign '%s'\n", str );
		return;
	}

	trap_Cvar_Set( "g_oldCampaign", g_currentCampaign.string );
	trap_Cvar_Set( "g_currentCampaign", campaign->shortname );
	trap_Cvar_Set( "g_currentCampaignMap", "0" );

	level.newCampaign = qtrue;

	// we got a campaign, start it
	trap_Cvar_Set( "g_gametype", va( "%i", GT_WOLF_CAMPAIGN ) );
#if 0
	if( g_developer.integer )
		trap_SendConsoleCommand( EXEC_APPEND, va( "devmap %s\n", campaign->mapnames[0] ) );
	else
#endif
		trap_SendConsoleCommand( EXEC_APPEND, va( "map %s\n", campaign->mapnames[0] ) );
}

void Svcmd_ListCampaigns_f(void) {
	int i, mpCampaigns;

	mpCampaigns = 0;

	for( i = 0; i < level.campaignCount; i++ ) {
		if( g_campaigns[i].typeBits & (1 << GT_WOLF) )
			mpCampaigns++;
	}

	if( mpCampaigns ) {
		G_Printf( "%i campaigns found:\n", mpCampaigns );
	} else {
		G_Printf( "No campaigns found.\n" );
		return;
	}

	for( i = 0; i < level.campaignCount; i++ ) {
		if( g_campaigns[i].typeBits & (1 << GT_WOLF) )
			G_Printf( " %s\n", g_campaigns[i].shortname );
	}
}



// ydnar: modified from maddoc sp func
extern int FindClientByName( char *name );

void Svcmd_RevivePlayer( char *name )
{
	int			clientNum;
	gentity_t	*player;
	
	
	if( !g_cheats.integer ) 
	{
		trap_SendServerCommand( -1, va( "print \"Cheats are not enabled on this server.\n\"" ) );
		return;
	}
	
	clientNum = FindClientByName( name );
	if( clientNum < 0 )
		return;
	player = &g_entities[ clientNum ];
	
	ReviveEntity( player, player );

}


// fretn - kicking

/*
==================
Svcmd_Kick_f

Kick a user off of the server
==================
*/

// change into qfalse if you want to use the qagame banning system
// which makes it possible to unban IP addresses
#define USE_ENGINE_BANLIST qtrue

static void Svcmd_Kick_f( void ) {
	gclient_t	*cl;
	int			i;
	int			timeout = -1;
	char		sTimeout[MAX_TOKEN_CHARS];
	char		name[MAX_TOKEN_CHARS];

	// make sure server is running
	if ( !G_Is_SV_Running() ) {
		G_Printf( "Server is not running.\n" );
		return;
	}

	if ( trap_Argc() < 2 || trap_Argc() > 3 ) {
		G_Printf ("Usage: kick <player name> [timeout]\n");
		return;
	}

	if( trap_Argc() == 3 ) {
		trap_Argv( 2, sTimeout, sizeof( sTimeout ) );
		timeout = atoi( sTimeout );
	} else {
		timeout = 300;
	}

	trap_Argv(1, name, sizeof(name));
	cl = G_GetPlayerByName( name );//ClientForString( name );

	if ( !cl ) {
		if ( !Q_stricmp(name, "all") ) {
			for (i = 0, cl = level.clients; i < level.numConnectedClients; i++, cl++) {
		
				// dont kick localclients ...
				if ( cl->pers.localClient ) {
					continue;
				}

				if ( timeout != -1 ) {
					char *ip;
					char userinfo[MAX_INFO_STRING];
					
					trap_GetUserinfo( cl->ps.clientNum, userinfo, sizeof( userinfo ) );
					ip = Info_ValueForKey (userinfo, "ip");
					
					// use engine banning system, mods may choose to use their own banlist
					if (USE_ENGINE_BANLIST) { 
						
						// kick but dont ban bots, they arent that lame
						if ( (g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) ) {
							timeout = 0;
						}

						trap_DropClient(cl->ps.clientNum, "player kicked", timeout);
					} else {
						trap_DropClient(cl->ps.clientNum, "player kicked", 0);
						
						// kick but dont ban bots, they arent that lame
						if ( !(g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) )
							AddIPBan( ip );
					}

				} else {
					trap_DropClient(cl->ps.clientNum, "player kicked", 0);				
				}
			}
		} else if ( !Q_stricmp(name, "allbots") ) {
			for (i = 0, cl = level.clients; i < level.numConnectedClients; i++, cl++) {
				if ( !(g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) ) {
					continue;
				}
				// kick but dont ban bots, they arent that lame
				trap_DropClient(cl->ps.clientNum, "player kicked", 0);
			}
		}
		return;
	} else {
		// dont kick localclients ...
		if ( cl->pers.localClient ) {
			G_Printf("Cannot kick host player\n");
			return;
		}

		if ( timeout != -1 ) {
			char *ip;
			char userinfo[MAX_INFO_STRING];
			
			trap_GetUserinfo( cl->ps.clientNum, userinfo, sizeof( userinfo ) );
			ip = Info_ValueForKey (userinfo, "ip");
			
			// use engine banning system, mods may choose to use their own banlist
			if (USE_ENGINE_BANLIST) { 
				
				// kick but dont ban bots, they arent that lame
				if ( (g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) ) {
					timeout = 0;
				}
				trap_DropClient(cl->ps.clientNum, "player kicked", timeout);
			} else {
				trap_DropClient(cl->ps.clientNum, "player kicked", 0);
				
				// kick but dont ban bots, they arent that lame
				if ( !(g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) )
					AddIPBan( ip );
			}

		} else {
			trap_DropClient(cl->ps.clientNum, "player kicked", 0);				
		}
	}
}

/*
==================
Svcmd_KickNum_f

Kick a user off of the server
==================
*/
static void Svcmd_KickNum_f( void ) {
	gclient_t	*cl;
	int timeout = -1;
	char	*ip;
	char	userinfo[MAX_INFO_STRING];
	char	sTimeout[MAX_TOKEN_CHARS];
	char	name[MAX_TOKEN_CHARS];
	int		clientNum;

	// make sure server is running
	if ( !G_Is_SV_Running() ) {
		G_Printf( "Server is not running.\n" );
		return;
	}

	if ( trap_Argc() < 2 || trap_Argc() > 3 ) {
		G_Printf ("Usage: kick <client number> [timeout]\n");
		return;
	}

	if( trap_Argc() == 3 ) {
		trap_Argv( 2, sTimeout, sizeof( sTimeout ) );
		timeout = atoi( sTimeout );
	} else {
		timeout = 300;
	}

	trap_Argv(1, name, sizeof(name));
	clientNum = atoi(name);

	cl = G_GetPlayerByNum( clientNum );
	if ( !cl ) {
		return;
	}
	if ( cl->pers.localClient ) {
		G_Printf("Cannot kick host player\n");
		return;
	}
		
	trap_GetUserinfo( cl->ps.clientNum, userinfo, sizeof( userinfo ) );
	ip = Info_ValueForKey (userinfo, "ip");
	// use engine banning system, mods may choose to use their own banlist
	if (USE_ENGINE_BANLIST) { 

		// kick but dont ban bots, they arent that lame
		if ( (g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) ) {
			timeout = 0;
		}
		trap_DropClient(cl->ps.clientNum, "player kicked", timeout);
	} else {
		trap_DropClient(cl->ps.clientNum, "player kicked", 0);

		// kick but dont ban bots, they arent that lame
		if ( !(g_entities[cl->ps.clientNum].r.svFlags & SVF_BOT) )
			AddIPBan( ip );
	}
}

// -fretn



char	*ConcatArgs( int start );

/* Original nitrox_CrazyGravityCmd 0xb9880 reads one character with
 * Q_SayArgv(..., 2); trailing characters and further arguments are ignored. */
static qboolean Svcmd_CrazyGravity_f( void ) {
	char value[2];

	if ( trap_Argc() < 2 ) {
		G_Printf( "^9usage : ^g!crazygravity [0|1]^7\n" );
		return qtrue;
	}

	trap_Argv( 1, value, sizeof( value ) );
	if ( value[1] || ( value[0] != '0' && value[0] != '1' ) ) {
		G_Printf( "^9usage : ^g!crazygravity [0|1]^7\n" );
		return qtrue;
	}

	trap_Cvar_Set( "n_crazyGravity", value );
	trap_SendServerCommand( -1, value[0] == '1'
		? "cpm \"^xcrazygravity: ^2Enabled !\""
		: "cpm \"^xcrazygravity: ^1Disabled!\"" );
	return qtrue;
}

/* Original Nit_GibAll (qagame 0x000be1e0).  Despite its historical name the
 * binary applies one unprotected, knockback-free point to every connected
 * client; preserve that observable contract instead of inventing a forced
 * respawn. */
void G_NITMOD_WarModeTouchClients( void ) {
	int i;

	/* Original Nit_GibAll: level+0x9c (non-spectators), sortedClients. */
	for ( i = 0; i < level.numNonSpectatorClients; i++ ) {
		int clientNum = level.sortedClients[i];
		gentity_t *player;

		if ( clientNum < 0 || clientNum >= level.maxclients ) {
			continue;
		}
		player = &g_entities[clientNum];
		if ( !player->client ) {
			continue;
		}
		G_Damage( player, NULL, NULL, NULL, NULL, 0,
			DAMAGE_NO_PROTECTION | DAMAGE_NO_KNOCKBACK, MOD_UNKNOWN );
	}
}

static qboolean Svcmd_WarMode_f( const char *command, int mode,
	const char *displayName ) {
	char value[8];
	qboolean enable;
	int current;

	if ( trap_Argc() != 2 ) {
		G_Printf( "usage: %s [1|on|0|off]\n", command );
		return qtrue;
	}

	trap_Argv( 1, value, sizeof( value ) );
	if ( !Q_stricmp( value, "1" ) || !Q_stricmp( value, "on" ) ) {
		enable = qtrue;
	} else if ( !Q_stricmp( value, "0" ) || !Q_stricmp( value, "off" ) ) {
		enable = qfalse;
	} else {
		G_Printf( "usage: %s [1|on|0|off]\n", command );
		return qtrue;
	}

	current = G_NITMOD_ConfiguredWarMode();
	if ( enable && current == mode ) {
		G_Printf( "%s is already enabled.\n", displayName );
		return qtrue;
	}
	if ( !enable && current != mode ) {
		G_Printf( "%s is already disabled.\n", displayName );
		return qtrue;
	}

	trap_Cvar_Set( "g_war", enable ? va( "%i", mode ) : "0" );
	G_NITMOD_WarModeTouchClients();
	trap_SendServerCommand( -1, va( "cpm \"^x%s: %s !\"", command,
		enable ? "^2Enabled" : "^1Disabled" ) );
	return qtrue;
}

/*
=================
ConsoleChat
=================
*/
#include "g_nitmod_database.h"
#include "g_nitmod_admin.h"

static int ConsoleChat( int client ) {
	char	line[MAX_STRING_CHARS];
	char	*text;
	int		len;
	int		j;
	int		clientNum = -1;

	if ( client == 0 ) {
		text = ConcatArgs( 1 );
		text = Q_AddCR( text );
	} else {
		int i;
		char name[MAX_TOKEN_CHARS];
		int matches[MAX_CLIENTS];

		if ( trap_Argc() < 3 ) {
			G_Printf( "usage: chatclient [slot#|name] message\n" );
			return 0;
		}

		trap_Argv( 1, name, sizeof( name ) );
		i = ClientNumbersFromString( name, matches );
		if ( i > 1 ) {
			G_Printf( "chatclient: more than one player matches.nothing sent.\n" );
			return 0;
		}
		if ( i != 1 ) {
			G_Printf( "chatclient: no player found\n" );
			return 0;
		}
		clientNum = matches[0];
		text = ConcatArgs( 2 );
		text = Q_AddCR( text );
	}

	line[0] = 0;
	len = 0;

	while ( text[len] ) {
		if ( text[len] == '\n' ) {
			line[len] = 0;
			trap_SendServerCommand( clientNum, va( "chat \"%s\" -2 0", line ) );
			line[0] = 0;
			len = 0;
			text += 1;
			continue;
		}
		if ( len == 149 ) {
			line[len] = 0;
			trap_SendServerCommand( clientNum, va( "chat \"%s\" -2 0", line ) );
			line[0] = 0;
			len = 0;
			continue;
		}
		line[len] = text[len];
		len++;
		text++;
	}

	if ( line[0] ) {
		line[len] = 0;
		trap_SendServerCommand( clientNum, va( "chat \"%s\" -2 0", line ) );
	}

	if ( client == 0 ) {
		G_LogPrintf( "chat(client): %s\n", ConcatArgs( 1 ) );
	} else {
		G_LogPrintf( "chat(client): %d: %s\n", clientNum, ConcatArgs( 2 ) );
	}

	return 1;
}

/*
=================
ConsoleCommand

=================
*/
static int NITMOD_ParseDatabaseLevel(const char *text,int *result) {
	int value=0;
	if(!*text) return 0;
	for(;*text;++text) {
		if(*text<'0' || *text>'9' || value>(2147483647-(*text-'0'))/10) return 0;
		value=value*10+(*text-'0');
	}
	*result=value; return 1;
}
static void NITMOD_ConsoleDatabaseSaved(int ok,const void *context) {
    const char *failure=context;if(!ok)G_Printf("%s",failure);
}
static void NITMOD_ConsoleDatabaseReloaded(int ok,const void *context) {
    int clientNum;(void)context;
    if(!ok){G_Printf("[SQLite] Reload refused: unsaved database changes\n");return;}
    if(G_NITMOD_DatabasePending()) {
        G_Printf("[SQLite] Reload postponed: additional database operations are pending; retry after completion\n");return;
    }
    G_NITMOD_LoadDatabase();
    G_NITMOD_LoadAdminLevels();G_NITMOD_LoadAdminCommands();
    /* Browser account userinfo has its own initial-read continuation. */
    for(clientNum=0;clientNum<level.maxclients;++clientNum)
        if(g_entities[clientNum].client && g_entities[clientNum].client->pers.connected!=CON_DISCONNECTED)
            ClientUserinfoChanged(clientNum);
}
qboolean	ConsoleCommand( void ) {
	char	cmd[MAX_TOKEN_CHARS];

	trap_Argv( 0, cmd, sizeof( cmd ) );
	if(G_NITMOD_ServerCvarCommand(cmd)) return qtrue;
	if(G_NITMOD_MatchConfigCommand(cmd)) return qtrue;
	{
		char ccxacLine[MAX_STRING_CHARS], ccxacArg[MAX_TOKEN_CHARS];
		int ccxacI;
		Q_strncpyz( ccxacLine, cmd, sizeof( ccxacLine ) );
		for ( ccxacI = 1; ccxacI < trap_Argc(); ++ccxacI ) {
			trap_Argv( ccxacI, ccxacArg, sizeof( ccxacArg ) );
			Q_strcat( ccxacLine, sizeof( ccxacLine ), " " );
			Q_strcat( ccxacLine, sizeof( ccxacLine ), ccxacArg );
		}
		if ( CCxAC_ServerConsoleCommand( ccxacLine ) ) return qtrue;
	}
	if(G_NITMOD_LuaCommand(-1,cmd)) return qtrue;
	if(G_NITMOD_ShoutcasterCommand(-1,cmd)) return qtrue;
	if(!Q_stricmp(cmd,"lua_status")) { G_NITMOD_LuaStatus(-1); return qtrue; }
	if(!Q_stricmp(cmd,"writexp")) {
		int clientNum;
		G_NITMOD_AccountsSaveAllXP();
		for(clientNum=0;clientNum<level.maxclients && clientNum<MAX_CLIENTS;++clientNum)
			G_NITMOD_GlobalStatsUpload(clientNum);
		return qtrue;
	}
#ifdef NITMOD_NEW_ADMIN
	if(G_shrubbot_cmd_check(NULL)) return qtrue;
#else
	if(G_NITMOD_AdminCommand(-1,cmd)) return qtrue;
#endif
    if(!Q_stricmp(cmd,"nitmod_db_reload")) {
        int length;void *before;
        if(!G_NITMOD_DatabaseReady() || G_NITMOD_DatabasePending()) {
            G_Printf("[SQLite] Reload refused while database operations are pending\n");return qtrue;
        }
        G_NITMOD_UpdateLegacyGameplayCvars();
        before=NITMOD_DBExport(&length);
        if(!before)NITMOD_ConsoleDatabaseReloaded(1,NULL);
        else G_NITMOD_DatabaseCommit(before,length,NITMOD_ConsoleDatabaseReloaded,NULL,0);
        return qtrue;
    }
	if(!Q_stricmp(cmd,"nitmod_db_status")) { G_NITMOD_DatabaseStatus(); return qtrue; }
	if(!Q_stricmp(cmd,"nitmod_db_saveas")) {
		char path[MAX_STRING_CHARS];
		if(trap_Argc()!=2) { G_Printf("usage: nitmod_db_saveas <new-path.sqlite>\n"); return qtrue; }
		trap_Argv(1,path,sizeof(path));
        { static const char failure[]="[SQLite] Database not saved\n";
          G_NITMOD_DatabaseSaveAsAsync(path,NITMOD_ConsoleDatabaseSaved,failure,sizeof(failure)); }
		return qtrue;
	}
	if(!Q_stricmp(cmd,"nitmod_db_migratelevel")) {
		char source[64],target[64],path[MAX_STRING_CHARS]; int from,to;
		trap_Argv(1,source,sizeof(source)); trap_Argv(2,target,sizeof(target)); trap_Argv(3,path,sizeof(path));
		if(trap_Argc()!=4 || !NITMOD_ParseDatabaseLevel(source,&from) || !NITMOD_ParseDatabaseLevel(target,&to)) {
			G_Printf("usage: nitmod_db_migratelevel <old-level> <new-level> <new-path.sqlite>\n"); return qtrue;
		}
        { static const char failure[]="[SQLite] Level migration not saved\n";
          G_NITMOD_DatabaseMigrateLevelAsync(from,to,path,NITMOD_ConsoleDatabaseSaved,failure,sizeof(failure)); }
		return qtrue;
	}

	if ( Q_stricmp( cmd, "crazygravity" ) == 0 ) {
		return Svcmd_CrazyGravity_f();
	}
	if ( Q_stricmp( cmd, "panzerwar" ) == 0 ) {
		return Svcmd_WarMode_f( "panzerwar", 1, "Panzerwar" );
	}
	if ( Q_stricmp( cmd, "sniperwar" ) == 0 ) {
		return Svcmd_WarMode_f( "sniperwar", 2, "Sniperwar" );
	}

    if(!Q_stricmp(cmd,"playsound") || !Q_stricmp(cmd,"playsound_env")) {
        char sound[MAX_QPATH],selector[36];int argc=trap_Argc(),target=-1,matches=0,i;
        if(argc<2) { G_Printf("usage: playsound [name|slot#] sound\n");return qtrue; }
        trap_Argv(argc<3?1:2,sound,sizeof(sound));
        if(argc<3) { G_globalSound(sound);return qtrue; }
        trap_Argv(1,selector,sizeof(selector));Q_CleanStr(selector);Q_strlwr(selector);
        for(i=0;i<level.maxclients;++i) {
            char name[MAX_NETNAME],slot[12];gclient_t *client=g_entities[i].client;
            if(!client || client->pers.connected==CON_DISCONNECTED) continue;
            Com_sprintf(slot,sizeof(slot),"%d",i);
            Q_strncpyz(name,client->pers.netname,sizeof(name));Q_CleanStr(name);Q_strlwr(name);
            if(!strcmp(slot,selector)) { target=i;matches=1;break; }
            if(*selector && strstr(name,selector)) { target=i;++matches; }
        }
        if(matches==1) {
            vec3_t origin={0,0,0};gentity_t *event=G_TempEntity(origin,EV_GLOBAL_CLIENT_SOUND);
            event->r.svFlags=SVF_SINGLECLIENT;event->r.singleClient=target;
            event->s.teamNum=target;event->s.eventParm=G_SoundIndex(sound);
        } else G_Printf("playsound: No unique player\n");
        return qtrue;
    }
	if ( !Q_stricmp (cmd, "say") ) {
		trap_SendServerCommand( -1, va("cpm \"server: %s\n\"", ConcatArgs(1) ) );
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "svsay") ) {
		trap_SendServerCommand( -1, va("cpm \"server: %s\n\"", ConcatArgs(1) ) );
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "qsay") ) {
		trap_SendServerCommand( -1, va("cpm \"server: %s\n\"", ConcatArgs(1) ) );
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "chat") ) {
		ConsoleChat(0);
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "chatclient") ) {
		ConsoleChat(1);
		return qtrue;
	}
	/* announce/cp/bp: the original expands "\n" in the text once and then
	 * logs that same expanded text (0xe54fc, 0xe54b0, 0xe57f8). */
	if ( !Q_stricmp (cmd, "announce") ) {
		char *text = Q_AddCR( ConcatArgs(1) );
		trap_SendServerCommand( -1, va("announce \"%s\"", text ) );
		G_LogPrintf( "announce: %s\n", text );
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "cp") ) {
		char *text = Q_AddCR( ConcatArgs(1) );
		trap_SendServerCommand( -1, va("cp \"%s\"", text ) );
		G_LogPrintf( "cp: %s\n", text );
		return qtrue;
	}
	/* cpm/cpmsay: no Q_AddCR in the original (0xe5432) - the raw text is
	 * forwarded to the client as a single line and logged unchanged. */
	if ( !Q_stricmp (cmd, "cpm") || !Q_stricmp (cmd, "cpmsay") ) {
		char *text = ConcatArgs(1);
		trap_SendServerCommand( -1, va("cpm \"%s\" 1", text ) );
		G_LogPrintf( "cpm: %s\n", text );
		return qtrue;
	}
	if ( !Q_stricmp (cmd, "bp") ) {
		char *text = Q_AddCR( ConcatArgs(1) );
		trap_SendServerCommand( -1, va("bp \"%s\"", text ) );
		G_LogPrintf( "bp: %s\n", text );
		return qtrue;
	}
	/* priv: 0xe57da calls G_PrivateMessage(NULL) - the console sends the PM. */
	if ( !Q_stricmp (cmd, "priv") ) {
		G_PrivateMessage( NULL );
		return qtrue;
	}
	if (Q_stricmp(cmd, "nitmod_omnibot_status") == 0) {
		G_NITMOD_OmniBotReportStatus();
		return qtrue;
	}
	if (Q_stricmp(cmd, "bot") == 0 || Q_stricmp(cmd, "omnibot") == 0) {
		Bot_Interface_ConsoleCommand();
		return qtrue;
	}

#ifdef SAVEGAME_SUPPORT
	if (Q_stricmp (cmd, "savegame") == 0) {

		if( g_gametype.integer != GT_SINGLE_PLAYER )
			return qtrue;

		// don't allow a manual savegame command while we are waiting for the game to start/exit
		if (g_reloading.integer)
			return qtrue;
		if (saveGamePending)
			return qtrue;

		trap_Argv( 1, cmd, sizeof( cmd ) );
		if (strlen(cmd) > 0) {
			// strip the extension if provided
			if (strrchr(cmd, '.')) {
				cmd[strrchr(cmd,'.')-cmd] = '\0';
			}
			if ( !Q_stricmp( cmd, "current") ) {		// beginning of map
				Com_Printf("sorry, '%s' is a reserved savegame name.  please use another name.\n", cmd);
				return qtrue;
			}

			if (G_SaveGame( cmd ))
				trap_SendServerCommand(-1, "cp \"Game Saved\n\"");	// deletedgame
			else
				G_Printf( "Unable to save game.\n" );

		} else {	// need a name
			G_Printf( "syntax: savegame <name>\n" );
		}

		return qtrue;
	}
#endif // SAVEGAME_SUPPORT

	if ( Q_stricmp (cmd, "entitylist") == 0 ) {
		Svcmd_EntityList_f();
		return qtrue;
	}

	if ( Q_stricmp (cmd, "forceteam") == 0 ) {
		Svcmd_ForceTeam_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "game_memory") == 0) {
		Svcmd_GameMem_f();
		return qtrue;
	}

	/*if (Q_stricmp (cmd, "addbot") == 0) {
		Svcmd_AddBot_f();
		return qtrue;
	}
	if (Q_stricmp (cmd, "removebot") == 0) {
		Svcmd_AddBot_f();
		return qtrue;
	}*/
	if (Q_stricmp (cmd, "addip") == 0) {
		Svcmd_AddIP_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "removeip") == 0) {
		Svcmd_RemoveIP_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "listip") == 0) {
		trap_SendConsoleCommand( EXEC_INSERT, "g_banIPs\n" );
		return qtrue;
	}

	if (Q_stricmp (cmd, "listmaxlivesip") == 0) {
		PrintMaxLivesGUID();
		return qtrue;
	}

	// NERVE - SMF
	if (Q_stricmp (cmd, "start_match") == 0) {
		Svcmd_StartMatch_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "reset_match") == 0) {
		Svcmd_ResetMatch_f(qtrue, qtrue);
		return qtrue;
	}

	if (Q_stricmp (cmd, "swap_teams") == 0) {
		Svcmd_SwapTeams_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "shuffle_teams") == 0) {
		Svcmd_ShuffleTeams_f();
		return qtrue;
	}

	// -NERVE - SMF

	if (Q_stricmp (cmd, "makeReferee") == 0) {
		G_MakeReferee();
		return qtrue;
	}

	if (Q_stricmp (cmd, "removeReferee") == 0) {
		G_RemoveReferee();
		return qtrue;
	}

	/*if (Q_stricmp (cmd, "mute") == 0) {
		G_MuteClient();
		return qtrue;
	}

	if (Q_stricmp (cmd, "unmute") == 0) {
		G_UnMuteClient();
		return qtrue;
	}*/

	if (Q_stricmp (cmd, "ban") == 0) {
		G_PlayerBan();
		return qtrue;
	}

	if( Q_stricmp( cmd, "campaign" ) == 0 ) {
		Svcmd_Campaign_f();
		return qtrue;
	}

	if( Q_stricmp( cmd, "listcampaigns" ) == 0 ) {
		Svcmd_ListCampaigns_f();
		return qtrue;
	}

	if (Q_stricmp (cmd, "spawnbot") == 0) {
		Svcmd_SpawnBot();
		return qtrue;
	}


// START - Mad Doc - TDF
	if (Q_stricmp (cmd, "revive") == 0)
	{
		trap_Argv( 1, cmd, sizeof( cmd ) );
		Svcmd_RevivePlayer( cmd );
		return qtrue;
	}
// END - Mad Doc - TDF

	// fretn - moved from engine
	if (!Q_stricmp(cmd, "kick")) {
		Svcmd_Kick_f();
		return qtrue;
	}
	
	if (!Q_stricmp(cmd, "clientkick")) {
		Svcmd_KickNum_f();
		return qtrue;
	}
	// -fretn

	if( g_dedicated.integer ) {
		if( !Q_stricmp (cmd, "say")) {
			trap_SendServerCommand( -1, va("cpm \"server: %s\n\"", ConcatArgs(1) ) );
			return qtrue;
		}

		// OSP - console also gets ref commands
		if(!level.fLocalHost && Q_stricmp(cmd, "ref") == 0) {
			if(!G_refCommandCheck(NULL, cmd)) {
				G_refHelp_cmd(NULL);
			}
			return(qtrue);
		}

		// everything else will also be printed as a say command
//		trap_SendServerCommand( -1, va("cpm \"server: %s\n\"", ConcatArgs(0) ) );

		// prints to the console instead now
		return qfalse;
	}

	return qfalse;
}
