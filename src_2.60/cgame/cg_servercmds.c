// cg_servercmds.c -- reliably sequenced text commands sent by the server
// these are processed at snapshot transition time, so there will definately
// be a valid snapshot this frame

#include "cg_local.h"
#include "cg_nitmod_hudstats.h"
#include "cg_nitmod_hud.h"
#include "cg_nitmod_config.h"
#include "cg_nitmod_log.h"
#include "cg_nitmod_locations.h"
#include "cg_nitmod_stats.h"
#include "cg_nitmod_mapvote.h"
#include "cg_nitmod.h"

#define SCOREPARSE_COUNT	9

vmCvar_t cg_pmColor;

void CG_LimboMenu_f();


/*
=================
CG_ParseScores

=================
*/
// Gordon: NOTE: team doesnt actually signify team, think i was on drugs that day.....
static int nitmodScoreFlagsCursor = -1;

static void CG_ParseScore( team_t team ) {
	int i, j, count, values[MAX_CLIENTS][7];
	int first = team == TEAM_AXIS;
	int offset = first && !NITMOD_UsesOriginalProtocol() ? 4 : 2;
	int start = first ? 0 : cg.numScores;
	int teamScores[2];
	if(start < 0 || start > MAX_CLIENTS ||
		!NITMOD_ParseProtocolInteger(CG_Argv(offset - 1), &count) ||
		count < 0 || count > MAX_CLIENTS - start || trap_Argc() != offset + 7 * count) return;
	if(offset == 4 && (!NITMOD_ParseProtocolSigned(CG_Argv(1), &teamScores[0]) ||
		!NITMOD_ParseProtocolSigned(CG_Argv(2), &teamScores[1]))) return;
	for(i = 0; i < count; ++i) {
		for(j = 0; j < 7; ++j)
			if(!NITMOD_ParseProtocolSigned(CG_Argv(offset + 7 * i + j), &values[i][j])) return;
		if(values[i][0] < 0 || values[i][0] >= MAX_CLIENTS) return;
	}
	if(offset == 4) { cg.teamScores[0] = teamScores[0]; cg.teamScores[1] = teamScores[1]; }
	if(first) nitmodScoreFlagsCursor = -1;
	for(i = 0; i < count; ++i) {
		score_t *score = &cg.scores[start + i];
		clientInfo_t *client = &cgs.clientinfo[values[i][0]];
		/* Do not transfer the old occupant's K/D when this row is reassigned.
		 * Unchanged rows retain their counters until the next kd packet. */
		if((!NITMOD_UsesOriginalProtocol() && !NITMOD_ServerSupports(NITMOD_FEATURE_SCORE_KD)) ||
		   score->client != values[i][0])
			score->kills = score->deaths = 0;
		score->client = values[i][0]; score->score = values[i][1];
		score->ping = values[i][2]; score->time = values[i][3];
		score->powerUps = values[i][4]; score->playerClass = values[i][5];
		score->nitmodFlags = NITMOD_UsesOriginalProtocol() ? values[i][5] : 0;
		score->respawnsLeft = values[i][6]; score->team = client->team;
		client->score = score->score; client->powerups = score->powerUps;
	}
	cg.numScores = start + count;
}


/* Native sc rows retain ET's class word. Negotiated sf pages carry the
 * original ready/BOT/muted bits separately and must match current row IDs. */
static void CG_ParseNitmodScoreFlags(qboolean first) {
 int count, i, clients[32], flags[32];
 int start = first ? 0 : nitmodScoreFlagsCursor;
 if(NITMOD_UsesOriginalProtocol() || !NITMOD_UsesNitmodHud() ||
    !NITMOD_ServerSupports(NITMOD_FEATURE_SCORE_FLAGS)) return;
 if(start < 0 || start > cg.numScores || start > MAX_CLIENTS ||
    !NITMOD_ParseProtocolInteger(CG_Argv(1), &count) || count < 0 || count > 32 ||
    count > cg.numScores - start || count > MAX_CLIENTS - start ||
    trap_Argc() != 2 + count * 2) return;
 for(i = 0; i < count; ++i) {
  if(!NITMOD_ParseProtocolInteger(CG_Argv(2 + i * 2), &clients[i]) ||
     clients[i] >= MAX_CLIENTS || clients[i] != cg.scores[start + i].client ||
     !NITMOD_ParseProtocolInteger(CG_Argv(3 + i * 2), &flags[i]) || flags[i] > 7) return;
 }
 for(i = 0; i < count; ++i) cg.scores[start + i].nitmodFlags = flags[i];
 nitmodScoreFlagsCursor = start + count;
}

/*
=================
CG_ParseTeamInfo

=================
*/
static void CG_ParseTeamInfo( void ) {
	int i, j, count, stride = NITMOD_UsesOriginalProtocol() ? 6 : 5;
	int values[MAX_CLIENTS][6];
	if(!NITMOD_ParseProtocolInteger(CG_Argv(1), &count) || count < 0 || count > MAX_CLIENTS ||
	   trap_Argc() != 2 + count * stride) return;
	for(i = 0; i < count; ++i) {
		for(j = 0; j < stride; ++j)
			if(!NITMOD_ParseProtocolSigned(CG_Argv(2 + i * stride + j), &values[i][j])) return;
		if(values[i][0] < 0 || values[i][0] >= MAX_CLIENTS) return;
	}
	for(i = 0; i < count; ++i) {
		clientInfo_t *client = &cgs.clientinfo[values[i][0]];
		client->location[0] = values[i][1];
		client->location[1] = values[i][2];
		client->location[2] = stride == 6 ? values[i][3] : 0;
		client->health = values[i][stride - 2];
		client->powerups = values[i][stride - 1];
	}
}

/*
================
CG_ParseServerinfo

This is called explicitly when the gamestate is first received,
and whenever the server updates any serverinfo flagged cvars
================
*/
/* Original token 0x62/0x63 in CG_ParseServerinfo update only present
 * serverinfo pairs. Values belong to the server, never client preferences. */
static void CG_ParseNitmodFixedPhysics(const char *info) {
 const char *cursor=info;
 char key[MAX_INFO_KEY],text[MAX_INFO_VALUE];
 int value;
 if(!NITMOD_UsesNitmodHud()) {
  cgs.nitmodFixedPhysics=0;cgs.nitmodFixedPhysicsFps=0;
  return;
 }
 while(*cursor) {
  Info_NextPair(&cursor,key,text);
  if(!*key) break;
  if(strcmp(key,"g_fixedphysics") && strcmp(key,"g_fixedphysicsfps")) continue;
  if(!NITMOD_ParseProtocolInteger(text,&value)) value=0;
  if(!strcmp(key,"g_fixedphysics")) cgs.nitmodFixedPhysics=value;
  else cgs.nitmodFixedPhysicsFps=value;
 }
}

void CG_ParseServerinfo( void ) {
	const char	*info;
	char	*mapname;
	int value;
	float floatValue;

	info = CG_ConfigString( CS_SERVERINFO );
	CG_ParseNitmodFixedPhysics(info);
	if( !NITMOD_ParseProtocolInteger(Info_ValueForKey(info, "g_gametype"), &value) ||
		value < GT_WOLF || value >= GT_MAX_GAME_TYPE ) value = GT_WOLF;
	cg_gameType.integer = cgs.gametype = value;
	if( !NITMOD_ParseProtocolInteger(Info_ValueForKey(info, "g_antilag"), &value) ) value = 0;
	cg_antilag.integer = cgs.antilag = value;
	if ( !cgs.localServer ) {
		trap_Cvar_Set("g_gametype", va("%i", cgs.gametype));
		trap_Cvar_Set("g_antilag", va("%i", cgs.antilag));
		trap_Cvar_Update( &cg_antilag );
		trap_Cvar_Update( &cg_gameType );
	}
	if( !NITMOD_ParseProtocolFloat(Info_ValueForKey(info, "timelimit"), &floatValue) || floatValue < 0.f )
		floatValue = 0.f;
	cgs.timelimit = floatValue;
	if( !NITMOD_ParseProtocolInteger(Info_ValueForKey(info, "sv_maxclients"), &value) ||
		value < 1 || value > MAX_CLIENTS ) value = MAX_CLIENTS;
	cgs.maxclients = value;
	mapname = Info_ValueForKey( info, "mapname" );
	Q_strncpyz( cgs.rawmapname, mapname, sizeof(cgs.rawmapname) );
	Com_sprintf( cgs.mapname, sizeof( cgs.mapname ), "maps/%s.bsp", mapname );

// prolly should parse all CS_SERVERINFO keys automagically, but I don't want to break anything that might be improperly set for wolf SP, so I'm just parsing MP relevant stuff here
	trap_Cvar_Set("g_redlimbotime",Info_ValueForKey(info,"g_redlimbotime"));
	cg_redlimbotime.integer = atoi( Info_ValueForKey(info,"g_redlimbotime") );
	trap_Cvar_Set("g_bluelimbotime",Info_ValueForKey(info,"g_bluelimbotime"));
	cg_bluelimbotime.integer = atoi( Info_ValueForKey(info,"g_bluelimbotime") );
	cgs.weaponRestrictions = atoi( Info_ValueForKey( info, "g_heavyWeaponRestriction" ) ) * 0.01f;


	cgs.minclients = atoi( Info_ValueForKey( info, "g_minGameClients" ) );		// NERVE - SMF -- OSP: overloaded for ready counts

	// TTimo - make this available for ingame_callvote	
	trap_Cvar_Set( "cg_ui_voteFlags", ((authLevel.integer == RL_NONE) ? Info_ValueForKey(info, "voteFlags") : "0"));
}

/*
==================
CG_ParseWarmup
==================
*/
static void CG_ParseWarmup( void ) {
	const char	*info;
	int			warmup;

	info = CG_ConfigString(CS_WARMUP);

	warmup = atoi(info);

	if(warmup == 0 && cg.warmup) {

	} else if(warmup > 0 && cg.warmup <= 0 && cgs.gamestate != GS_WARMUP) {
//		if(cg_announcer.integer > 0) trap_S_StartLocalSound( cgs.media.countPrepare, CHAN_ANNOUNCER );
		if(!cg.demoPlayback && cg_autoAction.integer & AA_DEMORECORD) {
			CG_autoRecord_f();
		}

		if(cg.warmupCount >= 0) {
			Pri("^3All players ready!^7\nMatch starting...\n");
			CPri("^3All players ready!^7\nMatch starting...");
		}
	}

	if(cgs.gamestate != GS_WARMUP || cg.warmup > 0) {
		cg.warmup = warmup;
	}

	cg.warmupCount++;
}

/*
==================
CG_ParseOIDInfo
==================
*/

oidInfo_t* CG_OIDInfoForEntityNum( int num ) {
	int i;
	
	for( i = 0; i < MAX_OID_TRIGGERS; i++ ) {
		if( cgs.oidInfo[ i ].entityNum == num ) {
			return &cgs.oidInfo[ i ];
		}
	}

	return NULL;
}

void CG_ParseOIDInfo( int num ) {
	const char* info;
	const char* cs;
	int index = num - CS_OID_DATA;

	info = NITMOD_AssetConfigString( num );

	memset( &cgs.oidInfo[ index ], 0, sizeof( cgs.oidInfo[ 0 ] ) );

	if( !info || !*info ) {
		return;
	}

	cs = Info_ValueForKey( info, "s" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].spawnflags = atoi( cs );
	}

	cs = Info_ValueForKey( info, NITMOD_UsesOriginalProtocol() ? "b" : "cia" );
	if( cs && *cs ) {
		int shader = atoi(cs);
		if(shader >= 0 && shader < MAX_CS_SHADERS) cgs.oidInfo[ index ].customimageallies = cgs.gameShaders[shader];
	}

	cs = Info_ValueForKey( info, NITMOD_UsesOriginalProtocol() ? "r" : "cix" );
	if( cs && *cs ) {
		int shader = atoi(cs);
		if(shader >= 0 && shader < MAX_CS_SHADERS) cgs.oidInfo[ index ].customimageaxis = cgs.gameShaders[shader];
	}

	cs = Info_ValueForKey( info, "o" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].objflags = atoi( cs );
	}

	cs = Info_ValueForKey( info, "e" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].entityNum = atoi( cs );
	}

	cs = Info_ValueForKey( info, "n" );
	if( cs && *cs ) {
		Q_strncpyz( cgs.oidInfo[ index ].name, cs, sizeof( cgs.oidInfo[ 0 ].name ) );
	}

	cs = Info_ValueForKey( info, "x" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].origin[0] = atoi( cs );
	}

	cs = Info_ValueForKey( info, "y" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].origin[1] = atoi( cs );
	}

	cs = Info_ValueForKey( info, "z" );
	if( cs && *cs ) {
		cgs.oidInfo[ index ].origin[2] = atoi( cs );
	}
}

void CG_ParseOIDInfos( void ) {
	int i;

	for( i = 0; i < MAX_OID_TRIGGERS; i++ ) {
		CG_ParseOIDInfo( CS_OID_DATA + i );
	}
}

/*
==================
CG_ParseWolfinfo

NERVE - SMF
==================
*/
void CG_ParseWolfinfo( void ) {
	int old_gs = cgs.gamestate;
	const char *info;
	
	info = CG_ConfigString( CS_WOLFINFO );

	cgs.currentRound = atoi( Info_ValueForKey( info, "g_currentRound" ) );
	cgs.nextTimeLimit = atof( Info_ValueForKey( info, "g_nextTimeLimit" ) );
	cgs.gamestate = atoi( Info_ValueForKey( info, "gamestate" ) );
	cgs.currentCampaign = Info_ValueForKey( info, "g_currentCampaign" );
	cgs.currentCampaignMap = atoi( Info_ValueForKey( info, "g_currentCampaignMap" ) );

	// OSP - Announce game in progress if we are really playing
	if(old_gs != GS_PLAYING && cgs.gamestate == GS_PLAYING) {
		if(NITMOD_UsesOriginalProtocol()) {
			CG_NitmodAnnounce(0);
		} else {
			Pri("^1FIGHT!\n");
			CPri("^1FIGHT!\n");
		}
	}

	if(!cgs.localServer) {
		trap_Cvar_Set( "gamestate", va( "%i", cgs.gamestate ) );
	}

	if(old_gs != GS_WARMUP_COUNTDOWN && cgs.gamestate == GS_WARMUP_COUNTDOWN) {
		CG_ParseWarmup();
	}
}

/*
==================
CG_ParseSpawns
==================
*/
void CG_ParseSpawns( void ) {
	const char *info;
	const char *s;
	int i;
	int newteam;

	info = CG_ConfigString( CS_MULTI_INFO );
	s = Info_ValueForKey( info, NITMOD_UsesOriginalProtocol() ? "n" : "numspawntargets" );

	if ( !s || !strlen( s ) )
		return;

	// first index is for autopicking
	Q_strncpyz( cg.spawnPoints[0], CG_TranslateString( "Auto Pick" ), MAX_SPAWNDESC );

	if(!NITMOD_ParseProtocolInteger(s, &i) || i > MAX_MULTI_SPAWNTARGETS) return;
	cg.spawnCount = i + 1;

	for ( i = 1; i < cg.spawnCount; i++ ) {
		info = NITMOD_AssetConfigString( CS_MULTI_SPAWNTARGETS + i - 1 );

		s = Info_ValueForKey( info, NITMOD_UsesOriginalProtocol() ? "s" : "spawn_targ" );

		if ( !s || !strlen( s ) )
			return;

		Q_strncpyz( cg.spawnPoints[i], CG_TranslateString( s ), MAX_SPAWNDESC );

		s = Info_ValueForKey( info, "x" );
		if ( !s || !strlen( s ) )
			return;
		cg.spawnCoordsUntransformed[i][0] = cg.spawnCoords[i][0] = atof( s );

		s = Info_ValueForKey( info, "y" );
		if ( !s || !strlen( s ) )
			return;
		cg.spawnCoordsUntransformed[i][1] =cg.spawnCoords[i][1] = atof( s );

		if( cgs.ccLayers ) {
			s = Info_ValueForKey( info, "z" );
			if ( !s || !strlen( s ) )
			return;
			cg.spawnCoordsUntransformed[i][2] = cg.spawnCoords[i][2] = atof( s );
		}

		CG_TransformToCommandMapCoord( &cg.spawnCoords[i][0], &cg.spawnCoords[i][1] );

		s = Info_ValueForKey( info, "t" );

		newteam = atoi(s);
		if(cg.spawnTeams[i] != newteam) {
			cg.spawnTeams_old[i] = cg.spawnTeams[i];
			cg.spawnTeams_changeTime[i] = cg.time;
			cg.spawnTeams[i] = newteam;
		}

		s = Info_ValueForKey( info, "c" );
		cg.spawnPlayerCounts[i] = atoi(s);
	}
}

/*
=====================
CG_ParseScreenFade
=====================
*/
static void CG_ParseScreenFade( void ) {
	const char	*info;
	char *token;

	info = CG_ConfigString( CS_SCREENFADE );

	token = COM_Parse( (char **)&info );
	cgs.fadeAlpha = atof( token );

	token = COM_Parse( (char **)&info );
	cgs.fadeStartTime = atoi( token );
	token = COM_Parse( (char **)&info );
	cgs.fadeDuration = atoi( token );

	if (cgs.fadeStartTime + cgs.fadeDuration < cg.time) {
		cgs.fadeAlphaCurrent = cgs.fadeAlpha;
	}
}


/*
==============
CG_ParseFog
	float near dist
	float far dist
	float density
	float[3] r,g,b
	int		time
==============
*/
static void CG_ParseFog( void ) {
	const char	*info;
	char *token;
	float	ne, fa, r, g, b, density;
	int		time;

	info = CG_ConfigString( CS_FOGVARS );

	token = COM_Parse( (char **)&info );	ne = atof(token);
	token = COM_Parse( (char **)&info );	fa = atof(token);
	token = COM_Parse( (char **)&info );	density = atof(token);
	token = COM_Parse( (char **)&info );	r = atof(token);
	token = COM_Parse( (char **)&info );	g = atof(token);
	token = COM_Parse( (char **)&info );	b = atof(token);
	token = COM_Parse( (char **)&info );	time = atoi(token);

	if(fa) {	// far of '0' from a target_fog means "return to map fog"
		trap_R_SetFog(FOG_SERVER, (int)ne, (int)fa, r, g, b, density+.1);
		trap_R_SetFog(FOG_CMD_SWITCHFOG, FOG_SERVER, time, 0, 0, 0, 0);
	}
	else
		trap_R_SetFog(FOG_CMD_SWITCHFOG, FOG_MAP, time, 0, 0, 0, 0);
}

static void CG_ParseGlobalFog( void ) {
	const char	*info;
	char *token, *end;
	double values[6];
	int count;

	info = CG_ConfigString( CS_GLOBALFOGVARS );

	for(count = 0; count < 6; ++count) {
		token = COM_Parse((char **)&info);
		if(!*token) break;
		values[count] = strtod(token, &end);
		if(*end || !(values[count] >= 0 && values[count] <= 2147483647.0)) return;
	}
	if(count < 2 || (values[0] != 0 && values[0] != 1) ||
	   values[1] != (double)(int)values[1]) return;
	if(*COM_Parse((char **)&info)) return;
	if(values[0] == 1) {
		if(count != 2 && count != 6) return;
		trap_R_SetGlobalFog(qtrue, (int)values[1], 0, 0, 0, 0);
	} else if(count == 6 && values[2] <= 1 && values[3] <= 1 && values[4] <= 1 && (float)values[5] > 0) {
		trap_R_SetGlobalFog(qfalse, (int)values[1], (float)values[2], (float)values[3], (float)values[4], (float)values[5]);
	}
}

// Parse server version info (for demo playback compatibility)
void CG_ParseServerVersionInfo(const char *pszVersionInfo)
{
	// This will expand to a tokenized string, eventually but for
	// now we only need to worry about 1 number :)
	cgs.game_versioninfo = atoi(pszVersionInfo);
}

// Parse reinforcement offsets
void CG_ParseReinforcementTimes(const char *pszReinfSeedString)
{
	const char *tmp = pszReinfSeedString, *tmp2;
	unsigned int i, j, dwDummy, dwOffset[TEAM_NUM_TEAMS];

#define GETVAL(x,y) if((tmp = strchr(tmp, ' ')) == NULL) return; x = atoi(++tmp)/y;

	dwOffset[TEAM_ALLIES] = atoi(pszReinfSeedString) >> REINF_BLUEDELT;
	GETVAL(dwOffset[TEAM_AXIS], (1 << REINF_REDDELT));
	tmp2 = tmp;

	for(i=TEAM_AXIS; i<=TEAM_ALLIES; i++) {
		tmp = tmp2;
		for(j=0; j<MAX_REINFSEEDS; j++) {
			if(j == dwOffset[i]) {
				GETVAL(cgs.aReinfOffset[i], aReinfSeeds[j]);
				cgs.aReinfOffset[i] *= 1000;
				break;
			}
			GETVAL(dwDummy, 1);
		}
	}
}


/*
================
CG_SetConfigValues

Called on load to set the initial values from configure strings
================
*/
void CG_SetConfigValues( void ) {
	cgs.levelStartTime = atoi( CG_ConfigString( CS_LEVEL_START_TIME ) );
	cgs.intermissionStartTime = atoi( CG_ConfigString( CS_INTERMISSION_START_TIME ) );		
	cg.warmup = atoi( CG_ConfigString( CS_WARMUP ) );

	// rain - set all of this crap in cgs - it won't be set if it doesn't
	// change, otherwise.  consider:
	// vote was called 5 minutes ago for 'Match Reset'.  you connect.
	// you're sent that value for CS_VOTE_STRING, but ignore it, so
	// you have nothing to use if another 'Match Reset' vote is called
	// (no update will be sent because the string will be the same.)

	cgs.voteTime = atoi(CG_ConfigString(CS_VOTE_TIME));
	cgs.voteYes = atoi(CG_ConfigString(CS_VOTE_YES));
	cgs.voteNo = atoi(CG_ConfigString(CS_VOTE_NO));
	Q_strncpyz(cgs.voteString, CG_ConfigString(CS_VOTE_STRING), sizeof(cgs.voteString));

	cg.teamFirstBlood = atoi(CG_ConfigString(CS_FIRSTBLOOD));
	// rain - yes, the order is this way on purpose. not my fault!
	cg.teamWonRounds[1] = atoi(CG_ConfigString(CS_ROUNDSCORES1));
	cg.teamWonRounds[0] = atoi(CG_ConfigString(CS_ROUNDSCORES2));

	// OSP
	CG_ParseServerVersionInfo(CG_ConfigString(CS_VERSIONINFO));
	CG_ParseReinforcementTimes(CG_ConfigString(CS_REINFSEEDS));
	// OSP
}

/*
=====================
CG_ShaderStateChanged
=====================
*/
void CG_ShaderStateChanged(void) {
	char originalShader[MAX_QPATH];
	char newShader[MAX_QPATH];
	char timeOffset[16];
	const char *o;
	char *n,*t;

	o = NITMOD_AssetConfigString( CS_SHADERSTATE );
	while (o && *o) {
		n = strstr(o, "=");
		if (n && *n) {
			strncpy(originalShader, o, n-o);
			originalShader[n-o] = 0;
			n++;
			t = strstr(n, ":");
			if (t && *t) {
				strncpy(newShader, n, t-n);
				newShader[t-n] = 0;
			} else {
				break;
			}
			t++;
			o = strstr(t, "@");
			if (o) {
				strncpy(timeOffset, t, o-t);
				timeOffset[o-t] = 0;
				o++;
				trap_R_RemapShader( cgs.gameShaderNames[atoi(originalShader)], 
									cgs.gameShaderNames[atoi(newShader)], 
									timeOffset );
			}
		} else {
			break;
		}
	}
}

/*
===============
CG_ChargeTimesChanged
===============
*/
void CG_ChargeTimesChanged( void ) {
	const char *info;

	info = CG_ConfigString( CS_CHARGETIMES );

	cg.soldierChargeTime[0] = atoi(Info_ValueForKey( info, "axs_sld" ));
	cg.soldierChargeTime[1] = atoi(Info_ValueForKey( info, "ald_sld" ));
	cg.medicChargeTime[0] = atoi(Info_ValueForKey( info, "axs_mdc" ));
	cg.medicChargeTime[1] = atoi(Info_ValueForKey( info, "ald_mdc" ));
	cg.engineerChargeTime[0] = atoi(Info_ValueForKey( info, "axs_eng" ));
	cg.engineerChargeTime[1] = atoi(Info_ValueForKey( info, "ald_eng" ));
	cg.ltChargeTime[0] = atoi(Info_ValueForKey( info, "axs_lnt" ));
	cg.ltChargeTime[1] = atoi(Info_ValueForKey( info, "ald_lnt" ));
	cg.covertopsChargeTime[0] = atoi(Info_ValueForKey( info, "axs_cvo" ));
	cg.covertopsChargeTime[1] = atoi(Info_ValueForKey( info, "ald_cvo" ));
}

/*
================
CG_ConfigStringModified

================
*/
static void CG_ConfigStringModified( void ) {
	const char	*str;
	int		num;

	num = atoi( CG_Argv( 1 ) );

	// get the gamestate from the client system, which will have the
	// new configstring already integrated
	trap_GetGameState( &cgs.gameState );

	/* Original CS38 is not native ET charge-times. Handle it before translation. */
	if(NITMOD_UsesNitmodHud() && num == (NITMOD_UsesOriginalProtocol() ? 38 : CS_NITMOD_SVCVARS)) {
		NITMOD_UpdateSvCvars();
		return;
	}

	/* Nitmod's weapon-directory slot precedes the core layout translation. */
	if(NITMOD_UsesNitmodHud() && num == (NITMOD_UsesOriginalProtocol() ? 36 : CS_NITMOD_INFO)) {
		NITMOD_UpdateWeaponScripts(qtrue);
		return;
	}

	/* Native Nitmod publishes its sixteen round awards separately from
	 * ET's fourteen-award configstring; raw Original slot 42 is unrelated. */
	if(NITMOD_UsesNitmodHud() && !NITMOD_UsesOriginalProtocol() && num == CS_NITMOD_ROUND_AWARDS) {
		cgs.dbAwardsParsed = qfalse;
		return;
	}

	// look up the individual string that was modified
	if(NITMOD_UsesOriginalProtocol()) {
		num = NITMOD_CoreConfigFromWire(num);
		if(num < 0) return;
	}
	str = CG_ConfigString( num );
	if(num == CS_ENDGAME_STATS) {
		cgs.dbAwardsParsed = qfalse;
		return;
	}
	/* Handle original TAGCONNECT slots before native ranges can interpret
	 * these same indices as objective/dlight data. */
	if (NITMOD_TagConnectBase() != CS_TAGCONNECTS &&
		num >= NITMOD_TagConnectBase() && num < NITMOD_TagConnectBase() + MAX_TAGCONNECTS) {
		CG_ParseTagConnect(num);
		return;
	}

	// do something with it if necessary
	if ( num == CS_MUSIC ) {
		CG_StartMusic();
	} else if ( num == CS_MUSIC_QUEUE ) {
		CG_QueueMusic();
	} else if ( num == CS_SERVERINFO ) {
		CG_ParseServerinfo();
	} else if ( num == CS_WARMUP ) {
		CG_ParseWarmup();
	} else if ( num == CS_WOLFINFO ) {		// NERVE - SMF
		CG_ParseWolfinfo();
	} else if ( num == CS_FIRSTBLOOD ) {
		cg.teamFirstBlood = atoi( str );
	} else if ( num == CS_ROUNDSCORES1 ) {
		cg.teamWonRounds[1] = atoi( str );
	} else if ( num == CS_ROUNDSCORES2 ) {
		cg.teamWonRounds[0] = atoi( str );
	} else if ( num >= CS_MULTI_SPAWNTARGETS && num < CS_MULTI_SPAWNTARGETS + MAX_MULTI_SPAWNTARGETS ) {
		CG_ParseSpawns();
	} else if ( num == CS_VERSIONINFO ) {
		CG_ParseServerVersionInfo(str);			// OSP - set versioning info for older demo playback
	} else if ( num == CS_REINFSEEDS ) {
		CG_ParseReinforcementTimes(str);		// OSP - set reinforcement times for each team
	} else if ( num == CS_LEVEL_START_TIME ) {
		cgs.levelStartTime = atoi( str );
	} else if ( num == CS_INTERMISSION_START_TIME ) {
		cgs.intermissionStartTime = atoi( str );		
	} else if ( num == CS_VOTE_TIME ) {
		cgs.voteTime = atoi( str );
		cgs.voteModified = qtrue;
	} else if ( num == CS_VOTE_YES ) {
		cgs.voteYes = atoi( str );
		cgs.voteModified = qtrue;
	} else if ( num == CS_VOTE_NO ) {
		cgs.voteNo = atoi( str );
		cgs.voteModified = qtrue;
	} else if ( num == CS_VOTE_STRING ) {
		Q_strncpyz( cgs.voteString, str, sizeof( cgs.voteString ) );
	} else if ( num == CS_INTERMISSION ) {
		cg.intermissionStarted = atoi( str );
	} else if ( num == CS_SCREENFADE ) {
		CG_ParseScreenFade();
	} else if ( num == CS_FOGVARS ) {
		CG_ParseFog();
	} else if ( num == CS_GLOBALFOGVARS ) {
		CG_ParseGlobalFog();
	} else if ( num >= CS_MODELS && num < CS_MODELS+MAX_MODELS ) {
		cgs.gameModels[ num-CS_MODELS ] = trap_R_RegisterModel( str );
	} else if ( num >= CS_SOUNDS && num < CS_SOUNDS+MAX_SOUNDS ) {
		if ( str[0] != '*' ) {	// player specific sounds don't register here

			// Ridah, register sound scripts seperately
			if (!strstr(str, ".wav")) {
				CG_SoundScriptPrecache( str );
			} else {
				cgs.gameSounds[ num-CS_SOUNDS] = trap_S_RegisterSound( str, qfalse );	//FIXME: add a compress flag? 
			}

		}
	} else if( num >= CS_SHADERS && num < CS_SHADERS + MAX_CS_SHADERS ) {
		cgs.gameShaders[ num - CS_SHADERS ] = str[0] == '*' ? trap_R_RegisterShader( str + 1 ) : trap_R_RegisterShaderNoMip( str );
		Q_strncpyz( cgs.gameShaderNames[num - CS_SHADERS], str[0] == '*' ? str + 1 : str, MAX_QPATH );
	} else if( num >= CS_SKINS && num < CS_SKINS+MAX_CS_SKINS ) {
		cgs.gameModelSkins[ num-CS_SKINS ] = trap_R_RegisterSkin( str );
	} else if( num >= CS_CHARACTERS && num < CS_CHARACTERS+MAX_CHARACTERS ) {
		if( !BG_FindCharacter( str ) ) {
			cgs.gameCharacters[ num - CS_CHARACTERS ] = BG_FindFreeCharacter( str );

			Q_strncpyz( cgs.gameCharacters[ num - CS_CHARACTERS ]->characterFile, str, sizeof(cgs.gameCharacters[ num - CS_CHARACTERS ]->characterFile) );

			if( !CG_RegisterCharacter( str, cgs.gameCharacters[ num - CS_CHARACTERS ] ) ) {
				CG_Error( "ERROR: CG_ConfigStringModified: failed to load character file '%s'\n", str );
			}
		}
	} else if( num >= CS_PLAYERS && num < CS_PLAYERS+MAX_CLIENTS ) {
		CG_NewClientInfo( num - CS_PLAYERS );
	} else if( num >= CS_DLIGHTS && num < CS_DLIGHTS+MAX_DLIGHT_CONFIGSTRINGS) {
		// FIXME - dlight changes ignored!
	} else if( num == CS_SHADERSTATE ) {
		CG_ShaderStateChanged();
	} else if( num == CS_CHARGETIMES ) {
		CG_ChargeTimesChanged();
	} else if( num >= CS_FIRETEAMS && num < CS_FIRETEAMS+MAX_FIRETEAMS ) {
		CG_ParseFireteams();
	} else if( num == CS_SKYBOXORG) {
		CG_ParseSkyBox();
	} else if( NITMOD_TagConnectBase() == CS_TAGCONNECTS &&
		num >= CS_TAGCONNECTS && num < CS_TAGCONNECTS + MAX_TAGCONNECTS ) {
		CG_ParseTagConnect( num );
	} else if( num == CS_ALLIED_MAPS_XP || num == CS_AXIS_MAPS_XP ) {
		CG_ParseTeamXPs( num - CS_AXIS_MAPS_XP );
	} else if( num == CS_FILTERCAMS ) {
		cg.filtercams = atoi( str ) ? qtrue : qfalse;
	} else if( num >= CS_OID_DATA && num < CS_OID_DATA + MAX_OID_TRIGGERS ) {
		CG_ParseOIDInfo( num );
	}
}

/*
=======================
CG_AddToTeamChat

=======================
*/
void CG_AddToTeamChat( const char *str, int clientnum ) {
	int len;
	char *p, *ls;
	int lastcolor;
	int chatHeight;
	team_t chatTeam = clientnum >= 0 && clientnum < MAX_CLIENTS ? cgs.clientinfo[clientnum].team : TEAM_FREE;

	if (cg_teamChatHeight.integer < TEAMCHAT_HEIGHT) {
		chatHeight = cg_teamChatHeight.integer;
	} else {
		chatHeight = TEAMCHAT_HEIGHT;
	}

	if (chatHeight <= 0 || cg_teamChatTime.integer <= 0) {
		// team chat disabled, dump into normal chat
		cgs.teamChatPos = cgs.teamLastChatPos = 0;
		return;
	}

	len = 0;

	p = cgs.teamChatMsgs[cgs.teamChatPos % chatHeight];
	*p = 0;

	lastcolor = '7';

	ls = NULL;
	while (*str) {
		/* Color escapes consume bytes without advancing visible width.
		 * Reserve a complete escape and the terminator before writing. */
		if (len > TEAMCHAT_WIDTH - 1 ||
			p - cgs.teamChatMsgs[cgs.teamChatPos % chatHeight] >=
			(int)sizeof(cgs.teamChatMsgs[0]) - 3) {
			if (ls) {
				str -= (p - ls);
				str++;
				p -= (p - ls);
			}
			*p = 0;

			cgs.teamChatMsgTimes[cgs.teamChatPos % chatHeight] = cg.time;
			cgs.teamChatMsgTeams[cgs.teamChatPos % chatHeight] = chatTeam;

			cgs.teamChatPos++;
			p = cgs.teamChatMsgs[cgs.teamChatPos % chatHeight];
			*p = 0;
			*p++ = Q_COLOR_ESCAPE;
			*p++ = lastcolor;
			len = 0;
			ls = NULL;
		}

		if ( Q_IsColorString( str ) ) {
			*p++ = *str++;
			lastcolor = *str;
			*p++ = *str++;
			continue;
		}
		if (*str == ' ') {
			ls = p;
		}
		*p++ = *str++;
		len++;
	}
	*p = 0;

	cgs.teamChatMsgTeams[cgs.teamChatPos % chatHeight] = chatTeam;
	cgs.teamChatMsgTimes[cgs.teamChatPos % chatHeight] = cg.time;
	cgs.teamChatPos++;

	if (cgs.teamChatPos - cgs.teamLastChatPos > chatHeight)
		cgs.teamLastChatPos = cgs.teamChatPos - chatHeight;
}

/*
=======================
CG_AddToNotify

=======================
*/
void CG_AddToNotify( const char *str ) {
	int len;
	char *p, *ls;
	int lastcolor;
	int chatHeight;
	float	notifytime;
	char var[MAX_TOKEN_CHARS];

	trap_Cvar_VariableStringBuffer( "con_notifytime", var, sizeof( var ) );
	notifytime = atof( var ) * 1000;

	chatHeight = NOTIFY_HEIGHT;

	if (chatHeight <= 0 || notifytime <= 0) {
		// team chat disabled, dump into normal chat
		cgs.notifyPos = cgs.notifyLastPos = 0;
		return;
	}

	len = 0;

	p = cgs.notifyMsgs[cgs.notifyPos % chatHeight];
	*p = 0;

	lastcolor = '7';

	ls = NULL;
	while (*str) {
		if (len > NOTIFY_WIDTH - 1 || (*str == '\n' && (*(str + 1) != 0)) ) {
			if (ls) {
				str -= (p - ls);
				str++;
				p -= (p - ls);
			}
			*p = 0;

			cgs.notifyMsgTimes[cgs.notifyPos % chatHeight] = cg.time;

			cgs.notifyPos++;
			p = cgs.notifyMsgs[cgs.notifyPos % chatHeight];
			*p = 0;
			*p++ = Q_COLOR_ESCAPE;
			*p++ = lastcolor;
			len = 0;
			ls = NULL;
		}

		if ( Q_IsColorString( str ) ) {
			*p++ = *str++;
			lastcolor = *str;
			*p++ = *str++;
			continue;
		}
		if (*str == ' ') {
			ls = p;
		}
		while (*str == '\n') {
      // TTimo gcc warning: value computed is not used
      // was *str++;
			str++;
		}

		if ( *str ) {
			*p++ = *str++;
			len++;
		}
	}
	*p = 0;

	cgs.notifyMsgTimes[cgs.notifyPos % chatHeight] = cg.time;
	cgs.notifyPos++;

	if (cgs.notifyPos - cgs.notifyLastPos > chatHeight)
		cgs.notifyLastPos = cgs.notifyPos - chatHeight;
}

/*
===============
CG_MapRestart

The server has issued a map_restart, so the next snapshot
is completely new and should not be interpolated to.

A tournement restart will clear everything, but doesn't
require a reload of all the media
===============
*/
static void CG_MapRestart( void ) {
	CG_NitmodResetNativeHudStats();
	if ( cg_showmiss.integer ) {
		CG_Printf( "CG_MapRestart\n" );
	}

	memset(&cg.lastWeapSelInBank[0], 0, MAX_WEAP_BANKS_MP * sizeof(int));	// clear weapon bank selections

	cg.numbufferedSoundScripts = 0;

	cg.centerPrintTime = 0;	// reset centerprint counter so previous messages don't re-appear
	cg.itemPickupTime = 0;	// reset item pickup counter so previous messages don't re-appear
	cg.cursorHintFade = 0;	// reset cursor hint timer

	// DHM - Nerve :: Reset complaint system
	cgs.complaintClient = -1;
	cgs.complaintEndTime = 0;

	CG_LimboPanel_RequestObjective();

	// (SA) clear zoom (so no warpies)
	cg.zoomedBinoc = qfalse;
	cg.zoomedScope = qfalse;
	cg.zoomTime = 0;
	cg.zoomval = 0;

	cgs.complaintEndTime = 0;
	cgs.invitationEndTime = 0;
	cgs.applicationEndTime = 0;
	cgs.propositionEndTime = 0;
	cgs.autoFireteamEndTime = 0;
	cgs.autoFireteamCreateEndTime = 0;

	// reset fog to world fog (if present)
	trap_R_SetFog(FOG_CMD_SWITCHFOG, FOG_MAP,20,0,0,0,0);

	// clear pmext
	memset( &cg.pmext, 0, sizeof(cg.pmext) );
	CG_NitmodResetMovementDelayPrediction();

	cg.pmext.bAutoReload = (cg_autoReload.integer > 0);

	numSplinePaths = 0;
	numPathCorners = 0;
	cg.numOIDtriggers2 = 0;

	cgs.fadeStartTime = 0;
	cgs.fadeAlpha = 0;
	trap_Cvar_Set( "cg_letterbox", "0" );

	CG_ParseWolfinfo();

	CG_ParseEntitiesFromString();

	CG_LoadObjectiveData();

	CG_InitLocalEntities();
	CG_InitMarkPolys();

	cg.editingSpeakers = qfalse;

	BG_BuildSplinePaths();

	InitSmokeSprites();

	//Rafael particles
	CG_ClearParticles ();

	// Ridah, trails
//	CG_ClearTrails ();
	// done.

	// Ridah
	CG_ClearFlameChunks ();
	CG_SoundInit ();
	// done.

	cg.intermissionStarted = qfalse;
	cg.lightstylesInited = qfalse;
	cg.mapRestart = qtrue;
	cg.timelimitWarnings = 0;
	cgs.voteTime = 0;
	cgs.dumpStatsTime = 0;

	CG_StartMusic();

	trap_S_ClearLoopingSounds();
	trap_S_ClearSounds( qfalse );
	
	// ydnar
	trap_R_ClearDecals();
	
	cg.latchAutoActions = qfalse;
	cg.latchVictorySound = qfalse;			// NERVE - SMF
// JPW NERVE -- reset render flags
	cg_fxflags = 0;
// jpw
	
	// we really should clear more parts of cg here and stop sounds
	cg.v_dmg_time = 0;
	cg.v_noFireTime = 0;
	cg.v_fireTime = 0;

	cg.filtercams = atoi( CG_ConfigString( CS_FILTERCAMS ) ) ? qtrue : qfalse;

	CG_ChargeTimesChanged();

	CG_ParseFireteams();

	CG_ParseOIDInfos();

	CG_InitPM();

	CG_ParseSpawns();

	CG_ParseTagConnects();

	trap_Cvar_Set("cg_thirdPerson", "0");
	/* Qagame recreates its negotiated state on a map restart, while cgame
	 * stays loaded. Restore the native handshake just as the original
	 * session below requests its state again. Demo playback sends neither. */
	NITMOD_AdvertiseCapabilities();
	if(NITMOD_UsesOriginalProtocol()) {
		trap_Cvar_Set("cg_spawnTimer_set", "0");
		trap_Cvar_Set("cg_spawnTimer_period", "0");
		NITMOD_BeginOriginalSession();
	}
}
// NERVE - SMF


#define MAX_VOICEFILES		8

// TAT - 10/28/2002 we've got some really big VO files now
#define MAX_VOICEFILESIZE	32768
#define MAX_VOICECHATS		272
// TAT - NOTE: If we're worried about space - do we really need 96 possible sounds for any one chat?
//			I think this is used to allow multiple sound clips for one command, so do we need 96 available selection sounds?
#define MAX_VOICESOUNDS		32

#define MAX_CHATSIZE		64
#define MAX_HEADMODELS		64

typedef struct voiceChat_s
{
	char id[64];
	int numSounds;
	sfxHandle_t sounds[MAX_VOICESOUNDS];
	char chats[MAX_VOICESOUNDS][MAX_CHATSIZE];
	qhandle_t	sprite[MAX_VOICESOUNDS];		// DHM - Nerve
} voiceChat_t;

typedef struct voiceChatList_s
{
	char name[64];
	int gender;
	int numVoiceChats;
	voiceChat_t voiceChats[MAX_VOICECHATS];
} voiceChatList_t;

typedef struct headModelVoiceChat_s
{
	char headmodel[64];
	int voiceChatNum;
} headModelVoiceChat_t;

voiceChatList_t voiceChatLists[MAX_VOICEFILES];
headModelVoiceChat_t headModelVoiceChat[MAX_HEADMODELS];

/*
=================
CG_ParseVoiceChats
=================
*/
int CG_ParseVoiceChats( const char *filename, voiceChatList_t *voiceChatList, int maxVoiceChats ) {
	int	len, i;
	int	current = 0;
	fileHandle_t f;
	char buf[MAX_VOICEFILESIZE];
	char **p, *ptr;
	char *token;
	voiceChat_t *voiceChats;
	qboolean compress;

	compress = qtrue;
	if( cg_buildScript.integer ) {
		compress = qfalse;
	}

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( !f ) {
		trap_Print( va( S_COLOR_RED "voice chat file not found: %s\n", filename ) );
		return qfalse;
	}
	if ( len >= MAX_VOICEFILESIZE ) {
		trap_Print( va( S_COLOR_RED "voice chat file too large: %s is %i, max allowed is %i", filename, len, MAX_VOICEFILESIZE ) );
		trap_FS_FCloseFile( f );
		return qfalse;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	ptr = buf;
	p = &ptr;

	Com_sprintf(voiceChatList->name, sizeof(voiceChatList->name), "%s", filename);
	voiceChats = voiceChatList->voiceChats;
	for ( i = 0; i < maxVoiceChats; i++ ) {
		voiceChats[i].id[0] = 0;
	}
	token = COM_ParseExt(p, qtrue);
	if (!token || token[0] == 0) {
		return qtrue;
	}
	if (!Q_stricmp(token, "female")) {
		voiceChatList->gender = GENDER_FEMALE;
	}
	else if (!Q_stricmp(token, "male")) {
		voiceChatList->gender = GENDER_MALE;
	}
	else if (!Q_stricmp(token, "neuter")) {
		voiceChatList->gender = GENDER_NEUTER;
	}
	else {
		trap_Print( va( S_COLOR_RED "expected gender not found in voice chat file: %s\n", filename ) );
		return qfalse;
	}

	// Gordon: setting before call so we can load multiple files into one list
	// TAT - 10/28/2002 - if you really want to be able to load multiple files, you should take out the loop
	//		above that clears out all the commands "voiceChats[i].id[0] = 0;"
	//		We don't even want the MP voice chats in SP, so no need anyway
	voiceChatList->numVoiceChats = 0;
	while ( 1 ) {
		token = COM_ParseExt(p, qtrue);
		if (!token || token[0] == 0) {
			return qtrue;
		}

		Com_sprintf(voiceChats[voiceChatList->numVoiceChats].id, sizeof( voiceChats[voiceChatList->numVoiceChats].id ), "%s", token);
		token = COM_ParseExt(p, qtrue);
		if (Q_stricmp(token, "{")) {
			trap_Print( va( S_COLOR_RED "expected { found %s in voice chat file: %s\n", token, filename ) );
			return qfalse;
		}
		voiceChats[voiceChatList->numVoiceChats].numSounds = 0;
		current = voiceChats[voiceChatList->numVoiceChats].numSounds;

		while(1) {
			token = COM_ParseExt(p, qtrue);
			if (!token || token[0] == 0) {
				return qtrue;
			}
			if (!Q_stricmp(token, "}"))
				break;
			voiceChats[voiceChatList->numVoiceChats].sounds[current] = trap_S_RegisterSound( token, compress );
			token = COM_ParseExt(p, qtrue);
			if (!token || token[0] == 0) {
				return qtrue;
			}
			Com_sprintf(voiceChats[voiceChatList->numVoiceChats].chats[current], MAX_CHATSIZE, "%s", token);

			// DHM - Nerve :: Specify sprite shader to show above player's head
			token = COM_ParseExt(p, qfalse);
			if (!Q_stricmp(token, "}") || !token || token[0] == 0) {
				voiceChats[voiceChatList->numVoiceChats].sprite[current] = trap_R_RegisterShader( "sprites/voiceChat" );
				COM_RestoreParseSession( p );
			}
			else {
				voiceChats[voiceChatList->numVoiceChats].sprite[current] = trap_R_RegisterShader( token );
				if ( voiceChats[voiceChatList->numVoiceChats].sprite[current] == 0 )
					voiceChats[voiceChatList->numVoiceChats].sprite[current] = trap_R_RegisterShader( "sprites/voiceChat" );
			}
			// dhm - end

			voiceChats[voiceChatList->numVoiceChats].numSounds++;
			current = voiceChats[voiceChatList->numVoiceChats].numSounds;

			if (voiceChats[voiceChatList->numVoiceChats].numSounds >= MAX_VOICESOUNDS)
				break;
		}

		voiceChatList->numVoiceChats++;
		if (voiceChatList->numVoiceChats >= maxVoiceChats)
			return qtrue;
	}
	return qtrue;
}

/*
=================
CG_LoadVoiceChats
=================
*/
void CG_LoadVoiceChats( void ) {
	int size;

	size = trap_MemoryRemaining();
	voiceChatLists[0].numVoiceChats = 0;
	voiceChatLists[1].numVoiceChats = 0;

	CG_ParseVoiceChats( "scripts/wm_axis_chat.voice", &voiceChatLists[0], MAX_VOICECHATS );
	CG_ParseVoiceChats( "scripts/wm_allies_chat.voice", &voiceChatLists[1], MAX_VOICECHATS );

	CG_Printf("voice chat memory size = %d\n", size - trap_MemoryRemaining());
}

/*
=================
CG_HeadModelVoiceChats
=================
*/
int CG_HeadModelVoiceChats( char *filename ) {
	int	len, i;
	fileHandle_t f;
	char buf[MAX_VOICEFILESIZE];
	char **p, *ptr;
	char *token;

	len = trap_FS_FOpenFile( filename, &f, FS_READ );
	if ( !f ) {
		trap_Print( va( "voice chat file not found: %s\n", filename ) );
		return -1;
	}
	if ( len >= MAX_VOICEFILESIZE ) {
		trap_Print( va( S_COLOR_RED "voice chat file too large: %s is %i, max allowed is %i", filename, len, MAX_VOICEFILESIZE ) );
		trap_FS_FCloseFile( f );
		return -1;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	ptr = buf;
	p = &ptr;

	token = COM_ParseExt(p, qtrue);
	if (!token || token[0] == 0) {
		return -1;
	}

	for ( i = 0; i < MAX_VOICEFILES; i++ ) {
		if ( !Q_stricmp(token, voiceChatLists[i].name) ) {
			return i;
		}
	}

	//FIXME: maybe try to load the .voice file which name is stored in token?

	return -1;
}


/*
=================
CG_GetVoiceChat
=================
*/
int CG_GetVoiceChat( voiceChatList_t *voiceChatList, const char *id, sfxHandle_t *snd, qhandle_t *sprite, char **chat, float selection) {
	int i, rnd;

	for ( i = 0; i < voiceChatList->numVoiceChats; i++ ) {
		if ( !Q_stricmp( id, voiceChatList->voiceChats[i].id ) ) {
			if( voiceChatList->voiceChats[i].numSounds <= 0 ||
				!(selection >= 0.0f && selection <= 1.0f) ) return qfalse;
			rnd = selection * voiceChatList->voiceChats[i].numSounds;
			/* Endpoint rounding must not index past the variant arrays. */
			if( rnd >= voiceChatList->voiceChats[i].numSounds ) rnd = voiceChatList->voiceChats[i].numSounds - 1;
			*snd = voiceChatList->voiceChats[i].sounds[rnd];
			*sprite = voiceChatList->voiceChats[i].sprite[rnd];
			*chat = voiceChatList->voiceChats[i].chats[rnd];
			return qtrue;
		}
	}
	return qfalse;
}

/*
=================
CG_VoiceChatListForClient
=================
*/
voiceChatList_t *CG_VoiceChatListForClient( int clientNum ) {
	if ( cgs.clientinfo[ clientNum ].team == TEAM_AXIS ) {
		return &voiceChatLists[0];
	} else {
		return &voiceChatLists[1];
	}
}

#define MAX_VOICECHATBUFFER		32

typedef struct bufferedVoiceChat_s
{
	int clientNum;
	sfxHandle_t snd;
	qhandle_t	sprite;
	int voiceOnly;
	char cmd[MAX_SAY_TEXT];
	char message[MAX_SAY_TEXT];
	vec3_t origin;			// NERVE - SMF
} bufferedVoiceChat_t;

bufferedVoiceChat_t voiceChatBuffer[MAX_VOICECHATBUFFER];

/*
=================
CG_PlayVoiceChat
=================
*/
void CG_PlayVoiceChat( bufferedVoiceChat_t *vchat ) {
	// if we are going into the intermission, don't start any voices
/*	// NERVE - SMF - don't do this in wolfMP
	if ( cg.intermissionStarted ) {
		return;
	}
*/

	if ( !cg_noVoiceChats.integer ) {
		trap_S_StartLocalSound( vchat->snd, CHAN_VOICE);

		// Arnout: don't show icons for the HQ (clientnum -1)
		if( vchat->clientNum != -1 ) {
			// DHM - Nerve :: Show icon above head
			if ( vchat->clientNum == cg.snap->ps.clientNum ) {
				cg.predictedPlayerEntity.voiceChatSprite = vchat->sprite;
				if ( vchat->sprite == cgs.media.voiceChatShader )
					cg.predictedPlayerEntity.voiceChatSpriteTime = cg.time + cg_voiceSpriteTime.integer;
				else
					cg.predictedPlayerEntity.voiceChatSpriteTime = cg.time + cg_voiceSpriteTime.integer*2;
			} else {
				cg_entities[ vchat->clientNum ].voiceChatSprite = vchat->sprite;
				VectorCopy( vchat->origin, cg_entities[ vchat->clientNum ].lerpOrigin );			// NERVE - SMF
				if ( vchat->sprite == cgs.media.voiceChatShader )
					cg_entities[ vchat->clientNum ].voiceChatSpriteTime = cg.time + cg_voiceSpriteTime.integer;
				else
					cg_entities[ vchat->clientNum ].voiceChatSpriteTime = cg.time + cg_voiceSpriteTime.integer*2;
			}
			// dhm - end
		}

	}
	if (!vchat->voiceOnly && !cg_noVoiceText.integer) {
		CG_AddToTeamChat( vchat->message, vchat->clientNum );
		CG_Printf( "[skipnotify]: %s\n", vchat->message ); // JPW NERVE
		CG_NitmodLogText(va("%s\n", vchat->message));
	}
	voiceChatBuffer[cg.voiceChatBufferOut].snd = 0;
}

/*
=====================
CG_PlayBufferedVoieChats
=====================
*/
void CG_PlayBufferedVoiceChats( void ) {
	if ( cg.voiceChatTime < cg.time ) {
		if (cg.voiceChatBufferOut != cg.voiceChatBufferIn && voiceChatBuffer[cg.voiceChatBufferOut].snd) {
			//
			CG_PlayVoiceChat(&voiceChatBuffer[cg.voiceChatBufferOut]);
			//
			cg.voiceChatBufferOut = (cg.voiceChatBufferOut + 1) % MAX_VOICECHATBUFFER;
			cg.voiceChatTime = cg.time + 1000;
		}
	}
}

/*
=====================
CG_AddBufferedVoiceChat
=====================
*/
void CG_AddBufferedVoiceChat( bufferedVoiceChat_t *vchat ) {
// JPW NERVE new system doesn't buffer but overwrites vchats FIXME put this on a cvar to choose which to use
	memcpy(&voiceChatBuffer[0],vchat,sizeof(bufferedVoiceChat_t));
	cg.voiceChatBufferIn = 0;
	CG_PlayVoiceChat(&voiceChatBuffer[0]);
}

/*
=================
CG_VoiceChatLocal
=================
*/
void CG_VoiceChatLocal( int mode, qboolean voiceOnly, int clientNum, int color, const char *cmd, vec3_t origin, float selection ) {
	char *chat;
	voiceChatList_t *voiceChatList;
	clientInfo_t *ci;
	sfxHandle_t snd;
	qhandle_t	sprite;
	bufferedVoiceChat_t vchat;
	char location[MAX_SAY_TEXT];
	const char *loc = " ";

/*	// NERVE - SMF - don't do this in wolfMP
	// if we are going into the intermission, don't start any voices
	if ( cg.intermissionStarted ) {
		return;
	}
*/

	if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		clientNum = 0;
	}
	ci = &cgs.clientinfo[ clientNum ];

	cgs.currentVoiceClient = clientNum;

	voiceChatList = CG_VoiceChatListForClient( clientNum );

	if ( CG_GetVoiceChat( voiceChatList, cmd, &snd, &sprite, &chat, selection ) ) {
		//
		if ( mode == SAY_TEAM || !cg_teamChatsOnly.integer ) {
			vchat.clientNum = clientNum;
			vchat.snd = snd;
			vchat.sprite = sprite;
			vchat.voiceOnly = voiceOnly;
			VectorCopy( origin, vchat.origin );		// NERVE - SMF
			Q_strncpyz(vchat.cmd, cmd, sizeof(vchat.cmd));

			if( mode != SAY_ALL ) {
				CG_NitmodLocationText(location, sizeof(location), origin, 2);
				loc = location;
			}

			if( mode == SAY_TEAM ) {
				Com_sprintf(vchat.message, sizeof(vchat.message), "(%s^7)^3(%s)^7:^%c%s",
					ci->name, loc, color, CG_TranslateString( chat ) );
			} else if( mode == SAY_BUDDY ) {
				Com_sprintf(vchat.message, sizeof(vchat.message), "<%s^7>%c%c<%s>: %c%c%s",
					ci->name, Q_COLOR_ESCAPE, COLOR_YELLOW, loc, Q_COLOR_ESCAPE, color, CG_TranslateString( chat ) );
			} else {
				Com_sprintf(vchat.message, sizeof(vchat.message), "%s%c%c: %c%c%s", 
					ci->name, Q_COLOR_ESCAPE, COLOR_YELLOW, Q_COLOR_ESCAPE, color, CG_TranslateString( chat ) );
			}
			CG_AddBufferedVoiceChat(&vchat);
		}
	}
}

/*
=================
CG_VoiceChat
=================
*/
void CG_VoiceChat( int mode ) {
	char cmd[MAX_SAY_TEXT];
	int clientNum, color;
	qboolean voiceOnly;
	vec3_t origin = {0,0,0};			// NERVE - SMF

	voiceOnly = atoi(CG_Argv(1));
	clientNum = atoi(CG_Argv(2));
	color = atoi(CG_Argv(3));

	if( mode != SAY_ALL ) {
		// NERVE - SMF - added origin
		origin[0] = atoi(CG_Argv(5));
		origin[1] = atoi(CG_Argv(6));
		origin[2] = atoi(CG_Argv(7));
	}

	trap_Argv(4, cmd, sizeof(cmd));

	if (cg_noTaunt.integer != 0) {
		/* Native ET voice IDs are code-side protocol strings, not definitions
		 * to add to the original Nitmod asset header. */
		if (!strcmp(cmd, "kill_insult") || !strcmp(cmd, "taunt") ||
			!strcmp(cmd, "death_insult") || !strcmp(cmd, "kill_gauntlet") ||
			!strcmp(cmd, "praise")) {
			return;
		}
	}

	/* Original CG_VoiceChat: variant selector follows id for global chat,
	 * or the three coordinates for team/fireteam chat. Legacy messages
	 * without that field retain local selection. */
	CG_VoiceChatLocal( mode, voiceOnly, clientNum, color, cmd, origin,
		trap_Argc() > (mode == SAY_ALL ? 5 : 8) ?
		(float)atof(CG_Argv(mode == SAY_ALL ? 5 : 8)) : random() );
}
// -NERVE - SMF

/*
=================
CG_RemoveChatEscapeChar
=================
*/
static void CG_RemoveChatEscapeChar( char *text ) {
	int i, l;

	l = 0;
	for ( i = 0; text[i]; i++ ) {
		if (text[i] == '\x19')
			continue;
		text[l++] = text[i];
	}
	text[l] = '\0';
}

/*
=================
CG_LocalizeServerCommand

NERVE - SMF - localize string sent from server

- localization is ON by default.
- use [lof] in string to turn OFF
- use [lon] in string to turn back ON
=================
*/
const char* CG_LocalizeServerCommand( const char *buf ) {
	static char token[MAX_TOKEN_CHARS];
	char temp[MAX_TOKEN_CHARS];
	qboolean togloc = qtrue;
	const char *s;
	int i, prev;

	memset( token, 0, sizeof( token ) );
	s = buf;
	prev = 0;

	for ( i = 0; *s; i++, s++ ) {
    // TTimo:
    // line was: if ( *s == '[' && !Q_strncmp( s, "[lon]", 5 ) || !Q_strncmp( s, "[lof]", 5 ) ) {
    // || prevails on &&, gcc warning was 'suggest parentheses around && within ||'
    // modified to the correct behaviour
		if ( *s == '[' && ( !Q_strncmp( s, "[lon]", 5 ) || !Q_strncmp( s, "[lof]", 5 ) ) ) {

			if ( togloc ) {
				memset( temp, 0, sizeof( temp ) );
				strncpy( temp, buf + prev, i - prev );
				strcat( token, CG_TranslateString( temp ) );
			}
			else {
				strncat( token, buf + prev, i - prev );
			}

			if ( s[3] == 'n' )
				togloc = qtrue;
			else
				togloc = qfalse;

			i += 5;
			s += 5;
			prev = i;
		}
	}

	if ( togloc ) {
		memset( temp, 0, sizeof( temp ) );
		strncpy( temp, buf + prev, i - prev );
		strcat( token, CG_TranslateString( temp ) );
	}
	else {
		strncat( token, buf + prev, i - prev );
	}

	return token;
}
// -NERVE - SMF


// OSP
static qboolean CG_NitmodStatsArg( int *index, int *value ) {
	if( !index || !value || *index < 0 || *index >= trap_Argc() ||
		!NITMOD_ParseProtocolSigned( CG_Argv( *index ), value ) ) {
		return qfalse;
	}
	++*index;
	return qtrue;
}

/* Preflight the shared gstats/wstats record before either presentation path
 * mutates client skill points or cached display rows. */
static qboolean CG_NitmodValidateWeaponStatsTuple( int *clientOut ) {
	int index = 1;
	int client, rounds, weaponMask, skillMask;
	int weapon, skill, value;
	unsigned int validWeapons = 0, validSkills = 0;
	qboolean hasStats = qfalse;

	if( !CG_NitmodStatsArg( &index, &client ) ||
		!CG_NitmodStatsArg( &index, &rounds ) ||
		!CG_NitmodStatsArg( &index, &weaponMask ) ||
		client < 0 || client >= MAX_CLIENTS || rounds < 0 || weaponMask < 0 ) {
		return qfalse;
	}
	for( weapon = WS_KNIFE; weapon < NITMOD_WeaponStatCount(); ++weapon )
		validWeapons |= 1u << weapon;
	if( (unsigned int)weaponMask & ~validWeapons ) return qfalse;
	for( weapon = WS_KNIFE; weapon < NITMOD_WeaponStatCount(); ++weapon ) {
		int hits, shots, kills, deaths, headshots;
		if( !( weaponMask & ( 1 << weapon ) ) ) continue;
		if( !CG_NitmodStatsArg( &index, &hits ) ||
			!CG_NitmodStatsArg( &index, &shots ) ||
			!CG_NitmodStatsArg( &index, &kills ) ||
			!CG_NitmodStatsArg( &index, &deaths ) ||
			!CG_NitmodStatsArg( &index, &headshots ) || hits < 0 || shots < 0 ||
			kills < 0 || deaths < 0 || headshots < 0 ) return qfalse;
		if( hits || shots || kills || deaths ) hasStats = qtrue;
	}
	if( weaponMask && hasStats ) {
		int damageGiven, damageReceived, teamDamage;
		if( !CG_NitmodStatsArg( &index, &damageGiven ) ||
			!CG_NitmodStatsArg( &index, &damageReceived ) ||
			!CG_NitmodStatsArg( &index, &teamDamage ) || damageGiven < 0 ||
			damageReceived < 0 || teamDamage < 0 ) return qfalse;
	}
	if( !CG_NitmodStatsArg( &index, &skillMask ) || skillMask < 0 ) return qfalse;
	for( skill = SK_BATTLE_SENSE; skill < SK_NUM_SKILLS; ++skill )
		validSkills |= 1u << skill;
	if( (unsigned int)skillMask & ~validSkills ) return qfalse;
	for( skill = SK_BATTLE_SENSE; skill < SK_NUM_SKILLS; ++skill ) {
		if( ( skillMask & ( 1 << skill ) ) &&
			( !CG_NitmodStatsArg( &index, &value ) || value < 0 ) ) return qfalse;
	}
	if( index != trap_Argc() ) return qfalse;
	if( clientOut ) *clientOut = client;
	return qtrue;
}

void CG_wstatsParse_cmd( void ) {
	if( cg.showStats ) {
		if(cg.statsWindow == NULL
		  || cg.statsWindow->id != WID_STATS
		  || cg.statsWindow->inuse == qfalse
		) {
			CG_createStatsWindow();
		} else if(cg.statsWindow->state == WSTATE_SHUTDOWN) {
			cg.statsWindow->state = WSTATE_START;
			cg.statsWindow->time = trap_Milliseconds();
		}

		if(cg.statsWindow == NULL) {
			cg.showStats = qfalse;
		} else {
			cg.statsWindow->effects |= WFX_TEXTSIZING;
			cg.statsWindow->lineCount = 0;
			cg.windowCurrent = cg.statsWindow;
			CG_parseWeaponStats_cmd(CG_printWindow);
		}
	}
}

void CG_topshotsParse_cmd(qboolean doBest)
{
	int iArg = 1;
	int iWeap;
	topshotStats_t next;
	topshotStats_t *ts = &next;
	(void)doBest;

	memset(ts, 0, sizeof(*ts));
	if( !CG_NitmodStatsArg( &iArg, &iWeap ) ) return;
	while(iWeap) {
		int cnum, hits, atts, kills, deaths;
		float acc;
		char name[32];
		if( iWeap < 1 || iWeap > NITMOD_WeaponStatCount() ||
			!CG_NitmodStatsArg( &iArg, &cnum ) ||
			!CG_NitmodStatsArg( &iArg, &hits ) ||
			!CG_NitmodStatsArg( &iArg, &atts ) ||
			!CG_NitmodStatsArg( &iArg, &kills ) ||
			!CG_NitmodStatsArg( &iArg, &deaths ) ||
			cnum < 0 || cnum >= MAX_CLIENTS || hits < 0 || atts < 0 ||
			kills < 0 || deaths < 0 ) return;
		acc = (atts > 0) ? (float)(100.0 * hits / atts) : 0.0f;

		if(ts->cWeapons < NITMOD_WeaponStatCount() * 2) {
			BG_cleanName(cgs.clientinfo[cnum].name, name, 17, qfalse);
			Q_strncpyz(ts->strWS[ts->cWeapons++],
						va("%-12s %5.1f %4d/%-4d %5d  %s",
															NITMOD_WeaponStatName(iWeap-1),
															acc, hits, atts,
															kills,
															name),
						sizeof(ts->strWS[0]));
		}

		if( !CG_NitmodStatsArg( &iArg, &iWeap ) ) return;
	}
	if(iArg != trap_Argc()) return;
	cgs.topshots = next;
}

void CG_ParseWeaponStats( void ) {
	int arg = 1, shots, hits;
	if( trap_Argc() != 3 || !CG_NitmodStatsArg( &arg, &shots ) ||
		!CG_NitmodStatsArg( &arg, &hits ) || shots < 0 || hits < 0 ) return;
	cgs.ccWeaponShots = shots;
	cgs.ccWeaponHits = hits;
}

void CG_ParsePortalPos( void ) {
	int i, values[8];
	/* Original CG_ParsePortalPos (z5) has the same eight integer fields.
	 * Parse atomically: ccPortalEnt is later used to index cg_entities. */
	if(trap_Argc() != 9) return;
	for(i = 0; i < 8; ++i)
		if(!NITMOD_ParseProtocolSigned(CG_Argv(i + 1), &values[i])) return;
	if(values[0] < -1 || values[7] < -1 || values[7] >= MAX_GENTITIES) return;
	cgs.ccCurrentCamObjective = values[0];
	cgs.ccPortalEnt = values[7];
	for(i = 0; i < 3; ++i) {
		cgs.ccPortalPos[i] = (float)values[i + 1];
		cgs.ccPortalAngles[i] = (float)values[i + 4];
	}
}


// Cached stats
void CG_parseWeaponStatsGS_cmd(void)
{
	clientInfo_t *ci;
	gameStats_t *gs = &cgs.gamestats;
	int i, iArg = 1;
	int nClientID;
	if( !CG_NitmodValidateWeaponStatsTuple( &nClientID ) ) return;
	++iArg;
	int nRounds = atoi(CG_Argv(iArg++));
	int weaponMask = atoi(CG_Argv(iArg++));
	int skillMask, xp = 0;

	gs->cWeapons = 0;
	gs->cSkills = 0;
	gs->fHasStats = qfalse;

	gs->nClientID = nClientID;
	gs->nRounds = nRounds;

	ci = &cgs.clientinfo[nClientID];

//	Q_strncpyz(strName, ci->name, sizeof(strName));
//	BG_cleanName(cgs.clientinfo[gs->nClientID].name, strName, sizeof(strName), qfalse);

	if(weaponMask != 0) {
		char strName[MAX_STRING_CHARS];

		for(i=WS_KNIFE; i<NITMOD_WeaponStatCount(); i++) {
			if(weaponMask & (1 << i)) {
				int nHits = atoi(CG_Argv(iArg++));
				int nShots = atoi(CG_Argv(iArg++));
				int nKills = atoi(CG_Argv(iArg++));
				int nDeaths = atoi(CG_Argv(iArg++));
				int nHeadshots = atoi(CG_Argv(iArg++));

				Q_strncpyz(strName, va("%-12s  ", NITMOD_WeaponStatName(i)), sizeof(strName));
				if(nShots > 0 || nHits > 0) {
					Q_strcat(strName, sizeof(strName), va("%5.1f %4d/%-4d ",
														((nShots == 0) ? 0.0 : (float)(nHits*100.0/(float)nShots)),
														nHits, nShots));
				} else {
					Q_strcat(strName, sizeof(strName), va("                "));
				}

				Q_strncpyz(gs->strWS[gs->cWeapons++],
						   va("%s%5d %6d%s", strName, nKills, nDeaths, (NITMOD_WeaponStatHasHeadshots(i) ? va(" %9d", nHeadshots) : "")),
						   sizeof(gs->strWS[0]));

				if(nShots > 0 || nHits > 0 || nKills > 0 || nDeaths) {
					gs->fHasStats = qtrue;
				}
			}
		}

		if(gs->fHasStats) {
			int dmg_given = atoi(CG_Argv(iArg++));
			int dmg_rcvd  = atoi(CG_Argv(iArg++));
			int team_dmg  = atoi(CG_Argv(iArg++));

			Q_strncpyz(gs->strExtra[0], va("Damage Given: %-6d  Team Damage: %d", dmg_given, team_dmg), sizeof(gs->strExtra[0]));
			Q_strncpyz(gs->strExtra[1], va("Damage Recvd: %d", dmg_rcvd), sizeof(gs->strExtra[0]));
		}
	}

	// Derive XP from individual skill XP
	skillMask = atoi(CG_Argv(iArg++));
	for(i=SK_BATTLE_SENSE; i<SK_NUM_SKILLS; i++) {
		if(skillMask & (1 << i)) {
			ci->skillpoints[i] = atoi(CG_Argv(iArg++));
			xp += ci->skillpoints[i];
		}
	}

	Q_strncpyz(gs->strRank, va("%-13s %d", NITMOD_ClientRankName(ci->team, ci->rank), xp), sizeof(gs->strRank));

	if(skillMask != 0) {
		char *str;

		for(i=SK_BATTLE_SENSE; i<SK_NUM_SKILLS; i++) {

			if((skillMask & (1 << i)) == 0) {
				continue;
			}

			int level = NITMOD_UsesOriginalProtocol() ? ci->nitmodSkillLevels[i] : ci->skill[i];
			int threshold = NITMOD_ClientSkillNextThreshold(i, level);
			if(threshold >= 0) {
				str = va("%4d/%-4d", ci->skillpoints[i], threshold);
			} else {
				str = va("%d", ci->skillpoints[i]);
			}

			if(cgs.gametype == GT_WOLF_CAMPAIGN) {
				Q_strncpyz(gs->strSkillz[gs->cSkills++], va("%-15s %3d %s %12d", skillNames[i], level, str, ci->medals[i]), sizeof(gs->strSkillz[0]));
			} else {
				Q_strncpyz(gs->strSkillz[gs->cSkills++], va("%-15s %3d %s", skillNames[i], level, str),	sizeof(gs->strSkillz[0]));
			}
		}
	}
}


// Client-side stat presentation
void CG_parseWeaponStats_cmd(void (txt_dump)(char *))
{
	clientInfo_t *ci;
	qboolean fFull = (txt_dump != CG_printWindow);
	qboolean fHasStats = qfalse;
	char strName[MAX_STRING_CHARS];
	int atts, deaths, dmg_given, dmg_rcvd, hits, kills, team_dmg, headshots;
	unsigned int i, iArg = 1;
	unsigned int nClient;
	int checkedClient;
	if( !txt_dump || !CG_NitmodValidateWeaponStatsTuple( &checkedClient ) ) return;
	nClient = (unsigned int)checkedClient;
	++iArg;
	unsigned int nRounds = atoi(CG_Argv(iArg++));
	unsigned int dwWeaponMask = atoi(CG_Argv(iArg++));
	unsigned int dwSkillPointMask, xp = 0;

	ci = &cgs.clientinfo[nClient];

	Q_strncpyz(strName, ci->name, sizeof(strName));
	BG_cleanName(cgs.clientinfo[nClient].name, strName, sizeof(strName), qfalse);
	txt_dump(va("^7Overall stats for: ^3%s ^7(^2%d^7 Round%s)\n\n", strName, nRounds, ((nRounds != 1) ? "s" : "")));
//	txt_dump(va("^7Overall stats for: ^3%s\n\n", strName));

	if(fFull) {
		txt_dump(     "Weapon     Acrcy Hits/Atts Kills Deaths Headshots\n");
		txt_dump(     "-------------------------------------------------\n");
	} else {
		txt_dump(     "Weapon     Acrcy Hits/Atts Kll Dth HS\n");
		//txt_dump(     "-------------------------------------\n");
		txt_dump(     "\n");
	}

	if(!dwWeaponMask) {
		txt_dump("^3No weapon info available.\n");
	} else {
		for(i=WS_KNIFE; i<NITMOD_WeaponStatCount(); i++) {
			if(dwWeaponMask & (1 << i)) {
				hits = atoi(CG_Argv(iArg++));
				atts = atoi(CG_Argv(iArg++));
				kills = atoi(CG_Argv(iArg++));
				deaths = atoi(CG_Argv(iArg++));
				headshots = atoi(CG_Argv(iArg++));

				Q_strncpyz(strName, va("^3%-9s: ", NITMOD_WeaponStatName(i)), sizeof(strName));
				if(atts > 0 || hits > 0) {
					fHasStats = qtrue;
					Q_strcat(strName, sizeof(strName), va("^7%5.1f ^5%4d/%-4d ",
														((atts == 0) ? 0.0 : (float)(hits*100.0/(float)atts)),
														hits, atts));
				} else {
					Q_strcat(strName, sizeof(strName), va("                "));
					if(kills > 0 || deaths > 0) fHasStats = qtrue;
				}

				if(fFull)
					txt_dump(va("%s^2%5d ^1%6d%s\n", strName, kills, deaths, (NITMOD_WeaponStatHasHeadshots(i) ? va(" ^3%9d", headshots) : "")));
				else
					txt_dump(va("%s^2%3d ^1%3d%s\n", strName, kills, deaths, (NITMOD_WeaponStatHasHeadshots(i) ? va(" ^3%2d", headshots) : "")));
			}
		}

		if(fHasStats) {
			dmg_given = atoi(CG_Argv(iArg++));
			dmg_rcvd  = atoi(CG_Argv(iArg++));
			team_dmg  = atoi(CG_Argv(iArg++));

			if(!fFull) {
				txt_dump("\n\n");
			}

			txt_dump(va("\n^3Damage Given: ^7%-6d  ^3Team Damage: ^7%d\n", dmg_given, team_dmg));
			txt_dump(va(  "^3Damage Recvd: ^7%d\n", dmg_rcvd));
		}
	}

	if(!fFull) {
		txt_dump("\n\n\n");
	}

	// Derive XP from individual skill XP
	dwSkillPointMask = atoi(CG_Argv(iArg++));
	for(i=SK_BATTLE_SENSE; i<SK_NUM_SKILLS; i++) {
		if(dwSkillPointMask & (1 << i)) {
			ci->skillpoints[i] = atoi(CG_Argv(iArg++));
			xp += ci->skillpoints[i];
		}
	}

	txt_dump(va("\n^2Rank: ^7%s (%d XP)\n", NITMOD_ClientRankName(ci->team, ci->rank), xp));

	if(!fFull) {
		txt_dump("\n\n\n");
	}

	// Medals only in campaign mode
	txt_dump(    va("Skills         Level/Points%s\n", ((cgs.gametype == GT_WOLF_CAMPAIGN) ? "  Medals" : "")));
	if(fFull) {
		txt_dump(va("---------------------------%s\n", ((cgs.gametype == GT_WOLF_CAMPAIGN) ? "--------" : "")));
	} else {
		txt_dump("\n");
	}

	if(dwSkillPointMask == 0) {
		txt_dump("^3No skills acquired!\n");
	} else {
		char *str;

		for(i=SK_BATTLE_SENSE; i<SK_NUM_SKILLS; i++) {

			if((dwSkillPointMask & (1 << i)) == 0) {
				continue;
			}

			int level = NITMOD_UsesOriginalProtocol() ? ci->nitmodSkillLevels[i] : ci->skill[i];
			int threshold = NITMOD_ClientSkillNextThreshold(i, level);
			if(threshold >= 0) {
				str = va("%d (%d/%d)", level, ci->skillpoints[i], threshold);
			} else {
				str = va("%d (%d)", level, ci->skillpoints[i]);
			}

			if(cgs.gametype == GT_WOLF_CAMPAIGN) {
				txt_dump(va("%-14s ^3%-12s  ^2%6d\n", skillNames[i], str, ci->medals[i]));
			} else {
				txt_dump(va("%-14s ^3%-12s\n", skillNames[i], str));
			}
		}
	}
}

void CG_parseBestShotsStats_cmd(qboolean doTop, void (txt_dump)(char *))
{
	int iArg = 1;
	qboolean fFull = (txt_dump != CG_printWindow);

	int iWeap;
	if(!txt_dump || !CG_NitmodStatsArg(&iArg, &iWeap)) return;
	if (!iWeap) {
		txt_dump(va("^3No qualifying %sshot info available.\n", ((doTop) ? "top" : "bottom")));
		return;
	}

	txt_dump(va("^2%s Match Accuracies:\n", (doTop) ? "BEST" : "WORST"));
	if(fFull) {
		txt_dump(  "\n^3WP   Acrcy Hits/Atts Kills Deaths\n");
		txt_dump(    "-------------------------------------------------------------\n");
	} else {
		txt_dump(    "^3WP   Acrcy Hits/Atts Kll Dth\n");
	//	txt_dump(    "-------------------------------------------\n");
		txt_dump(    "\n");
	}

	while(iWeap) {
		int cnum, hits, atts, kills, deaths;
		if(iWeap < 1 || iWeap > NITMOD_WeaponStatCount() ||
		   !CG_NitmodStatsArg(&iArg, &cnum) ||
		   !CG_NitmodStatsArg(&iArg, &hits) ||
		   !CG_NitmodStatsArg(&iArg, &atts) ||
		   !CG_NitmodStatsArg(&iArg, &kills) ||
		   !CG_NitmodStatsArg(&iArg, &deaths) ||
		   cnum < 0 || cnum >= MAX_CLIENTS) return;
		float acc = (atts > 0) ? (float)(100.0 * hits / atts) : 0.0;
		char name[32];

		if(fFull) {
			BG_cleanName(cgs.clientinfo[cnum].name, name, 30, qfalse);
			txt_dump(va("^3%s ^7%5.1f ^5%4d/%-4d ^2%5d ^1%6d ^7%s\n",
							NITMOD_WeaponStatCode(iWeap-1), acc, hits, atts, kills, deaths, name));
		} else {
			BG_cleanName(cgs.clientinfo[cnum].name, name, 12, qfalse);
			txt_dump(va("^3%s ^7%5.1f ^5%4d/%-4d ^2%3d ^1%3d ^7%s\n",
							NITMOD_WeaponStatCode(iWeap-1), acc, hits, atts, kills, deaths, name));
		}

		if(!CG_NitmodStatsArg(&iArg, &iWeap)) return;
	}
}

void CG_parseTopShotsStats_cmd(qboolean doTop, void (txt_dump)(char *))
{
	int i, iArg = 1;
	int cClients, iWeap, wBestAcc;
	if(!txt_dump || !CG_NitmodStatsArg(&iArg, &cClients) ||
	   !CG_NitmodStatsArg(&iArg, &iWeap) ||
	   !CG_NitmodStatsArg(&iArg, &wBestAcc) || cClients < 0 ||
	   cClients > MAX_CLIENTS || iWeap < 0 || iWeap >= NITMOD_WeaponStatCount()) return;

	txt_dump(va("Weapon accuracies for: ^3%s\n",
							NITMOD_WeaponStatName(iWeap)));

	txt_dump("\n^3  Acc Hits/Atts Kills Deaths\n");
	txt_dump(    "----------------------------------------------------------\n");

	if(!cClients) {
		txt_dump("NO QUALIFYING WEAPON INFO AVAILABLE.\n");
		return;
	}

	for (i = 0; i < cClients; i++) {
		int cnum, hits, atts, kills, deaths;
		if(!CG_NitmodStatsArg(&iArg, &cnum) ||
		   !CG_NitmodStatsArg(&iArg, &hits) ||
		   !CG_NitmodStatsArg(&iArg, &atts) ||
		   !CG_NitmodStatsArg(&iArg, &kills) ||
		   !CG_NitmodStatsArg(&iArg, &deaths) ||
		   cnum < 0 || cnum >= MAX_CLIENTS) return;
		float acc = (atts > 0) ? (float)(100.0 * hits / atts) : 0.0;
		const char* color = (((doTop)?acc:((float)wBestAcc) + 0.999) >= ((doTop)?wBestAcc:acc)) ? "^3" : "^7";
		char name[32];

		BG_cleanName(cgs.clientinfo[cnum].name, name, 30, qfalse);
		txt_dump( va("%s%5.1f ^5%4d/%-4d ^2%5d ^1%6d %s%s\n", color, acc, hits, atts, kills, deaths, color, name) );
	}
}

void CG_scores_cmd(void)
{
	const char *str = CG_Argv(1);

	CG_Printf("[skipnotify]%s", str);
	if(cgs.dumpStatsFile > 0) {
		char s[MAX_STRING_CHARS];

		BG_cleanName(str, s, sizeof(s), qtrue);
		trap_FS_Write(s, strlen(s), cgs.dumpStatsFile);
	}

	if(trap_Argc() > 2) {
		if(cgs.dumpStatsFile > 0) {
			qtime_t ct;

			trap_RealTime(&ct);
			str = va("\nStats recorded: %02d:%02d:%02d (%02d %s %d)\n\n\n",
									ct.tm_hour, ct.tm_min, ct.tm_sec,
									ct.tm_mday, aMonths[ct.tm_mon], 1900+ct.tm_year);

			trap_FS_Write(str, strlen(str), cgs.dumpStatsFile);
			
			CG_Printf("[cgnotify]\n^3>>> Stats recorded to: ^7%s\n\n", cgs.dumpStatsFileName);
			trap_FS_FCloseFile(cgs.dumpStatsFile);
			cgs.dumpStatsFile = 0;
		}
		cgs.dumpStatsTime = 0;
	}
}

void CG_printFile(char *str)
{
	CG_Printf("%s", str);
	if(cgs.dumpStatsFile > 0) {
		char s[MAX_STRING_CHARS];

		BG_cleanName(str, s, sizeof(s), qtrue);
		trap_FS_Write(s, strlen(s), cgs.dumpStatsFile);
	}
}

void CG_dumpStats(void)
{
	qtime_t ct;
	qboolean fDoScores = qfalse;
	const char *info = CG_ConfigString(CS_SERVERINFO);
	char *s = va("^3>>> %s: ^2%s\n\n", CG_TranslateString("Map"), Info_ValueForKey(info, "mapname"));

	trap_RealTime(&ct);
	// /me holds breath (using circular va() buffer)
	if(cgs.dumpStatsFile == 0) {
		fDoScores = qtrue;
		cgs.dumpStatsFileName = va("stats/%d.%02d.%02d/%02d%02d%02d.txt",
										1900+ct.tm_year, ct.tm_mon+1, ct.tm_mday,
										ct.tm_hour, ct.tm_min, ct.tm_sec);
	}

	if(cgs.dumpStatsFile != 0) trap_FS_FCloseFile(cgs.dumpStatsFile);
	trap_FS_FOpenFile(cgs.dumpStatsFileName, &cgs.dumpStatsFile, FS_APPEND);

	CG_printFile(s);
	CG_parseWeaponStats_cmd(CG_printFile);
	if(cgs.dumpStatsFile == 0) {
		CG_Printf("[cgnotify]\n^3>>> %s: %s\n\n", CG_TranslateString("Could not create logfile"), cgs.dumpStatsFileName);
	}

	// Daisy-chain to scores info
	//	-- we play a game here for a statsall dump:
	//		1. we still have more ws entries in the queue to parse 
	//		2. on the 1st ws entry, go ahead and send out the scores request
	//		3. we'll just continue to parse the remaining ws entries and dump them to the log
	//		   before the scores result would ever hit us.. thus, we still keep proper ordering :)
	if(fDoScores) trap_SendClientCommand("scores");
}
// -OSP


/*
=================
CG_ServerCommand

The string has been tokenized and can be retrieved with
Cmd_Argc() / Cmd_Argv()
=================
*/

void CG_ForceTapOut_f( void );

/* Original BG_ValidStatWeapon filters wire IDs before serializing triples.
 * Keep wire traversal separate from the native ET weapon array. */
static qboolean CG_NitmodStatWireWeapon( int weapon ) {
	if( weapon < 1 || weapon >= 52 || weapon == 17 || weapon == 32 ||
		weapon == 9 || weapon == 37 || weapon == 39 || weapon == 40 ) return qfalse;
	if( weapon >= 11 && weapon <= 28 && (0x202a3u & (1u << (weapon - 11))) ) return qfalse;
	return qtrue;
}

static qboolean CG_ParseAccuracyLog( void ) {
	playerStats_t next;
	int teams[MAX_OID_TRIGGERS] = { 0 };
	int i, weapon, index = 1, objectives;
	qboolean original = NITMOD_UsesOriginalProtocol();
	memset( &next, 0, sizeof( next ) );
	for( i = 0; i < (original ? 52 : WP_NUM_WEAPONS); i++ ) {
		weaponStats_t stats;
		if( original ? !CG_NitmodStatWireWeapon( i ) : !BG_ValidStatWeapon( i ) ) continue;
		if( !CG_NitmodStatsArg( &index, &stats.kills ) ||
			!CG_NitmodStatsArg( &index, &stats.killedby ) ||
			!CG_NitmodStatsArg( &index, &stats.teamkills ) ) return qfalse;
		weapon = original ? NITMOD_WeaponFromWire( i ) : i;
		/* Consume unsupported original weapons without corrupting WP_NONE. */
		if( weapon > WP_NONE && weapon < WP_NUM_WEAPONS ) next.weaponStats[weapon] = stats;
	}
	if( !CG_NitmodStatsArg( &index, &next.suicides ) ) return qfalse;
	if( !original ) {
		for( i = 0; i < HR_NUM_HITREGIONS; i++ ) {
			if( !CG_NitmodStatsArg( &index, &next.hitRegions[i] ) ) return qfalse;
		}
	} else {
		/* Original WeaponStats carries no region counts; imhr is separate. */
		memcpy( next.hitRegions, cgs.playerStats.hitRegions, sizeof( next.hitRegions ) );
	}
	if( !CG_NitmodStatsArg( &index, &objectives ) || objectives < 0 ||
		objectives > MAX_OBJECTIVES || objectives > MAX_OID_TRIGGERS ) return qfalse;
	for( i = 0; i < objectives; i++ ) {
		if( !CG_NitmodStatsArg( &index, &next.objectiveStats[i] ) ||
			!CG_NitmodStatsArg( &index, &teams[i] ) ) return qfalse;
	}
	if( index != trap_Argc() ) return qfalse;
	cgs.playerStats = next;
	memcpy( cgs.teamobjectiveStats, teams, sizeof( teams ) );
	cgs.numOIDtriggers = objectives;
	return qtrue;
}

static void CG_ServerCommand( void ) {
	const char	*cmd;
	char		text[MAX_SAY_TEXT];

 	cmd = CG_Argv(0);

	if ( !cmd[0] ) {
		// server claimed the command
		return;
	}


	if ( !strcmp( cmd, "tinfo" ) ) {
		CG_ParseTeamInfo();
		return;
	}
	if ( !strcmp( cmd, "sc0" ) ) {
		CG_ParseScore(TEAM_AXIS);
		return;
	} else if ( !strcmp( cmd, "sc1" ) ) {
		CG_ParseScore(TEAM_ALLIES);
		return;
	}

	if (!strcmp(cmd, "sf0") || !strcmp(cmd, "sf1")) {
		CG_ParseNitmodScoreFlags(!strcmp(cmd, "sf0"));
		return;
	}

	if ( !strcmp( cmd, "WeaponStats" ) ) {
		CG_ParseAccuracyLog();
		return;
	}

	if ( !Q_stricmp( cmd, "cpm" ) ||
		(NITMOD_UsesOriginalProtocol() && !Q_stricmp( cmd, "cpm_map" )) ) {
		CG_AddPMItem( PM_MESSAGE, CG_LocalizeServerCommand( CG_Argv(1) ), cgs.media.voiceChatShader );
		return;
	}

	/* Original CG_ServerCommand 0xa9675/0xa97ba: cp and announce share
	 * text/logging rules, but only announce has the +2000ms priority channel. */
	if ( NITMOD_UsesNitmodHud() &&
		(!Q_stricmp(cmd, "cp") || !strcmp(cmd, "announce")) ) {
		int args = trap_Argc();
		int priority;
		qboolean announcement = !strcmp(cmd, "announce");
		char message[MAX_STRING_CHARS];
		if(args < 3) {
			CG_CenterPrint(CG_LocalizeServerCommand(CG_Argv(1)), 384, SMALLCHAR_WIDTH);
			return;
		}
		/* Only the no-priority form is localized for display. Copy before
		 * any further CG_Argv/va call, whose temporary storage may be reused. */
		Q_strncpyz(message, CG_Argv(1), sizeof(message));
		if(args == 4) {
			char prefixed[MAX_STRING_CHARS];
			Com_sprintf(prefixed, sizeof(prefixed), "%s%s", CG_Argv(3), message);
			Q_strncpyz(message, prefixed, sizeof(message));
		}
		priority = NITMOD_ParseOriginalDecimal32(CG_Argv(2));
		if(cg_printObjectiveInfo.integer > 0 && (args == 4 || priority > 1))
			CG_Printf("[cgnotify]*** ^3%s: ^5%s\n", announcement ? "ANNOUNCEMENT" : "INFO",
				CG_LocalizeServerCommand(CG_Argv(1)));
		if(announcement) CG_NitmodPrintAnnouncement(message, 200, SMALLCHAR_WIDTH, priority);
		else CG_CenterPrint(message, 384, SMALLCHAR_WIDTH);
		return;
	}

	if ( !Q_stricmp( cmd, "cp" ) ) {
		// NERVE - SMF
		int args = trap_Argc();
		char *s;

		if ( args >= 3 ) {
			s = CG_TranslateString( CG_Argv(1) );

			if ( args == 4 ) {
				s = va( "%s%s", CG_Argv( 3 ), s );
			}

			// OSP - for client logging
			if(cg_printObjectiveInfo.integer > 0 && (args == 4 || atoi(CG_Argv(2)) > 1)) {
				CG_Printf("[cgnotify]*** ^3INFO: ^5%s\n", CG_LocalizeServerCommand(CG_Argv(1)));
			}
			CG_PriorityCenterPrint( s, SCREEN_HEIGHT - (SCREEN_HEIGHT * 0.20), SMALLCHAR_WIDTH, atoi( CG_Argv( 2 ) ) );
		}
		else {
			CG_CenterPrint( CG_LocalizeServerCommand( CG_Argv(1) ), SCREEN_HEIGHT - (SCREEN_HEIGHT * 0.20), SMALLCHAR_WIDTH );	//----(SA)	modified
		}
		return;
	}

	if( !Q_stricmp( cmd, "reqforcespawn" ) ) {
		if( cg_instanttapout.integer ) {
			CG_ForceTapOut_f();
		} else {
			if( cgs.gametype == GT_WOLF_LMS ) {
				trap_UI_Popup( UIMENU_WM_TAPOUT_LMS );
			} else {
				trap_UI_Popup( UIMENU_WM_TAPOUT );
			}
		}
		return;
	}

	if( !Q_stricmp( cmd, "sdbg" ) ) {
		CG_StatsDebugAddText( CG_Argv(1) );
		return;
	}

	if ( !Q_stricmp( cmd, "cs" ) ) {
		CG_ConfigStringModified();
		return;
	}

	if ( NITMOD_DisplayCommand( cmd ) ) return;
	if ( !strcmp( cmd, "glstats" ) && NITMOD_UsesNitmodHud() ) {
		CG_NitmodGlobalStatsCommand();
		return;
	}
	if ( !strcmp( cmd, "popaw" ) && NITMOD_UsesNitmodHud() ) {
		CG_NitmodGlobalAwardCommand();
		return;
	}
	if ( NITMOD_ProtocolCommand( cmd ) ) {
		return;
	}
	if ( NITMOD_OriginalSessionCommand( cmd ) ) return;
	/* Original Nitmod sends scs without our reconstruction handshake. */
	if ( !Q_stricmp( cmd, "scs" ) ) {
		NITMOD_SimpleConfigCommand();
		return;
	}
	if ( !strcmp( cmd, "#" ) ) {
		NITMOD_GameStateCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "nch" ) && NITMOD_ServerSupports( NITMOD_FEATURE_CLASS_HEALTH ) ) {
		NITMOD_ClassHealthCommand();
		return;
	}
	if(!Q_stricmp(cmd, "nsh") && NITMOD_ServerSupports(NITMOD_FEATURE_SHOVE_SOUND)) {
		NITMOD_ShoveSoundCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "mes" ) && (NITMOD_UsesOriginalProtocol() || NITMOD_ServerSupports( NITMOD_FEATURE_MAP_END_STATS )) ) {
		NITMOD_MapEndStatsCommand();
		return;
	}
	/* Original-server receive path: two validated signed team scores. */
	if ( !Q_stricmp( cmd, "tsc" ) ) {
		NITMOD_TeamScoresCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "z1" ) && NITMOD_UsesNitmodHud() ) {
		NITMOD_TDMScoreLimitCommand();
		return;
	}
	if ( !strcmp( cmd, "DM" ) && NITMOD_UsesOriginalProtocol() ) {
		NITMOD_DMWinnerCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "ob" ) && (NITMOD_UsesOriginalProtocol() || NITMOD_ServerSupports( NITMOD_FEATURE_OBJECTIVES )) ) {
		NITMOD_ObjectiveEventCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "z2" ) && NITMOD_UsesOriginalProtocol() ) {
		int actor, detail;
		if(trap_Argc() == 3 && NITMOD_ParseProtocolInteger(CG_Argv(1), &actor) &&
		   NITMOD_ParseProtocolInteger(CG_Argv(2), &detail))
			CG_NitmodSpreeStart(actor, detail, 3);
		return;
	}
	if ( !Q_stricmp( cmd, "an" ) && NITMOD_UsesNitmodHud() ) {
		int type, xp;
		int argc = trap_Argc();
		if((argc == 2 || argc == 3) && NITMOD_ParseProtocolSigned(CG_Argv(1), &type)) {
			if(type == 0 || type == -1) CG_NitmodAnnounce(type);
			else if(argc == 3 && NITMOD_ParseProtocolSigned(CG_Argv(2), &xp))
				CG_NitmodSpecialAnnouncement(type, xp);
		}
		return;
	}
	if ( !Q_stricmp( cmd, "hpb" ) && NITMOD_UsesOriginalProtocol() ) {
		int amount;
		if(trap_Argc() == 2 && NITMOD_ParseProtocolSigned(CG_Argv(1), &amount))
			CG_NitmodHealthBonus(amount);
		return;
	}
	if ( !Q_stricmp( cmd, "nsp" ) && NITMOD_ServerSupports( NITMOD_FEATURE_SPREE_EVENTS ) ) {
		NITMOD_SpreeEventCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "nhs" ) && NITMOD_ServerSupports( NITMOD_FEATURE_HIT_SOUNDS ) ) {
		NITMOD_HitSoundCommand();
		return;
	}
	if ( !Q_stricmp( cmd, "ncp" ) ) {
		int reason;
		const char *text;
		if( trap_Argc() == 2 && NITMOD_ParseProtocolInteger(CG_Argv(1), &reason) ) {
			text = NITMOD_ServerMessageText(reason);
			if(reason == 7 && NITMOD_SimpleConfig()->dynamiteTimer != 30000)
				text = va("Dynamite is now armed with a %i second timer!", NITMOD_SimpleConfig()->dynamiteTimer / 1000);
			if( text ) CG_CenterPrint(text, 384, 8);
		}
		return;
	}

	if ( !Q_stricmp( cmd, NITMOD_CONFIGSTRING_COMMAND ) ) {
		nitrox_ConfigStringModified();
		return;
	}

	/* Original Nitmod servers send this fixed ten-integer tuple without our
	 * reconstruction-only capability handshake. Reception grants no features. */
	if ( !Q_stricmp( cmd, "ct" ) ) {
		nitrox_ParseChargeTimes();
		return;
	}

	if ( !Q_stricmp( cmd, "print" ) ) {
		char message[MAX_STRING_CHARS];
		Q_strncpyz(message, CG_LocalizeServerCommand(CG_Argv(1)), sizeof(message));
		if (NITMOD_UsesOriginalProtocol()) NITMOD_DecodeText(message);
		CG_Printf("[cgnotify]%s", message);
		CG_NitmodLogText(message);
		return;
	}

	if ( !Q_stricmp( cmd, "entnfo" ) ) {
		char buffer[16];
		int allied_number, axis_number;
		if(NITMOD_UsesOriginalProtocol()) {
			CG_ParseOriginalMapEntityInfo();
			return;
		}

		trap_Argv(1, buffer, 16);
		axis_number = atoi(buffer);

		trap_Argv(2, buffer, 16);
		allied_number = atoi(buffer);
		
		CG_ParseMapEntityInfo( axis_number, allied_number );

		return;
	}

	if ( !Q_stricmp( cmd, "lc" ) ) {
		char localChat[256];
		if(trap_Argc() != 2) return;
		Q_strncpyz(localChat, strlen(cg_pmColor.string) == 2 ? cg_pmColor.string : "^7", sizeof(localChat));
		Q_strcat(localChat, sizeof(localChat), CG_Argv(1));
		CG_RemoveChatEscapeChar(localChat);
		CG_AddToTeamChat(localChat, -2);
		CG_Printf("^7%s\n", localChat);
		CG_NitmodLogText(va("%s\n", localChat));
		return;
	}
	if ( !strcmp( cmd, "gamechat" ) && NITMOD_UsesOriginalProtocol() ) {
		char gameChat[150];
		if(trap_Argc() != 2 || !cg.snap) return;
		Q_strncpyz(gameChat, CG_LocalizeServerCommand(CG_Argv(1)), sizeof(gameChat));
		CG_RemoveChatEscapeChar(gameChat);
		CG_AddToTeamChat(gameChat, cg.snap->ps.clientNum);
		CG_Printf("%s\n", gameChat);
		CG_NitmodLogText(va("%s\n", gameChat));
		return;
	}
	if ( !Q_stricmp( cmd, "chat" ) ) {
		const char *s;
		char decoded[MAX_STRING_CHARS];

		if ( cg_teamChatsOnly.integer )
			return;

		if ( atoi( CG_Argv( 3 ) ) ) {
			s = CG_LocalizeServerCommand( CG_Argv( 1 ) );
		} else {
			s = CG_Argv( 1 );
		}

		Q_strncpyz(decoded, s, sizeof(decoded));
		if (NITMOD_UsesOriginalProtocol()) NITMOD_DecodeText(decoded);
		Q_strncpyz( text, decoded, MAX_SAY_TEXT );
		CG_RemoveChatEscapeChar( text );
		CG_AddToTeamChat( text, atoi( CG_Argv( 2 ) ) );
		CG_Printf( "%s\n", text );
		CG_NitmodLogText(va("%s\n", text));

		return;
	}

	if ( !Q_stricmp( cmd, "tchat" ) ) {
		const char *s;
		char decoded[MAX_STRING_CHARS];
		char location[128];
		vec3_t origin;
		int clientNum = atoi(CG_Argv(2));

		if ( atoi( CG_Argv( 3 ) ) ) {
			s = CG_LocalizeServerCommand( CG_Argv( 1 ) );
		} else {
			s = CG_Argv( 1 );
		}

		if (NITMOD_UsesOriginalProtocol()) {
			Q_strncpyz(decoded, s, sizeof(decoded));
			NITMOD_DecodeText(decoded);
			s = decoded;
		}
		if(NITMOD_UsesOriginalProtocol() && trap_Argc() >= 7 && clientNum >= 0 && clientNum < MAX_CLIENTS) {
			origin[0] = atoi(CG_Argv(4)); origin[1] = atoi(CG_Argv(5)); origin[2] = atoi(CG_Argv(6));
			CG_NitmodLocationText(location, sizeof(location), origin, 2);
			Com_sprintf(text, sizeof(text), "(%s^7)^3(%s):%s", cgs.clientinfo[clientNum].name, location, s);
		} else Q_strncpyz( text, s, MAX_SAY_TEXT );
		CG_RemoveChatEscapeChar( text );
		CG_AddToTeamChat( text, clientNum );
		CG_Printf( "%s\n", text ); // JPW NERVE
		CG_NitmodLogText(va("%s\n", text));

		return;
	}

	if ( !Q_stricmp( cmd, "vchat" ) ) {
		CG_VoiceChat( SAY_ALL );			// NERVE - SMF - enabled support
		return;
	}

	if ( !Q_stricmp( cmd, "vtchat" ) ) {
		CG_VoiceChat( SAY_TEAM );			// NERVE - SMF - enabled support
		return;
	}

	if ( !Q_stricmp( cmd, "vbchat" ) ) {
		CG_VoiceChat( SAY_BUDDY );
		return;
	}

	// DHM - Nerve :: Allow client to lodge a complaing
	if ( !Q_stricmp( cmd, "complaint" ) && cgs.gamestate == GS_PLAYING) {
		cgs.complaintEndTime = cg.time + 20000;
		cgs.complaintClient = atoi( CG_Argv(1) );

		if ( cgs.complaintClient < 0 )
			cgs.complaintEndTime = cg.time + 10000;

		return;
	}
	// dhm

	if ( !Q_stricmp( cmd, "map_restart" ) ) {
		CG_MapRestart();
		return;
	}

	// OSP - match stats
	if(!Q_stricmp(cmd, "sc")) {
		CG_scores_cmd();
		return;
	}

	// OSP - weapon stats parsing
	if(!Q_stricmp(cmd, "ws")) {
		if(cgs.dumpStatsTime > cg.time) {
			CG_dumpStats();
		} else {
			CG_parseWeaponStats_cmd(CG_printConsoleString);
			cgs.dumpStatsTime = 0;
		}

		return;
	}
	if(!Q_stricmp(cmd, "wws")) {
		CG_wstatsParse_cmd();
		return;
	}
	if(!Q_stricmp(cmd, "gstats")) {
		CG_parseWeaponStatsGS_cmd();
		return;
	}

	// OSP - "topshots"-related commands
	if(!Q_stricmp(cmd, "astats")) {
		CG_parseTopShotsStats_cmd(qtrue, CG_printConsoleString);
		return;
	}
	if(!Q_stricmp(cmd, "astatsb")) {
		CG_parseTopShotsStats_cmd(qfalse, CG_printConsoleString);
		return;
	}
	if(!Q_stricmp(cmd, "bstats")) {
		CG_parseBestShotsStats_cmd(qtrue, CG_printConsoleString);
		return;
	}
	if(!Q_stricmp(cmd, "bstatsb")) {
		CG_parseBestShotsStats_cmd(qfalse, CG_printConsoleString);
		return;
	}
//	if(!strcmp(cmd, "wastats")) {
//		CG_wtopshotsParse_cmd(qfalse);
//		return;
//	}
	if(!Q_stricmp(cmd, "wbstats")) {
		CG_topshotsParse_cmd(qtrue);
		return;
	}
	if( !strcmp( cmd, "immaplist" ) && (NITMOD_UsesOriginalProtocol() || NITMOD_ServerSupports( NITMOD_FEATURE_MAP_VOTE )) ) {
		CG_NitmodParseMapVoteList();
		return;
	}
	if( !strcmp( cmd, "imvotetally" ) && (NITMOD_UsesOriginalProtocol() || NITMOD_ServerSupports( NITMOD_FEATURE_MAP_VOTE )) ) {
		CG_NitmodParseMapVoteTally();
		return;
	}

	// Gordon: single weapon stat (requested weapon stats)
	if( !Q_stricmp( cmd, "rws" ) ) {
		CG_ParseWeaponStats();
		return;
	}
	/* NGUID identity is also required by the reconstructed local server,
	 * independently of its ET 2.60 configstring layout. */
	if( !Q_stricmp( cmd, "getnguid" ) && NITMOD_UsesNitmodHud() ) {
		NITMOD_ReadNKey();
		return;
	}
	if( !Q_stricmp( cmd, "portalcampos" ) ||
		(!Q_stricmp(cmd, "z5") && NITMOD_UsesOriginalProtocol()) ) {
		CG_ParsePortalPos();
		return;
	}

	if ( !Q_stricmp( cmd, "startCam" ) ) {
		CG_StartCamera( CG_Argv(1), atoi(CG_Argv(2)) );
		return;
	}

	if ( !Q_stricmp( cmd, "SetInitialCamera" ) ) {
		CG_SetInitialCamera( CG_Argv(1), atoi(CG_Argv(2)) );
		return;
	}

	if ( !Q_stricmp( cmd, "stopCam" ) ) {
		CG_StopCamera();
		return;
	}

	if ( !Q_stricmp( cmd, "setspawnpt" ) ) {
		cg.selectedSpawnPoint = atoi(CG_Argv(1)) + 1;
		return;
	}

	if ( !strcmp( cmd, "rockandroll" ) ) {	// map loaded, game is ready to begin.
		// Arnout: FIXME: re-enable when we get menus that deal with fade properly
//		CG_Fade(0, 0, 0, 255, cg.time, 0);		// go black
		//trap_UI_Popup("pregame");				// start pregame menu
		//trap_Cvar_Set("cg_norender", "1");	// don't render the world until the player clicks in and the 'playerstart' func has been called (g_main in G_UpdateCvars() ~ilne 949)

		trap_S_FadeAllSound(1.0f, 1000, qfalse);	// fade sound up

		return;
	}

	if ( !Q_stricmp( cmd, "application" ) ) {
		cgs.applicationEndTime = cg.time + 20000;
		cgs.applicationClient = atoi( CG_Argv(1) );

		if ( cgs.applicationClient < 0 )
			cgs.applicationEndTime = cg.time + 10000;

		return;
	}

	if ( !Q_stricmp( cmd, "invitation" ) ) {
		cgs.invitationEndTime = cg.time + 20000;
		cgs.invitationClient = atoi( CG_Argv(1) );

		if ( cgs.invitationClient < 0 )
			cgs.invitationEndTime = cg.time + 10000;

		return;
	}

	if ( !Q_stricmp( cmd, "proposition" ) ) {
		cgs.propositionEndTime = cg.time + 20000;
		cgs.propositionClient = atoi( CG_Argv(1) );
		cgs.propositionClient2 = atoi( CG_Argv(2) );

		if ( cgs.propositionClient < 0 )
			cgs.propositionEndTime = cg.time + 10000;

		return;
	}

	if( !Q_stricmp( cmd, "aft" ) ) {
		cgs.autoFireteamEndTime = cg.time + 20000;
		cgs.autoFireteamNum = atoi( CG_Argv(1) );

		if( cgs.autoFireteamNum < -1 ) {
			cgs.autoFireteamEndTime = cg.time + 10000;
		}
		return;
	}
	
	if( !Q_stricmp( cmd, "aftc" ) ) {
		cgs.autoFireteamCreateEndTime = cg.time + 20000;
		cgs.autoFireteamCreateNum = atoi( CG_Argv(1) );

		if( cgs.autoFireteamCreateNum < -1 ) {
			cgs.autoFireteamCreateEndTime = cg.time + 10000;
		}
		return;
	}

	if( !Q_stricmp( cmd, "aftj" ) ) {
		cgs.autoFireteamJoinEndTime = cg.time + 20000;
		cgs.autoFireteamJoinNum = atoi( CG_Argv(1) );

		if( cgs.autoFireteamJoinNum < -1 ) {
			cgs.autoFireteamJoinEndTime = cg.time + 10000;
		}
		return;
	}

	if ( Q_stricmp (cmd, "remapShader") == 0 ) {
		if (trap_Argc() == 4) {
			trap_R_RemapShader(CG_Argv(1), CG_Argv(2), CG_Argv(3));
		}
	}

//GS Copied in code from old source for mu_start, mu_play & mu_stop
	//
	// music
	//

	// loops \/
	if ( !Q_stricmp( cmd, "mu_start" ) ) {	// has optional parameter for fade-up time
		int fadeTime = 0;	// default to instant start

		Q_strncpyz( text, CG_Argv(2), MAX_SAY_TEXT );
		if(text[0]){
			fadeTime = atoi(text);
		}

		trap_S_StartBackgroundTrack( CG_Argv(1), CG_Argv(1), fadeTime );
		return;
	}
	// plays once then back to whatever the loop was \/
	if ( !Q_stricmp( cmd, "mu_play" ) ) {	// has optional parameter for fade-up time
		int fadeTime = 0;	// default to instant start

		Q_strncpyz( text, CG_Argv(2), MAX_SAY_TEXT );
		if(text[0]){
			fadeTime = atoi(text);
		}

		trap_S_StartBackgroundTrack( CG_Argv(1), "onetimeonly", fadeTime );
		return;
	}

	if ( !Q_stricmp( cmd, "mu_stop" ) ) {	// has optional parameter for fade-down time
		int fadeTime = 0;	// default to instant stop

		Q_strncpyz( text, CG_Argv(1), MAX_SAY_TEXT );
		if(text[0]){
			fadeTime = atoi(text);
		}

		trap_S_FadeBackgroundTrack(0.0f, fadeTime, 0);
		trap_S_StartBackgroundTrack( "", "", -2);	// '-2' for 'queue looping track' (QUEUED_PLAY_LOOPED)
		return;
	}
	if ( !Q_stricmp( cmd, "mu_fade" ) ) {
		trap_S_FadeBackgroundTrack(atof(CG_Argv(1)), atoi(CG_Argv(2)), 0 );
		return;
	}

	if ( !Q_stricmp( cmd, "snd_fade" ) ) {
		trap_S_FadeAllSound(atof(CG_Argv(1)), atoi(CG_Argv(2)), atoi(CG_Argv(3)));
		return;
	}

	if (!Q_stricmp(cmd, "ftCommands")) {
		char info[MAX_INFO_STRING];
		trap_Argv(1, info, sizeof(info));

		cg.botMenuIcons = atoi(info);

		return;
	}

	// ensure a file gets into a build (mainly for scripted music calls)
	if(!Q_stricmp(cmd, "addToBuild")) {
		fileHandle_t f;

		if( !cg_buildScript.integer )
			return;

		// just open the file so it gets copied to the build dir
		//CG_FileTouchForBuild(CG_Argv(1));
		trap_FS_FOpenFile( CG_Argv(1), &f, FS_READ );
		trap_FS_FCloseFile( f );
		return;
	}
	
	// ydnar: bug 267: server sends this command when it's about to kill the current server, before the client can reconnect
	if( !Q_stricmp( cmd, "spawnserver" ) )
	{
		// print message informing player the server is restarting with a new map
		CG_PriorityCenterPrint( va( "%s", CG_TranslateString( "^3Server Restarting" ) ), SCREEN_HEIGHT - (SCREEN_HEIGHT * 0.25), SMALLCHAR_WIDTH, 999999 );
		
		// hack here
		cg.serverRespawning = qtrue;
		
		// fade out over the course of 5 seconds, should be enough (nuking: atvi bug 3793)
		//%	CG_Fade( 0, 0, 0, 255, cg.time, 5000 );
		
		return;
	}
	
	if( CG_Debriefing_ServerCommand( cmd ) ) {
		return;
	}
	
	CG_Printf( "Unknown client game command: %s\n", cmd );
}


/*
====================
CG_ExecuteNewServerCommands

Execute all of the server commands that were received along
with this this snapshot.
====================
*/
void CG_ExecuteNewServerCommands( int latestSequence ) {
	while ( cgs.serverCommandSequence < latestSequence ) {
		if ( trap_GetServerCommand( ++cgs.serverCommandSequence ) ) {
			CG_ServerCommand();
		}
	}
}
