#include "g_nitmod_lua.h"
#include "g_nitmod_accounts.h"
#include "g_nitmod_admin.h"
#include "g_nitmod_etbot_interface.h" /* includes g_local.h once */
#include "g_nitmod_mapvote.h"
#include "g_nitmod_legacy_cvars.h"
#include "g_nitmod_teamcount.h"
#include "g_nitmod_config.h"
#include "nitmod_protocol.h"
#include "nitmod_lua_events.h"

void BotDebug(int clientNum);
void GetBotAutonomies(int clientNum, int *weapAutonomy, int *moveAutonomy);	
qboolean G_IsOnFireteam(int entityNum, fireteamData_t** teamNum);

/*
==================
G_SendScore

Sends current scoreboard information
==================
*/
void G_SendScore( gentity_t *ent ) {
	int kdClients[MAX_CLIENTS], kdCount = 0;
	char		entry[128];
	int			i;
	gclient_t	*cl;
	int			numSorted;
	int			team, size, count;
	char		buffer[1024];
	char		startbuffer[32];

	// send the latest information on all clients
	numSorted = level.numConnectedClients;
	if ( numSorted > 64 ) {
		numSorted = 64;
	}

	i = 0;
	// Gordon: team doesnt actually mean team, ignore...
	for(team = 0; team < 2; team++) {
		*buffer = '\0';
		*startbuffer = '\0';
		if( team == 0 ) {
			Q_strncpyz(startbuffer, va("sc0 %i %i", level.teamScores[TEAM_AXIS], level.teamScores[TEAM_ALLIES]), 32 );
		} else {
			Q_strncpyz(startbuffer, "sc1", 32 );
		}
		size = strlen(startbuffer) + 1;
		count = 0;

		for(; i < numSorted ; i++) {
			int		ping, playerClass, respawnsLeft;

			cl = &level.clients[level.sortedClients[i]];

			if(g_entities[level.sortedClients[i]].r.svFlags & SVF_POW) {
				continue;
			}

			// NERVE - SMF - if on same team, send across player class
			// Gordon: FIXME: remove/move elsewhere?
			if ( cl->ps.persistant[PERS_TEAM] == ent->client->ps.persistant[PERS_TEAM] || G_smvLocateEntityInMVList(ent, level.sortedClients[i], qfalse)) {
				playerClass = cl->ps.stats[STAT_PLAYER_CLASS];
			} else {
				playerClass = 0;
			}

			// NERVE - SMF - number of respawns left
			respawnsLeft = cl->ps.persistant[PERS_RESPAWNS_LEFT];
			if( g_gametype.integer == GT_WOLF_LMS ) {
				if( g_entities[level.sortedClients[i]].health <= 0 ) {
					respawnsLeft = -2;
				}
			} else {
				if( (respawnsLeft == 0 && ((cl->ps.pm_flags & PMF_LIMBO) || (( level.intermissiontime ) && g_entities[level.sortedClients[i]].health <= 0))) ) {
					respawnsLeft = -2;
				}
			}

			if ( cl->pers.connected == CON_CONNECTING ) {
				ping = -1;
			} else {
				ping = cl->pers.nitmodRealPing < 999 ? cl->pers.nitmodRealPing : 999;
			}

			if( g_gametype.integer == GT_WOLF_LMS ) {
				Com_sprintf (entry, sizeof(entry), " %i %i %i %i %i %i %i", level.sortedClients[i], cl->ps.persistant[PERS_SCORE], ping, 
					(level.time - cl->pers.enterTime) / 60000, g_entities[level.sortedClients[i]].s.powerups, playerClass, respawnsLeft );
			} else {
				int j, totalXP;

				for( totalXP = 0, j = 0; j < SK_NUM_SKILLS; j++ ) {
					totalXP += cl->sess.skillpoints[j];
				}

				Com_sprintf (entry, sizeof(entry), " %i %i %i %i %i %i %i", level.sortedClients[i], totalXP, ping, 
					(level.time - cl->pers.enterTime) / 60000, g_entities[level.sortedClients[i]].s.powerups, playerClass, respawnsLeft );
			}

			if(size + strlen(entry) > 1000) {
				/* This row has not been appended: retry this index. */
				break;
			}
			size += strlen(entry);

			Q_strcat(buffer, 1024, entry);
			kdClients[kdCount++] = level.sortedClients[i];
			if( ++count >= 32 ) {
				/* This row was appended: continue with the next client. */
				i++;
				break;
			}
		}

		if(count > 0 || team == 0) {
			trap_SendServerCommand( ent-g_entities, va("%s %i%s", startbuffer, count, buffer));
		}
	}

	/* Original G_SendScore_Add field 5 is ready/bot/mute flags. Native ET
	 * needs that field for playerClass, so send negotiated companion pages. */
	if (G_NITMOD_ClientSupports(ent - g_entities, NITMOD_FEATURE_SCORE_FLAGS)) {
		int first = 0, part;
		for (part = 0; part < 2 && (first < kdCount || part == 0); ++part) {
			int n = 0;
			buffer[0] = '\0';
			while (first + n < kdCount && n < 32) {
				int slot = kdClients[first + n];
				gclient_t *scored = &level.clients[slot];
				int flags = (scored->ps.eFlags & EF_READY) ? 1 : 0;
				if (g_entities[slot].r.svFlags & SVF_BOT) flags |= 2;
				if (scored->sess.muted || G_NITMOD_AccountMuted(slot)) flags |= 4;
				Com_sprintf(entry, sizeof(entry), " %i %i", slot, flags);
				Q_strcat(buffer, sizeof(buffer), entry);
				++n;
			}
			trap_SendServerCommand(ent - g_entities, va("sf%i %i%s", part, n, buffer));
			first += n;
		}
	}

	/* Original full refresh publishes team scores before the K/D pages. */
	nitmod_TeamScores();
	/* KD receiver uses score order, not the transmitted client field. Build
	 * from precisely the accepted rows, including POW/capacity filtering. */
	if(G_NITMOD_ClientSupports(ent - g_entities, NITMOD_FEATURE_SCORE_KD)) {
		int first = 0, part;
		for(part = 0; part < 2 && (first < kdCount || part == 0); ++part) {
			int n = 0;
			buffer[0] = '\0';
			while(first + n < kdCount) {
				int slot = kdClients[first + n];
				Com_sprintf(entry, sizeof(entry), " %i %i %i", slot,
					level.clients[slot].sess.kills, level.clients[slot].sess.deaths);
				if(strlen(buffer) + strlen(entry) > 980) break;
				Q_strcat(buffer, sizeof(buffer), entry); ++n;
			}
			trap_SendServerCommand(ent - g_entities, va("kd%i %i%s", part, n, buffer));
			first += n;
		}
	}
}

/*
==================
Cmd_Score_f

Request current scoreboard information
==================
*/
void Cmd_Score_f( gentity_t *ent ) {
	ent->client->wantsscore = qtrue;
//	G_SendScore( ent );
}

/* Original ClientCommand "fu": immediate scoreboard, team scores, K/D and
 * both team-info updates. G_SendScore owns negotiated score extensions here. */
void Cmd_FullUpdate_f(gentity_t *ent) {
	if(!ent || !ent->client) return;
	G_SendScore(ent);
	TeamplayInfoMessage(TEAM_AXIS);
	TeamplayInfoMessage(TEAM_ALLIES);
}

/*
==================
CheatsOk
==================
*/
qboolean	CheatsOk( gentity_t *ent ) {
	if ( !g_cheats.integer ) {
		trap_SendServerCommand( ent-g_entities, va("print \"Cheats are not enabled on this server.\n\""));
		return qfalse;
	}
	if ( ent->health <= 0 ) {
		trap_SendServerCommand( ent-g_entities, va("print \"You must be alive to use this command.\n\""));
		return qfalse;
	}
	return qtrue;
}


/*
==================
ConcatArgs
==================
*/
char	*ConcatArgs( int start ) {
	int		i, c, tlen;
	static char	line[MAX_STRING_CHARS];
	int		len;
	char	arg[MAX_STRING_CHARS];

	len = 0;
	c = trap_Argc();
	for ( i = start ; i < c ; i++ ) {
		trap_Argv( i, arg, sizeof( arg ) );
		tlen = strlen( arg );
		if ( len + tlen >= MAX_STRING_CHARS - 1 ) {
			break;
		}
		memcpy( line + len, arg, tlen );
		len += tlen;
		if ( i != c - 1 ) {
			line[len] = ' ';
			len++;
		}
	}

	line[len] = 0;

	return line;
}

/*
==================
SanitizeString

Remove case and control characters
==================
*/
void SanitizeString( char *in, char *out, qboolean fToLower )
{
	while(*in) {
		if(*in == 27 || *in == '^') {
			in++;		// skip color code
			if(*in) in++;
			continue;
		}

		if(*in < 32) {
			in++;
			continue;
		}

		*out++ = (fToLower) ? tolower(*in++) : *in++;
	}

	*out = 0;
}

/*
==================
DecolorString

Recovered from the original qagame (DecolorString @ 0x6c9e0).
Copies `in` to `out`, dropping every '^' / 0x1b escape pair.  A trailing
escape with no following character ends the string.
==================
*/
void DecolorString( char *in, char *out )
{
	int c;

	while ( ( c = *(unsigned char *)in ) != 0 ) {
		if ( c == '^' || c == 0x1b ) {
			if ( in[1] == '\0' ) {
				break;
			}
			in += 2;
			continue;
		}
		*out++ = (char)c;
		in++;
	}

	*out = '\0';
}

/*
==================
ClientNumbersFromString

Recovered from the original qagame (ClientNumbersFromString @ 0x6cc50).
Used by every command that accepts a player name or a slot number.

The string is first parsed as a whole number; if that yields a valid,
connected slot the match list is just that slot.  Otherwise every connected
or connecting client whose sanitized, lower-cased netname contains the
sanitized, lower-cased search string is collected.  The list is terminated
with -1 and the number of matches is returned.
==================
*/
int ClientNumbersFromString( char *str, int *clients )
{
	char	needle[MAX_STRING_CHARS];
	char	name[MAX_STRING_CHARS];
	char	*endptr;
	long	slot;
	int		i, count = 0;

	*clients = -1;

	slot = strtol( str, &endptr, 10 );
	if ( endptr && *endptr == '\0' && slot >= 0 && slot < level.maxclients &&
	     level.clients[slot].pers.connected != CON_DISCONNECTED ) {
		clients[0] = (int)slot;
		clients[1] = -1;
		return 1;
	}

	SanitizeString( str, needle, qtrue );
	if ( !*needle ) {
		return 0;
	}

	for ( i = 0; i < level.maxclients && count < MAX_CLIENTS - 2; i++ ) {
		if ( level.clients[i].pers.connected == CON_DISCONNECTED ) {
			continue;
		}
		SanitizeString( level.clients[i].pers.netname, name, qtrue );
		if ( !strstr( name, needle ) ) {
			continue;
		}
		clients[count++] = i;
	}
	clients[count] = -1;

	return count;
}

/*
==================
Q_SayArgc / Q_SayArgv / Q_SayConcatArgs

Recovered from the original qagame (0x7bb30 / 0x7bba0 / 0x7ba60).
Unlike trap_Argc/trap_Argv these operate on ConcatArgs(0), so a command can
inspect the whole (already re-concatenated) client command line.  This is what
lets "say /ma message" recover the message without the "say" prefix.
==================
*/
int Q_SayArgc( void )
{
	char	*p;
	int		argc;

	p = ConcatArgs( 0 );
	if ( !*p ) {
		return 0;
	}

	argc = 1;
	while ( *p ) {
		while ( *p && *p != ' ' ) {
			p++;
		}
		if ( !*p ) {
			break;
		}
		while ( *p == ' ' ) {
			p++;
		}
		argc++;
	}

	return argc;
}

int Q_SayArgv( int arg, char *argv, int argvsize )
{
	char	*p;
	int		len;

	if ( argvsize < 1 || arg < 0 ) {
		return 0;
	}
	*argv = '\0';

	p = ConcatArgs( 0 );
	while ( arg-- > 0 ) {
		while ( *p && *p != ' ' ) {
			p++;
		}
		while ( *p == ' ' ) {
			p++;
		}
	}
	if ( !*p ) {
		return 0;
	}

	len = 0;
	while ( *p && *p != ' ' && len < argvsize - 1 ) {
		argv[len++] = *p++;
	}
	argv[len] = '\0';

	return 1;
}

char *Q_SayConcatArgs( int start )
{
	char	*p;

	p = ConcatArgs( 0 );
	while ( start-- > 0 ) {
		while ( *p && *p != ' ' ) {
			p++;
		}
		while ( *p == ' ' ) {
			p++;
		}
	}

	return p;
}

/*
==================
Q_AddCR

Recovered from the original qagame (Q_AddCR @ 0x7bac0).

Expands the two-character sequence "\n" into a real newline, in place, and
returns the (possibly shortened) string.  Every other backslash escape is
left untouched.  Console chat/cp/announce use this so an admin can type
"line1\nline2" and get a line break.
==================
*/
char *Q_AddCR( char *text )
{
	char	*p = text;

	while ( *p ) {
		if ( *p == '\\' && p[1] == 'n' ) {
			char	*src = p + 2;
			char	*dst = p;

			*p = '\n';
			while ( *src ) {
				*dst++ = *src++;
			}
			*dst = '\0';
			continue;
		}
		p++;
	}

	return text;
}

/*
==================
ClientNumberFromString

Returns a player number for either a number or name string
Returns -1 if invalid
==================
*/
int ClientNumberFromString( gentity_t *to, char *s ) {
	gclient_t	*cl;
	int			idnum;
	char		s2[MAX_STRING_CHARS];
	char		n2[MAX_STRING_CHARS];
	qboolean	fIsNumber = qtrue;

	// See if its a number or string
	for(idnum=0; idnum<strlen(s) && s[idnum] != 0; idnum++) {
		if(s[idnum] < '0' || s[idnum] > '9') {
			fIsNumber = qfalse;
			break;
		}
	}

	// check for a name match
	SanitizeString(s, s2, qtrue);
	for(idnum=0, cl=level.clients; idnum<level.maxclients; idnum++, cl++) {
		if(cl->pers.connected != CON_CONNECTED) continue;

		SanitizeString(cl->pers.netname, n2, qtrue);
		if(!strcmp( n2, s2)) return(idnum);
	}

	// numeric values are just slot numbers
	if(fIsNumber) {
		idnum = atoi( s );
		if ( idnum < 0 || idnum >= level.maxclients ) {
			CPx( to-g_entities, va("print \"Bad client slot: [lof]%i\n\"", idnum));
			return -1;
		}

		cl = &level.clients[idnum];
		if ( cl->pers.connected != CON_CONNECTED ) {
			CPx( to-g_entities, va("print \"Client[lof] %i [lon]is not active\n\"", idnum));
			return -1;
		}
		return(idnum);
	}

	CPx(to-g_entities, va("print \"User [lof]%s [lon]is not on the server\n\"", s));
	return(-1);
}

/*
=================
Cmd_ListBotGoals_f

=================
*/

void Cmd_ListBotGoals_f( gentity_t* ent ) {
	int i;
	team_t t;

	if( !CheatsOk( ent ) ) {
		return;
	}
	
	for( t = TEAM_AXIS; t <= TEAM_ALLIES; t++ ) {
		gentity_t* list = g_entities, *targ;

		G_Printf( "\n%s bot goals\n=====================\n", (t == TEAM_AXIS ? "Axis" : "Allies"));
		

		for( i = 0; i < level.num_entities; i++, list++ ) {
			if(!list->inuse) {
				continue;
			}

			if(!(list->aiInactive & (1 << t))) {
				G_Printf( "%s (%s)", (list->scriptName ? list->scriptName :( list->targetname ? list->targetname : "NONE" )), list->classname );
				if (list->target_ent) {
					targ = list->target_ent;
					G_Printf( " -> " );
					G_Printf( "%s (%s)", (targ->scriptName ? targ->scriptName :( targ->targetname ? targ->targetname : "NONE" )), targ->classname );
				}
				G_Printf( "\n" );
			}
		}
	}
}

/*
==================
Cmd_Give_f

Give items to a client
==================
*/
void Cmd_Give_f (gentity_t *ent)
{
	char		*name, *amt;
//	gitem_t		*it;
	int			i;
	qboolean	give_all;
//	gentity_t		*it_ent;
//	trace_t		trace;
	int			amount;
	qboolean	hasAmount = qfalse;

	if ( !CheatsOk( ent ) ) {
		return;
	}

	//----(SA)	check for an amount (like "give health 30")
	amt = ConcatArgs(2);
	if( *amt )
		hasAmount = qtrue;
	amount = atoi(amt);
	//----(SA)	end

	name = ConcatArgs( 1 );

	if (Q_stricmp(name, "all") == 0)
		give_all = qtrue;
	else
		give_all = qfalse;

	if( Q_stricmpn( name, "skill", 5 ) == 0 ) {
		if( hasAmount ) {
			if( amount >= 0 && amount < SK_NUM_SKILLS ) {
				G_AddSkillPoints( ent, amount, 20 );
				G_DebugAddSkillPoints( ent, amount, 20, "give skill" ); 
			}
		} else {
			// bumps all skills with 1 level
			for( i = 0; i < SK_NUM_SKILLS; i++ ) {
				G_AddSkillPoints( ent, i, 20 );
				G_DebugAddSkillPoints( ent, i, 20, "give skill" ); 
			}
		}
		return;
	}

	if ( Q_stricmpn( name, "medal", 5) == 0) {
        for( i = 0; i < SK_NUM_SKILLS; i++ ) {
			if( !ent->client->sess.medals[i] )
				ent->client->sess.medals[i] = 1;
		}
		ClientUserinfoChanged( ent-g_entities );
		return;
	}

	if (give_all || Q_stricmpn( name, "health", 6) == 0)
	{
		//----(SA)	modified
		if(amount)
			ent->health += amount;
		else
			ent->health = ent->client->ps.stats[STAT_MAX_HEALTH];
		if (!give_all)
			return;
	}

	/*if ( Q_stricmpn( name, "damage", 6) == 0)
	{
		if(amount) {
			name = ConcatArgs( 3 );

			if( *name ) {
				int client = ClientNumberFromString( ent, name ); 
				if( client >= 0 ) {
					G_Damage( &g_entities[client], ent, ent, NULL, NULL, amount, DAMAGE_NO_PROTECTION, MOD_UNKNOWN );
				}
			} else {
				G_Damage( ent, ent, ent, NULL, NULL, amount, DAMAGE_NO_PROTECTION, MOD_UNKNOWN );
			}
		}

        return;
	}*/

	if (give_all || Q_stricmp(name, "weapons") == 0)
	{
		for(i=0;i<WP_NUM_WEAPONS;i++) {
			if ( BG_WeaponInWolfMP(i) )
				COM_BitSet( ent->client->ps.weapons, i );
		}

		if (!give_all)
			return;
	}

	if (give_all || Q_stricmpn(name, "ammo", 4) == 0)
	{
		if(amount) {
			if(ent->client->ps.weapon
				&& ent->client->ps.weapon != WP_SATCHEL && ent->client->ps.weapon != WP_SATCHEL_DET
				)
				Add_Ammo(ent, ent->client->ps.weapon, amount, qtrue);
		} else {
			for ( i = 1 ; i < WP_NUM_WEAPONS ; i++ ) {
				if( COM_BitCheck( ent->client->ps.weapons, i ) && i != WP_SATCHEL && i != WP_SATCHEL_DET)
					Add_Ammo(ent, i, 9999, qtrue);
			}
		}

		if (!give_all)
			return;
	}

	//	"give allammo <n>" allows you to give a specific amount of ammo to /all/ weapons while
	//	allowing "give ammo <n>" to only give to the selected weap.
	if (Q_stricmpn(name, "allammo", 7) == 0 && amount)
	{
		for ( i = 1 ; i < WP_NUM_WEAPONS; i++ )
			Add_Ammo(ent, i, amount, qtrue);

		if (!give_all)
			return;
	}

	//---- (SA) Wolf keys
	if (give_all || Q_stricmp(name, "keys") == 0)
	{
		ent->client->ps.stats[STAT_KEYS] = (1 << KEY_NUM_KEYS) - 2;
		if (!give_all)
			return;
	}
	//---- (SA) end

	// spawn a specific item right on the player
	/*if ( !give_all ) {
		it = BG_FindItem (name);
		if (!it) {
			return;
		}

		it_ent = G_Spawn();
		VectorCopy( ent->r.currentOrigin, it_ent->s.origin );
		it_ent->classname = it->classname;
		G_SpawnItem (it_ent, it);
		FinishSpawningItem(it_ent );
		memset( &trace, 0, sizeof( trace ) );
		it_ent->active = qtrue;
		Touch_Item (it_ent, ent, &trace);
		it_ent->active = qfalse;
		if (it_ent->inuse) {
			G_FreeEntity( it_ent );
		}
	}*/
}


/*
==================
Cmd_God_f

Sets client to godmode

argv(0) god
==================
*/
void Cmd_God_f (gentity_t *ent)
{
	char	*name;

	if ( !CheatsOk( ent ) ) {
		return;
	}

	/* Original Cmd_God_f 0x16e8e0: the reference build has no team wide
	 * variant, and it matches the argument case sensitively. */
	name = ConcatArgs( 1 );

	if ( !strcmp( name, "on" ) || atoi( name ) ) {
		ent->flags |= FL_GODMODE;
	} else if ( !strcmp( name, "off" ) || !strcmp( name, "0" ) ) {
		ent->flags &= ~FL_GODMODE;
	} else {
		ent->flags ^= FL_GODMODE;
	}

	trap_SendServerCommand( ent-g_entities, (ent->flags & FL_GODMODE) ?
		"print \"^9godmode ^2ON\n\"" : "print \"^9godmode ^1OFF\n\"" );
}

/*
==================
Cmd_Nofatigue_f

Sets client to nofatigue

argv(0) nofatigue
==================
*/

void Cmd_Nofatigue_f (gentity_t *ent)
{
	char	*name;

	if ( !CheatsOk( ent ) ) {
		return;
	}

	/* Original Cmd_Nofatigue_f 0x16ea40. */
	name = ConcatArgs( 1 );

	if ( !strcmp( name, "on" ) || atoi( name ) ) {
		ent->flags |= FL_NOFATIGUE;
	} else if ( !strcmp( name, "off" ) || !strcmp( name, "0" ) ) {
		ent->flags &= ~FL_NOFATIGUE;
	} else {
		ent->flags ^= FL_NOFATIGUE;
	}

	trap_SendServerCommand( ent-g_entities, (ent->flags & FL_NOFATIGUE) ?
		"print \"^9nofatigue ^2ON\n\"" : "print \"^9nofatigue ^1OFF\n\"" );
}

/*
==================
Cmd_Notarget_f

Sets client to notarget

argv(0) notarget
==================
*/
void Cmd_Notarget_f( gentity_t *ent ) {
	if ( !CheatsOk( ent ) ) {
		return;
	}

	/* Original Cmd_Notarget_f 0x16ebc0: the reference build never reads an
	 * argument, it only toggles the flag. */
	ent->flags ^= FL_NOTARGET;

	trap_SendServerCommand( ent-g_entities, (ent->flags & FL_NOTARGET) ?
		"print \"notarget ^2ON\n\"" : "print \"notarget ^1OFF\n\"" );
}


/*
==================
Cmd_Noclip_f

argv(0) noclip
==================
*/
void Cmd_Noclip_f( gentity_t *ent ) {
	char	*name;

	if ( !CheatsOk( ent ) ) {
		return;
	}

	/* Original Cmd_Noclip_f 0x16ec70. */
	name = ConcatArgs( 1 );

	if ( !strcmp( name, "on" ) || atoi( name ) ) {
		ent->client->noclip = qtrue;
	} else if ( !strcmp( name, "off" ) || !strcmp( name, "0" ) ) {
		ent->client->noclip = qfalse;
	} else {
		ent->client->noclip = !ent->client->noclip;
	}

	trap_SendServerCommand( ent-g_entities, ent->client->noclip ?
		"print \"^9noclip ^2ON\n\"" : "print \"^9noclip ^1OFF\n\"" );
}

/*
=================
Cmd_Kill_f
=================
*/
void Cmd_Kill_f( gentity_t *ent )
{
	int slashKill;
	gentity_t *fearAttacker = NULL;
	if(!ent || !ent->client) return;
	/* Original 0x54de0: wounded bots request limbo; human clients use
	 * their normal wounded-state input. This precedes mode/pause gates. */
	if(ent->health <= 0) {
		if(ent->r.svFlags & SVF_BOT) limbo(ent, qtrue);
		return;
	}
	if(g_gametype.integer == GT_WOLF_DM) {
		if(ent->r.svFlags & SVF_BOT) return;
		if(g_DMOptions.integer & 4) {
			trap_SendServerCommand(ent - g_entities,
				"print \"^1Sorry, Selfkill is disabled on this server during DeathMatch!\n\"");
			return;
		}
	} else if(g_gametype.integer == GT_WOLF_TDM &&
	          (G_NITMOD_LegacyCvarInteger("g_TDMOptions", 0) & 2)) {
		trap_SendServerCommand(ent - g_entities,
			"print \"^1Sorry, Selfkill is disabled on this server during TeamDeathMatch!\n\"");
		return;
	}
	/* Original 0x54c41/0x54d81: bots bypass these three human rules. */
	if(!(ent->r.svFlags & SVF_BOT)) {
		slashKill = G_NITMOD_LegacyCvarInteger("g_slashKill", 0);
		if(slashKill & 8) {
			trap_SendServerCommand(ent - g_entities,
				"print \"Selfkill disabled on this server.\n\"");
			return;
		}
		if((slashKill & 16) && (ent->client->ps.eFlags & NITMOD_EF_POISONED)) {
			trap_SendServerCommand(ent - g_entities,
				"print \"Selfkill disabled while you are poisoned.\n\"");
			return;
		}
		if((slashKill & 64) && level.time - ent->client->nitmodLastHurtTime < 3000) {
			trap_SendServerCommand(ent - g_entities,
				"print \"Selfkill disabled while being in a fight.\n\"");
			return;
		}
	}
	if(ent->client->sess.sessionTeam == TEAM_SPECTATOR ||
	   (ent->client->ps.pm_flags & PMF_LIMBO) || level.match_pause != PAUSE_NONE) return;
#ifdef SAVEGAME_SUPPORT
	if(g_gametype.integer == GT_SINGLE_PLAYER && g_reloading.integer) return;
#endif
	ent->flags &= ~FL_GODMODE;
	/* Preserve this snapshot across ClientSpawn; SetWolfSpawnWeapons
	 * consumes the original slash-kill latch once using current Cvars. */
	ent->client->nitmodSlashKillPending = qtrue;
	ent->client->nitmodSlashKillChargeTime = ent->client->ps.classWeaponTime;
	ent->client->nitmodSlashKillDeathTime = level.time;
	ent->client->ps.stats[STAT_HEALTH] = ent->health = 0;
	ent->client->ps.persistant[PERS_HWEAPON_USE] = 0;
	{
		int fearTime = G_NITMOD_LegacyCvarInteger("g_fear", 2000);
		int attackerNum = ent->client->lasthurt_client;
		/* Original 0x54cd3..0x54d14 has no positive-timestamp guard.
		 * Keep the entity-array bound at this typed memory boundary. */
		if(fearTime && level.time - ent->client->nitmodLastHurtTime < fearTime &&
		   attackerNum >= 0 && attackerNum < MAX_GENTITIES) {
			gentity_t *candidate = &g_entities[attackerNum];
			if(candidate->client && candidate->health > 0 &&
			   candidate->client->sess.sessionTeam != ent->client->sess.sessionTeam)
				fearAttacker = candidate;
		}
	}
	if(fearAttacker)
		player_die(ent, fearAttacker, fearAttacker, 150, MOD_FEAR);
	else
		player_die(ent, ent, ent, (g_gamestate.integer == GS_PLAYING) ? 100000 : 135, MOD_SUICIDE);
}

/* Original G_DropItems 0x550b0: a living team change drops only the
 * objective, inheriting player velocity. This is not a weapon drop. */
static void G_NITMOD_DropTeamChangeObjective(gentity_t *ent) {
	gitem_t *item = NULL;
	gentity_t *dropped;
	vec3_t origin, velocity, angles, forward;
	if(ent->client->ps.powerups[PW_REDFLAG]) {
		item = BG_FindItem("Red Flag");
		if(!item) item = BG_FindItem("Objective");
		ent->client->ps.powerups[PW_REDFLAG] = 0;
	}
	if(ent->client->ps.powerups[PW_BLUEFLAG]) {
		item = BG_FindItem("Blue Flag");
		if(!item) item = BG_FindItem("Objective");
		ent->client->ps.powerups[PW_BLUEFLAG] = 0;
	}
	if(!item) return;
	VectorCopy(ent->client->ps.origin, origin);
	VectorClear(velocity);
	if(ent->health > 0) {
		VectorCopy(ent->client->ps.viewangles, angles);
		if(angles[PITCH] > 0.f) angles[PITCH] = 0.f;
		AngleVectors(angles, forward, NULL, NULL);
		VectorMA(ent->client->ps.velocity, 96.f, forward, velocity);
		VectorMA(origin, 36.f, forward, origin);
		origin[2] += ent->client->ps.viewheight;
	}
	dropped = LaunchItem(item, origin, velocity, ent->s.number);
	dropped->s.modelindex2 = ent->s.otherEntityNum2;
	dropped->message = ent->message;
	Bot_Util_SendTrigger(dropped, NULL, va("%s dropped.", dropped->message), "dropped");
	ent->s.otherEntityNum2 = 0;
	ent->message = NULL;
}

/* Original Cmd_DropObj (ELF 0x00071010). The limit is per spawned client;
 * gclient_t is cleared by ClientSpawn, so the sidecar counter follows that
 * lifetime without changing the engine-visible playerState ABI. */
static void G_NITMOD_DropObjective_f(gentity_t *ent) {
	int limit;
	if(!ent || !ent->client) return;
	limit = G_NITMOD_LegacyCvarInteger("g_dropObj", 0);
	if(!limit || limit < ent->client->nitmodObjectiveDrops) return;
	if(!ent->client->ps.powerups[PW_REDFLAG] &&
	   !ent->client->ps.powerups[PW_BLUEFLAG]) return;
	/* Cmd_DropObj 0x71010 and G_DropItems share the same launch contract,
	 * including dead carriers, inherited velocity and the bot trigger. */
	G_NITMOD_DropTeamChangeObjective(ent);
	ent->client->nitmodObjectiveDrops++;
}

void BotRecordTeamChange( int client );

void G_TeamDataForString( const char* teamstr, int clientNum, team_t* team, spectatorState_t* sState, int* specClient ) {
	*sState = SPECTATOR_NOT;
	if( !Q_stricmp( teamstr, "follow1" ) ) {
		*team =		TEAM_SPECTATOR;
		*sState =	SPECTATOR_FOLLOW;
		if( specClient ) {
			*specClient = -1;
		}
	} else if( !Q_stricmp( teamstr, "follow2" ) ) {
		*team =		TEAM_SPECTATOR;
		*sState =	SPECTATOR_FOLLOW;
		if( specClient ) {
			*specClient = -2;
		}
	} else if( !Q_stricmp( teamstr, "spectator" ) || !Q_stricmp( teamstr, "s" ) ) {
		*team =		TEAM_SPECTATOR;
		*sState =	SPECTATOR_FREE;
	} else if ( !Q_stricmp( teamstr, "red" ) || !Q_stricmp( teamstr, "r" ) || !Q_stricmp( teamstr, "axis" ) ) {
		*team =		TEAM_AXIS;
	} else if ( !Q_stricmp( teamstr, "blue" ) || !Q_stricmp( teamstr, "b" ) || !Q_stricmp( teamstr, "allies" ) ) {
		*team =		TEAM_ALLIES;
	} else {
		*team = PickTeam( clientNum );
		if(!G_teamJoinCheck( *team, &g_entities[clientNum] )) {
			*team = ((TEAM_AXIS | TEAM_ALLIES) & ~*team);
		}
	}
}

/*
=================
SetTeam
=================
*/
qboolean SetTeam( gentity_t *ent, char *s, qboolean force, weapon_t w1, weapon_t w2, qboolean setweapons ) {
	team_t				team, oldTeam;
	gclient_t			*client;
	int					clientNum;
	spectatorState_t	specState;
	int					specClient;
	int					respawnsLeft;

	//
	// see what change is requested
	//
	client = ent->client;

	clientNum = client - level.clients;
	specClient = 0;
	
	// ydnar: preserve respawn count
	respawnsLeft = client->ps.persistant[ PERS_RESPAWNS_LEFT ];
	
	G_TeamDataForString( s, client - level.clients, &team, &specState, &specClient );

	/* Original SetTeam 0x5d814..0x5d866: force does not bypass this
	 * millisecond gate. Leaving a playing team or stopping follow is allowed. */
	if( !client->pers.nitmodDemoClient ) {
		int delay = G_NITMOD_LegacyCvarInteger("g_teamChangeDelay", 0);
		int elapsed = (int)((unsigned int)level.time - (unsigned int)client->switchTeamTime);
		if( delay > 0 && elapsed < delay &&
		    (team != TEAM_SPECTATOR || (client->sess.sessionTeam == TEAM_SPECTATOR &&
		      client->sess.spectatorState != SPECTATOR_FOLLOW)) ) return qfalse;
		if( team == client->sess.sessionTeam &&
		    client->sess.spectatorState != SPECTATOR_FOLLOW ) return qfalse;
	}

	if( team != TEAM_SPECTATOR ) {
		// Ensure the player can join
		if(!G_teamJoinCheck(team, ent)) {
			// Leave them where they were before the command was issued
			return(qfalse);
		}

		if(g_noTeamSwitching.integer && (team != ent->client->sess.sessionTeam && ent->client->sess.sessionTeam != TEAM_SPECTATOR ) && g_gamestate.integer == GS_PLAYING && !force ) {
			trap_SendServerCommand( clientNum, "cp \"You cannot switch during a match, please wait until the round ends.\n\"" );
			return qfalse;	// ignore the request
		}

		if ( ( (g_gametype.integer == GT_WOLF_LMS && g_lms_teamForceBalance.integer) || g_teamForceBalance.integer ) && !force ) {
			int		counts[TEAM_NUM_TEAMS];

			counts[TEAM_ALLIES] = TeamCount( ent-g_entities, TEAM_ALLIES );
			counts[TEAM_AXIS] = TeamCount( ent-g_entities, TEAM_AXIS );

			// We allow a spread of one
			if ( team == TEAM_AXIS && counts[TEAM_AXIS] - counts[TEAM_ALLIES] >= 1 ) {
				CP("cp \"The Axis has too many players.\n\"");
				return qfalse; // ignore the request
			}
			if ( team == TEAM_ALLIES && counts[TEAM_ALLIES] - counts[TEAM_AXIS] >= 1 ) {
				CP("cp \"The Allies have too many players.\n\"");
				return qfalse; // ignore the request
			}

			// It's ok, the team we are switching to has less or same number of players
		}
	}

	if ( g_maxGameClients.integer > 0 && level.numNonSpectatorClients >= g_maxGameClients.integer ) {
		team = TEAM_SPECTATOR;
	}

	//
	// decide if we will allow the change
	//
	oldTeam = client->sess.sessionTeam;
	if ( team == oldTeam && team != TEAM_SPECTATOR ) {
		return qfalse;
	}

	// NERVE - SMF - prevent players from switching to regain deployments
	if( g_gametype.integer != GT_WOLF_LMS ) {
		if( ( g_maxlives.integer > 0 || 
			( g_alliedmaxlives.integer > 0 && ent->client->sess.sessionTeam == TEAM_ALLIES ) || 
			( g_axismaxlives.integer > 0 && ent->client->sess.sessionTeam == TEAM_AXIS ) ) 
			
			&& ent->client->ps.persistant[PERS_RESPAWNS_LEFT] == 0 && oldTeam != TEAM_SPECTATOR ) {
			CP("cp \"You can't switch teams because you are out of lives.\n\" 3");
			return qfalse;	// ignore the request
		}
	}

	// DHM - Nerve :: Force players to wait 30 seconds before they can join a new team.
	// OSP - changed to 5 seconds
	// Gordon: disabling if in dev mode: cuz it sucks
	// Gordon: bleh, half of these variables don't mean what they used to, so this doesn't work
/*	if ( !g_cheats.integer ) {
		 if ( team != oldTeam && level.warmupTime == 0 && !client->pers.initialSpawn && ( (level.time - client->pers.connectTime) > 10000 ) && ( (level.time - client->pers.enterTime) < 5000 ) && !force ) {
			CP(va("cp \"^3You must wait %i seconds before joining ^3a new team.\n\" 3", (int)(5 - ((level.time - client->pers.enterTime)/1000))));
			return qfalse;
		}
	}*/
	// dhm
  
	//
	// execute the team change
	//


	// DHM - Nerve
	// OSP
	if(team != TEAM_SPECTATOR) {
		client->pers.initialSpawn = qfalse;
		// no MV in-game
		if(client->pers.mvCount > 0) {
			G_smvRemoveInvalidClients(ent, TEAM_AXIS);
			G_smvRemoveInvalidClients(ent, TEAM_ALLIES);
		}
	}

	// he starts at 'base'
	// RF, in single player, bots always use regular spawn points
	if (!((g_gametype.integer == GT_SINGLE_PLAYER || g_gametype.integer == GT_COOP) && (ent->r.svFlags & SVF_BOT))) {
		client->pers.teamState.state = TEAM_BEGIN;
	}
	
	if(oldTeam != TEAM_SPECTATOR && !(client->ps.pm_flags & PMF_LIMBO)) {
		/* Original SetTeam 0x5d94e: no-kill applies only while alive;
		 * flags and both sprees still end before the team is changed. */
		ent->flags &= ~FL_GODMODE;
		if(!G_NITMOD_LegacyCvarInteger("g_teamChangeKills", 1) && ent->health > 0) {
			client->ps.stats[STAT_HEALTH] = ent->health;
			G_NITMOD_DropTeamChangeObjective(ent);
			G_NITMOD_EndReviveSpree(ent, ent);
			NITMOD_UpdateKillSpree(ent, ent);
		} else {
			client->ps.stats[STAT_HEALTH] = ent->health = 0;
			player_die(ent, ent, ent, 100000, MOD_SWITCHTEAM);
		}
	}
	// they go to the end of the line for tournements
	if ( team == TEAM_SPECTATOR ) {
		client->sess.spectatorTime = level.time;
		if(!client->sess.referee) client->pers.invite = 0;
		if(team != oldTeam) G_smvAllRemoveSingleClient(ent - g_entities);
	}

	G_LeaveTank( ent, qfalse, qfalse );
	G_RemoveClientFromFireteams( clientNum, qtrue, qfalse );
	if( g_landminetimeout.integer ) {
		G_ExplodeMines( ent );
	}
	if(oldTeam != team && G_NITMOD_LegacyCvarInteger("n_tripmineTimeout", 1)) {
		G_NITMOD_RemoveTripmines(ent);
	}
	G_FadeItems(ent, MOD_SATCHEL);

	// remove ourself from teamlists
	{
		int i;
		mapEntityData_t	*mEnt;
		mapEntityData_Team_t *teamList;

		for( i = 0; i < 2; i++ ) {
			teamList = &mapEntityData[i];

			if((mEnt = G_FindMapEntityData(&mapEntityData[0], ent-g_entities)) != NULL) {
				G_FreeMapEntityData( teamList, mEnt );
			}

			mEnt = G_FindMapEntityDataSingleClient( teamList, NULL, ent->s.number, -1 );
			
			while( mEnt ) {
				mapEntityData_t	*mEntFree = mEnt;

				mEnt = G_FindMapEntityDataSingleClient( teamList, mEnt, ent->s.number, -1 );

				G_FreeMapEntityData( teamList, mEntFree );
			}
		}
	}
	client->sess.spec_team = 0;
	client->sess.sessionTeam = team;
	client->sess.spectatorState = specState;
	client->sess.spectatorClient = specClient;
	client->pers.ready = qfalse;

	// (l)users will spam spec messages... honest!
	if(team != oldTeam) {
		gentity_t* tent = G_PopupMessage( PM_TEAM );
		tent->s.effect2Time = team;
		tent->s.effect3Time = clientNum;
		tent->s.density = 0;
	}

	if( setweapons ) {
		G_NITMOD_RefreshTeamPopulation();
		G_SetClientWeapons( ent, w1, w2, qfalse );
	}

	// get and distribute relevent paramters
	G_UpdateCharacter( client );			// FIXME : doesn't ClientBegin take care of this already?
	ClientUserinfoChanged( clientNum );

	ClientBegin( clientNum );
	
	// ydnar: restore old respawn count (players cannot jump from team to team to regain lives)
	if(respawnsLeft >= 0 && oldTeam != TEAM_SPECTATOR) {
		client->ps.persistant[ PERS_RESPAWNS_LEFT ] = respawnsLeft;
	}

	G_verifyMatchState(oldTeam);
	BotRecordTeamChange( clientNum );

	// Reset stats when changing teams
	if(team != oldTeam) {
		G_deleteStats(clientNum);
	}

	G_UpdateSpawnCounts();

	if( g_gamestate.integer == GS_PLAYING && ( client->sess.sessionTeam == TEAM_AXIS || client->sess.sessionTeam == TEAM_ALLIES ) ) {
		if(g_gametype.integer == GT_WOLF_LMS && level.numTeamClients[0] > 0 && level.numTeamClients[1] > 0) {
			trap_SendServerCommand( clientNum, "cp \"Will spawn next round, please wait.\n\"" );
			limbo(ent, qfalse);
			return(qfalse);
		} else {
			int i;
			int x = client->sess.sessionTeam - TEAM_AXIS;

			for( i = 0; i < MAX_COMMANDER_TEAM_SOUNDS; i++ ) {
				if( level.commanderSounds[ x ][ i ].index ) {
					gentity_t* tent = G_TempEntity( client->ps.origin, EV_GLOBAL_CLIENT_SOUND ); 
					tent->s.eventParm = level.commanderSounds[ x ][ i ].index - 1;
					tent->s.teamNum = clientNum;
				}
			}
		}
	}

	ent->client->pers.autofireteamCreateEndTime = 0;
	ent->client->pers.autofireteamJoinEndTime = 0;

	if( client->sess.sessionTeam == TEAM_AXIS || client->sess.sessionTeam == TEAM_ALLIES ) {
		if( g_autoFireteams.integer ) {
			fireteamData_t* ft = G_FindFreePublicFireteam( client->sess.sessionTeam );

			if( ft ) {
				trap_SendServerCommand( ent-g_entities, "aftj -1" );
				ent->client->pers.autofireteamJoinEndTime = level.time + 20500;

//				G_AddClientToFireteam( ent-g_entities, ft->joinOrder[0] );
			} else {
				trap_SendServerCommand( ent-g_entities, "aftc -1" );
				ent->client->pers.autofireteamCreateEndTime = level.time + 20500;
			}
		}
	}

	/* Original successful SetTeam tail 0x5e03b: choose the current team
	 * inactivity cvar, then persist the successful transition timestamp. */
	{
		int seconds = (client->sess.sessionTeam == TEAM_AXIS || client->sess.sessionTeam == TEAM_ALLIES) ?
			g_inactivity.integer : g_spectatorInactivity.integer;
		unsigned int deadline = (unsigned int)level.time + (seconds ? (unsigned int)seconds * 1000u : 60000u);
		client->inactivityTime = deadline <= 0x7fffffffu ? (int)deadline : -1 - (int)(~deadline);
		client->switchTeamTime = level.time;
	}
	return qtrue;
}

/*
=================
StopFollowing

If the client being followed leaves the game, or you just want to drop
to free floating spectator mode
=================
*/
void StopFollowing( gentity_t *ent ) {
	// ATVI Wolfenstein Misc #474
	// divert behaviour if TEAM_SPECTATOR, moved the code from SpectatorThink to put back into free fly correctly
	// (I am not sure this can be called in non-TEAM_SPECTATOR situation, better be safe)
	if( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		// drop to free floating, somewhere above the current position (that's the client you were following)
		vec3_t pos, angle;
		gclient_t	*client = ent->client;
		VectorCopy(client->ps.origin, pos); 
//		pos[2] += 16; // Gordon: removing for now
		VectorCopy(client->ps.viewangles, angle);
		// Need this as it gets spec mode reset properly
		SetTeam( ent, "s", qtrue, -1, -1, qfalse );
		VectorCopy(pos, client->ps.origin);
		SetClientViewAngle(ent, angle);		
	} else {
		// legacy code, FIXME: useless?
		// Gordon: no this is for limbo i'd guess
		ent->client->sess.spectatorState = SPECTATOR_FREE;
		ent->client->ps.clientNum = ent - g_entities;
	}
}

int G_NumPlayersWithWeapon( weapon_t weap, team_t team ) {
	int i, j, cnt = 0;

	for( i = 0; i < level.numConnectedClients; i++ ) {
		j = level.sortedClients[i];

		if( level.clients[j].sess.playerType != PC_SOLDIER ) {
			continue;
		}

		if( level.clients[j].sess.sessionTeam != team ) {
			continue;
		}

		if( level.clients[j].sess.latchPlayerWeapon != weap && level.clients[j].sess.playerWeapon != weap ) {
			continue;
		}

		cnt++;
	}

	return cnt;
}

int G_NumPlayersOnTeam( team_t team ) {
	int i, j, cnt = 0;

	for( i = 0; i < level.numConnectedClients; i++ ) {
		j = level.sortedClients[i];

		if( level.clients[j].sess.sessionTeam != team ) {
			continue;
		}

		cnt++;
	}

	return cnt;
}

qboolean G_IsHeavyWeapon( weapon_t weap ) {
	int i;

	for( i = 0; i < NUM_HEAVY_WEAPONS; i++ ) {
		if( bg_heavyWeapons[i] == weap ) {
			return qtrue;
		}
	}

	return qfalse;
}

qboolean G_IsWeaponDisabled( gentity_t* ent, weapon_t weapon ) {
	int count, wcount;
	nitmodWeaponPolicyResult_t policy;
	if(!ent || !ent->client || weapon < WP_NONE || weapon >= WP_NUM_WEAPONS)
		return qtrue;
	/* Spawn checks are silent; selection publishes its own denial below.
	 * Keep native behavior if reconstruction inputs are unavailable. */
	policy = G_NITMOD_EvaluateServerWeaponPolicy(ent, weapon, 0, 1);
	if(policy.limit != NITMOD_LIMIT_INVALID && policy.decision != NITMOD_WEAPON_DEFER)
		return policy.decision == NITMOD_WEAPON_DENY;

	if( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		return qtrue;
	}

	if( !G_IsHeavyWeapon( weapon ) ) {
		return qfalse;
	}

	count =		G_TeamCount( ent, -1 );
	wcount =	G_TeamCount( ent, weapon );

	if( wcount >= ceil( count * g_heavyWeaponRestriction.integer * 0.01f ) ) {
		return qtrue;
	}

	return qfalse;
}

void G_SetClientWeapons( gentity_t* ent, weapon_t w1, weapon_t w2, qboolean updateclient ) {
	qboolean changed = qfalse;
	if(!ent || !ent->client || w1 < WP_NONE || w1 >= WP_NUM_WEAPONS ||
		w2 < WP_NONE || w2 >= WP_NUM_WEAPONS) return;
	/* Shared with setclass: primary denial clears its latch, secondary is
	 * retained, and clientinfo is published only for an actual change. */
	if(G_NITMOD_SetClientWeapons(ent, w1, w2, updateclient) >= 0) return;

	if( ent->client->sess.latchPlayerWeapon2 != w2 ) {
		ent->client->sess.latchPlayerWeapon2 = w2;
		changed = qtrue;
	}

	if( !G_IsWeaponDisabled( ent, w1 ) ) {
		if( ent->client->sess.latchPlayerWeapon != w1 ) {
			ent->client->sess.latchPlayerWeapon = w1;
			changed = qtrue;
		}		
	} else {
		if( ent->client->sess.latchPlayerWeapon != 0 ) {
			ent->client->sess.latchPlayerWeapon = 0;
			changed = qtrue;
		}		
	}

	if( updateclient && changed ) {
		ClientUserinfoChanged( ent-g_entities );
	}
}


/*
=================
Cmd_Team_f
=================
*/
void Cmd_Team_f( gentity_t *ent, unsigned int dwCommand, qboolean fValue ) {
	char		s[MAX_TOKEN_CHARS];
	char		ptype[4];
	char		weap[4], weap2[4];
	weapon_t	w, w2;

	if ( trap_Argc() < 2 ) {
		char *pszTeamName;

		switch ( ent->client->sess.sessionTeam ) {
			case TEAM_ALLIES:
				pszTeamName = "Allies";
				break;
			case TEAM_AXIS:
				pszTeamName = "Axis";
				break;
			case TEAM_SPECTATOR:
				pszTeamName = "Spectator";
				break;
			case TEAM_FREE:
			default:
				pszTeamName = "Free";
				break;
		}

		CP(va("print \"%s team\n\"", pszTeamName));
		return;
	}

	trap_Argv( 1, s,		sizeof( s		));
	trap_Argv( 2, ptype,	sizeof( ptype	));
	trap_Argv( 3, weap,		sizeof( weap	));
	trap_Argv( 4, weap2,	sizeof( weap2	));

	w =		atoi( weap );
	w2 =	atoi( weap2 );

	ent->client->sess.latchPlayerType =	atoi( ptype );
	if( ent->client->sess.latchPlayerType < PC_SOLDIER || ent->client->sess.latchPlayerType > PC_COVERTOPS ) {
		ent->client->sess.latchPlayerType = PC_SOLDIER;
	}

	if( ent->client->sess.latchPlayerType < PC_SOLDIER || ent->client->sess.latchPlayerType > PC_COVERTOPS ) {
		ent->client->sess.latchPlayerType = PC_SOLDIER;
	}

	{
		int selected = NITMOD_SelectAvailableClass(ent, ent->client->sess.latchPlayerType);
		if(selected < 0) {
			SetTeam(ent, "spectator", qtrue, -1, -1, qfalse);
			return;
		}
		if(selected != ent->client->sess.latchPlayerType)
			ent->client->sess.playerType = selected;
		ent->client->sess.latchPlayerType = selected;
	}
	if( !SetTeam( ent, s, qfalse, w, w2, qtrue ) ) {
		G_NITMOD_RefreshTeamPopulation();
		G_SetClientWeapons( ent, w, w2, qtrue );
	}
}


void Cmd_SetWeapons_f( gentity_t* ent, unsigned int dwCommand, qboolean fValue ) {
}



// START Mad Doc - TDF
/*
=================
Cmd_TeamBot_f
=================
*/
void Cmd_TeamBot_f(gentity_t *foo)
{
	char		ptype[4], weap[4], fireteam[4];
	char entNumStr[4];
	int entNum;
	char *weapon;
	char weaponBuf[MAX_INFO_STRING];
	char userinfo[MAX_INFO_STRING];

	gentity_t *ent;

	trap_Argv( 1, entNumStr, sizeof( entNumStr ) );
	entNum = atoi(entNumStr);

	ent = g_entities + entNum;

	trap_Argv( 3, ptype, sizeof( ptype ) );
	trap_Argv( 4, weap, sizeof( weap ) );
	trap_Argv( 5, fireteam, sizeof( fireteam) );



	ent->client->sess.latchPlayerType = atoi( ptype );
	ent->client->sess.latchPlayerWeapon = atoi( weap );
	ent->client->sess.latchPlayerWeapon2 = 0;
	ent->client->sess.playerType = atoi( ptype );
	ent->client->sess.playerWeapon = atoi( weap );

	// remove any weapon info from the userinfo, so SetWolfSpawnWeapons() doesn't reset the weapon as that
	trap_GetUserinfo(entNum, userinfo, sizeof(userinfo) );
		
	weapon = Info_ValueForKey( userinfo, "pWeapon");
	if (weapon[0])
	{
		Q_strncpyz(weaponBuf, weapon, sizeof(weaponBuf));
		Info_RemoveKey(userinfo, "pWeapon");
		trap_SetUserinfo(entNum, userinfo);
	}

 	SetWolfSpawnWeapons( ent->client ); 
}

// END Mad Doc - TDF
/*
=================
Cmd_Follow_f
=================
*/
/*
 * Recovered from the original qagame (Cmd_Follow_f @ 0x77f30).
 *
 * Differences against the upstream ET 2.60 body that shipped in
 * nitmod-master:
 *   - the name is resolved with ClientNumbersFromString(), not
 *     ClientNumberFromString(), so partial names are accepted;
 *   - more than one match answers "Partial Name Matches more than 1
 *     Player." instead of "User ... is not on the server";
 *   - a team player may only follow a member of their own team
 *     ("Can't follow a player on an enemy team!");
 *   - the "team is empty" test runs *before* the spec_team toggle.
 */
void Cmd_Follow_f( gentity_t *ent, unsigned int dwCommand, qboolean fValue ) {
	int			i;
	int			matches[MAX_CLIENTS];
	char		arg[MAX_STRING_CHARS];
	gclient_t	*cl = ent->client;

	if ( trap_Argc() != 2 ) {
		if ( cl->sess.spectatorState == SPECTATOR_FOLLOW ) {
			StopFollowing( ent );
		}
		return;
	}

	if ( ( (unsigned)( cl->sess.sessionTeam - 1 ) < 2 ) &&
		 !( cl->ps.pm_flags & PMF_LIMBO ) ) {
		trap_SendServerCommand( ent-g_entities, "print \"Can\\'t follow while not in limbo if on a team!\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	i = ClientNumbersFromString( arg, matches );

	if ( i > 1 ) {
		trap_SendServerCommand( ent-g_entities, "print \"Partial Name Matches more than 1 Player.\n\"" );
		return;
	}

	if ( i == 0 ) {
		if ( !Q_stricmp( arg, "allies" ) ) {
			i = TEAM_ALLIES;
		} else if ( !Q_stricmp( arg, "axis" ) ) {
			i = TEAM_AXIS;
		} else {
			return;
		}

		/* Only a player already on a team is restricted to that team. */
		if ( ( (unsigned)( cl->sess.sessionTeam - 1 ) < 2 ) &&
			 cl->sess.sessionTeam != i ) {
			trap_SendServerCommand( ent-g_entities, "print \"Can\\'t follow a player on an enemy team!\n\"" );
			return;
		}

		if ( !TeamCount( ent - g_entities, i ) ) {
			CP(va("print \"The %s team %s empty!  Follow command ignored.\n\"", aTeams[i],
				( cl->sess.sessionTeam != i ) ? "would be" : "is" ) );
			return;
		}

		if ( (unsigned)cl->sess.spec_team == (unsigned)i ) {
			cl->sess.spec_team = 0;
			CP(va("print \"%s team spectating is now disabled.\n\"", aTeams[i]));
		} else if ( !teamInfo[i].spec_lock || ( cl->sess.spec_invite & i ) ) {
			cl->sess.spec_team = i;
			CP(va("print \"Spectator follow is now locked on the %s team.\n\"", aTeams[i]));
			Cmd_FollowCycle_f( ent, 1 );
		} else {
			CP(va("print \"Sorry, the %s team is locked from spectators.\n\"", aTeams[i]));
		}

		return;
	}

	i = matches[0];

	if ( ( (unsigned)( cl->sess.sessionTeam - 1 ) < 2 ) &&
		 cl->sess.sessionTeam != level.clients[i].sess.sessionTeam ) {
		trap_SendServerCommand( ent-g_entities, "print \"Can\\'t follow a player on an enemy team!\n\"" );
		return;
	}

	// can't follow self
	if ( &level.clients[ i ] == cl ) return;

	// can't follow another spectator
	if ( level.clients[ i ].sess.sessionTeam == TEAM_SPECTATOR ) return;
	if ( level.clients[ i ].ps.pm_flags & PMF_LIMBO ) return;

	// OSP - can't follow a player on a speclocked team, unless allowed
	if ( !G_allowFollow( ent, level.clients[i].sess.sessionTeam ) ) {
		CP(va("print \"Sorry, the %s team is locked from spectators.\n\"", aTeams[level.clients[i].sess.sessionTeam]));
		return;
	}

	/* The reference build sends the follow request and lets the server
	 * state machine handle placement; don't force the client to spectator
	 * here. */
	cl->sess.spectatorState = SPECTATOR_FOLLOW;
	cl->sess.spectatorClient = i;
}

/*
=================
Cmd_FollowCycle_f
=================
*/
void Cmd_FollowCycle_f( gentity_t *ent, int dir ) {
	int		clientnum;
	int		original;

	// first set them to spectator
	if (( ent->client->sess.spectatorState == SPECTATOR_NOT ) && (!( ent->client->ps.pm_flags & PMF_LIMBO)) ) { // JPW NERVE for limbo state
		SetTeam( ent, "spectator", qfalse, -1, -1, qfalse );
	}

	if ( dir != 1 && dir != -1 ) {
		G_Error( "Cmd_FollowCycle_f: bad dir %i", dir );
	}

	clientnum = ent->client->sess.spectatorClient;
	original = clientnum;
	do {
		clientnum += dir;
		if ( clientnum >= level.maxclients ) {
			clientnum = 0;
		}
		if ( clientnum < 0 ) {
			clientnum = level.maxclients - 1;
		}

		// can only follow connected clients
		if ( level.clients[ clientnum ].pers.connected != CON_CONNECTED ) {
			continue;
		}

		// can't follow another spectator
		if ( level.clients[ clientnum ].sess.sessionTeam == TEAM_SPECTATOR ) {
			continue;
		}

		// JPW NERVE -- couple extra checks for limbo mode
		if (ent->client->ps.pm_flags & PMF_LIMBO) {
			if (level.clients[clientnum].ps.pm_flags & PMF_LIMBO)
				continue;
			if (level.clients[clientnum].sess.sessionTeam != ent->client->sess.sessionTeam)
				continue;
		}

		if (level.clients[clientnum].ps.pm_flags & PMF_LIMBO)
			continue;

		// OSP
		if(!G_desiredFollow(ent, level.clients[clientnum].sess.sessionTeam))
			continue;

		// this is good, we can use it
		ent->client->sess.spectatorClient = clientnum;
		ent->client->sess.spectatorState = SPECTATOR_FOLLOW;
		return;
	} while ( clientnum != original );

	// leave it where it was
}


/*======================
G_EntitySound
	Mad Doc xkan, 11/06/2002 -

	Plays a sound (wav file or sound script) on this entity

	Note that calling G_AddEvent(..., EV_GENERAL_SOUND, ...) has the danger of
	the event never getting through to the client because the entity might not
	be visible (unless it has the SVF_BROADCAST flag), so if you want to make sure
	the sound is heard, call this function instead.
======================*/
void G_EntitySound( 
	gentity_t *ent,			// entity to play the sound on
	const char *soundId,	// sound file name or sound script ID
	int volume)				// sound volume, only applies to sound file name call
							//   for sound script, volume is currently always 127.
{
	trap_SendServerCommand( -1, va("entitySound %d %s %d %i %i %i normal", ent->s.number, soundId, volume,
		(int)ent->s.pos.trBase[0], (int)ent->s.pos.trBase[1], (int)ent->s.pos.trBase[2] ));
}

/*======================
G_EntitySoundNoCut
	Mad Doc xkan, 1/16/2003 -

	Similar to G_EntitySound, but do not cut this sound off

======================*/
void G_EntitySoundNoCut( 
	gentity_t *ent,			// entity to play the sound on
	const char *soundId,	// sound file name or sound script ID
	int volume)				// sound volume, only applies to sound file name call
							//   for sound script, volume is currently always 127.
{
	trap_SendServerCommand( -1, va("entitySound %d %s %d %i %i %i noCut", ent->s.number, soundId, volume,
		(int)ent->s.pos.trBase[0], (int)ent->s.pos.trBase[1], (int)ent->s.pos.trBase[2] ));
}


/*
==================
G_Say
==================
*/
#define	MAX_SAY_TEXT	150

void G_SayTo( gentity_t *ent, gentity_t *other, int mode, int color, const char *name, const char *message, qboolean localize )
{
	if( !other || !other->inuse || !other->client ) {
		return;
	}
	if((mode == SAY_TEAM || mode == SAY_TEAMNL) && !OnSameTeam(ent, other)) {
		return;
	}

	// NERVE - SMF - if spectator, no chatting to players in WolfMP
	if ( match_mutespecs.integer > 0 && ent->client->sess.referee == 0 &&	// OSP
		(( ent->client->sess.sessionTeam == TEAM_FREE && other->client->sess.sessionTeam != TEAM_FREE ) ||
		( ent->client->sess.sessionTeam == TEAM_SPECTATOR && other->client->sess.sessionTeam != TEAM_SPECTATOR ))) {
		return;
	} else {
		if ( mode == SAY_BUDDY ) { 	// send only to people who have the sender on their buddy list
			if(ent->s.clientNum != other->s.clientNum) {
				fireteamData_t *ft1, *ft2;
				if(!G_IsOnFireteam( other-g_entities, &ft1 )) {
					return;
				}
				if(!G_IsOnFireteam( ent-g_entities, &ft2 )) {
					return;
				}
				if(ft1 != ft2) {
					return;
				}
			}
		}

		{
			/* Original G_SayTo: encode again, or the engine turns '%' into '.'. */
			char escaped[MAX_STRING_CHARS];
			const char *sent = NITMOD_EncodeText(message, escaped, sizeof(escaped)) ? escaped : message;
			trap_SendServerCommand( other-g_entities, va("%s \"%s%c%c%s\" %i %i", mode == SAY_TEAM || mode == SAY_BUDDY ? "tchat" : "chat", name, Q_COLOR_ESCAPE, color, sent, (int)(ent-g_entities), localize ));
		}
		/* Original G_SayTo: every recipient that passed the filters also gets the chat event. */
		Bot_Event_ChatMessage( other - g_entities, ent, mode, message );
	}
}

/* Original G_ShortcutSanitize changes ten known bracket codes in names;
 * G_Shortcuts copies the resulting name into a 36-byte field. */
static const char *G_NITMOD_ShortcutName( const char *name ) {
	static char clean[150];
	int i;
	Q_strncpyz(clean, name, sizeof(clean));
	for( i = 0; clean[i]; ++i ) {
		if( clean[i] == '[' && clean[i + 1] && clean[i + 2] == ']' &&
			strchr("adhklnrpsw", clean[i + 1]) ) {
			clean[i] = '(';
			clean[i + 2] = ')';
			i += 2;
		}
	}
	/* Sanitize before shortening, as in the original two-copy sequence. */
	clean[35] = '\0';
	return clean;
}

static const char *G_NITMOD_ShortcutValue( gentity_t *ent, char code )
{
	static char label[32];
	gitem_t *item;
	int weapon;
	int ammo;
	int clientNum = -1;

	switch( code ) {
	case 'a': clientNum = ent->client->pers.nitmodLastAmmoClient; break;
	case 'd': clientNum = ent->client->pers.nitmodLastKillerClient; break;
	case 'h': clientNum = ent->client->pers.nitmodLastHealthClient; break;
	case 'k': clientNum = ent->client->pers.nitmodLastKilledClient; break;
	case 'r': clientNum = ent->client->pers.nitmodLastReviverClient; break;
	case 'p':
		clientNum = ent->client->ps.identifyClient;
		if( clientNum >= 0 && clientNum < level.maxclients &&
			g_entities[clientNum].client && !OnSameTeam(ent, &g_entities[clientNum]) ) {
			clientNum = -1;
		}
		break;
	case 'l':
		/* G_Shortcuts uses playerState origin and a 32-byte location field. */
		Q_strncpyz(label, BG_GetLocationString(ent->client->ps.origin), sizeof(label));
		return label;
	case 'n': return G_NITMOD_ShortcutName(ent->client->pers.netname);
	case 's': return va("%i", ent->health < 0 ? 0 : ent->health);
	case 'w':
		weapon = ent->client->ps.weapon;
		if( weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS ) return "Nothing";
		item = BG_FindItemForWeapon(weapon);
		Q_strncpyz(label, item && item->pickup_name ? item->pickup_name : "Nothing", sizeof(label));
		return label;
	case 't':
		weapon = ent->client->ps.weapon;
		if( weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS ) {
			return "0";
		}
		/* Original G_Shortcuts excludes knife reserve, not its clip. */
		ammo = (weapon == WP_KNIFE ? 0 : ent->client->ps.ammo[BG_FindAmmoForWeapon(weapon)]) +
			ent->client->ps.ammoclip[BG_FindClipForWeapon(weapon)];
		return va("%i", ammo);
	default: return NULL;
	}

	if( clientNum >= 0 && clientNum < level.maxclients &&
		g_entities[clientNum].inuse && g_entities[clientNum].client &&
		g_entities[clientNum].client->pers.connected == CON_CONNECTED ) {
		return G_NITMOD_ShortcutName(g_entities[clientNum].client->pers.netname);
	}
	return "*unknown*";
}

static void G_NITMOD_ExpandChatShortcuts( gentity_t *ent, const char *input,
	char *output, int outputSize )
{
	const char *value;
	int used = 0;

	if( !ent || !ent->client || !G_NITMOD_LegacyCvarInteger("g_shortcuts", 1) ) {
		Q_strncpyz(output, input, outputSize);
		return;
	}

	while( *input && used < outputSize - 1 ) {
		if( input[0] == '[' && input[1] && input[2] == ']' &&
			(value = G_NITMOD_ShortcutValue(ent, input[1])) != NULL ) {
			while( *value && used < outputSize - 1 ) output[used++] = *value++;
			input += 3;
			continue;
		}
		output[used++] = *input++;
	}
	output[used] = '\0';
}

void G_NITMOD_ExpandCommandShortcuts( gentity_t *ent, const char *input,
	char *output, int outputSize )
{
	const char *value;
	int used = 0;

	if( !ent || !ent->client || !G_NITMOD_LegacyCvarInteger("g_shortcuts", 1) ) {
		Q_strncpyz(output, input, outputSize);
		return;
	}

	while( *input && used < outputSize - 1 ) {
		if( input[0] == '[' && input[1] && input[2] == ']' &&
			(value = G_NITMOD_ShortcutValue(ent, input[1])) != NULL ) {
			while( *value && used < outputSize - 1 ) {
                char c=*value++;
                if(c!=';' && c!='\n' && c!='\r' && c!='"' && c!='\\') output[used++]=c;
            }
			input += 3;
			continue;
		}
		output[used++] = *input++;
	}
	output[used] = '\0';
}

/* G_CensorPenalize, original qagame ELF 0x51660. */
static void G_NITMOD_ApplyCensorPenalty( gentity_t *ent )
{
	int penalty;
	qboolean playable;
	if(!ent || !ent->client) return;
	penalty = G_NITMOD_LegacyCvarInteger("g_censorPenalty", 1);
	playable = ent->health >= 0 && !(ent->client->ps.pm_flags & PMF_LIMBO) &&
		ent->client->sess.sessionTeam != TEAM_SPECTATOR && !level.match_pause;

	if( playable && (penalty & 64) ) {
		ent->client->ps.eFlags |= NITMOD_EF_POISONED;
		ent->client->nitmodPoisonAttacker = ent->s.number;
		ent->client->nitmodPoisonStacks = 1;
		trap_SendServerCommand(-1, va(
			"pop \"^8CENSOR WARNING: ^7%s ^7poisoned his dirty mouth.\"",
			ent->client->pers.netname));
	}
	if( playable && (penalty & 32) ) {
		G_BurnMeGood(ent, ent);
		trap_SendServerCommand(-1, va(
			"pop \"^8CENSOR WARNING: ^7%s ^7burned his tongue.\"",
			ent->client->pers.netname));
	}
	if( (penalty & 16) && ent->client->sess.sessionTeam != TEAM_SPECTATOR ) {
		trap_SendServerCommand(ent - g_entities,
			"pop \"^8CENSOR WARNING: ^7Watch your mouth! You have lost 10 XP.\"");
		G_LoseSkillPoints(ent, BG_ClassSkillForClass(ent->client->sess.playerType), 10.f);
	}
	if( penalty & 8 ) {
		int duration = G_NITMOD_LegacyCvarInteger("g_censorMuteTime", 0);
		trap_SendConsoleCommand(EXEC_APPEND,
			va("!mute %i %d CensorPenalty\n", (int)(ent - g_entities), duration));
		/* Block chat immediately; the queued admin command persists the mute. */
		ent->client->sess.muted = qtrue;
		ent->client->sess.nitmodCensorMuteTime = level.time;
		ent->client->nitmodMuteUntil = 0;
		trap_SendServerCommand(ent - g_entities, va(
			"print \"^9You've been auto-muted for %d seconds for language.\n\"", duration));
		trap_SendServerCommand(-1, va(
			"pop \"^8CENSOR WARNING: ^7%s^9 has been auto-muted for %d seconds.\"",
			ent->client->pers.netname, duration));
	}
	/* The original resets health and mounted-weapon state before MOD_CENSORED.
	 * Gib takes precedence even when its playable-state guard rejects it. */
	if( penalty & 1 ) {
		if(playable && ent->health > 0) {
			ent->flags &= ~FL_GODMODE;
			ent->client->ps.stats[STAT_HEALTH] = ent->health = -500;
			ent->client->ps.persistant[PERS_HWEAPON_USE] = 0;
			player_die(ent, ent, ent, g_gamestate.integer == GS_PLAYING ? 100000 : 135,
				MOD_CENSORED);
		}
	} else if( penalty & 4 ) {
		ent->flags &= ~FL_GODMODE;
		ent->client->ps.stats[STAT_HEALTH] = ent->health = 0;
		ent->client->ps.persistant[PERS_HWEAPON_USE] = 0;
		G_Damage(ent, ent, ent, NULL, NULL, ent->health, 0, MOD_CENSORED);
	}
}

void G_Say( gentity_t *ent, gentity_t *target, int mode, const char *chatText ) {
	int			j;
	gentity_t	*other;
	int			color;
	char		name[64];
	// don't let text be too long for malicious reasons
	char		text[MAX_SAY_TEXT], filtered[MAX_SAY_TEXT];
	qboolean	localize = qfalse;
	char		*loc;

	{
		/* Original G_Say: decode the "=XY" chat protocol before logging. */
		char decoded[MAX_STRING_CHARS];
		char *c;
		Q_strncpyz(decoded, chatText, sizeof(decoded));
		NITMOD_DecodeText(decoded);
		for(c = decoded; *c; ++c) if(*c == '"') *c = '\'';
		Q_strncpyz(filtered, decoded, sizeof(filtered));
	}
	if(!G_NITMOD_AdminPrivilege((int)(ent - g_entities), "nocensorflood") &&
		G_NITMOD_CensorText("g_censor", filtered, sizeof(filtered))) {
		G_NITMOD_ApplyCensorPenalty(ent);
	}
	G_NITMOD_ExpandChatShortcuts(ent, filtered, text, sizeof(text));

	switch ( mode ) {
	default:
	case SAY_ALL:
		G_LogPrintf( "say: %s: %s\n", ent->client->pers.netname, text );
		Com_sprintf (name, sizeof(name), "%s%c%c: ", ent->client->pers.netname, Q_COLOR_ESCAPE, COLOR_WHITE );
		color = COLOR_GREEN;
		break;
	case SAY_BUDDY:
		localize = qtrue;
		G_LogPrintf( "saybuddy: %s: %s\n", ent->client->pers.netname, text );
		loc = BG_GetLocationString( ent->r.currentOrigin );
		Com_sprintf (name, sizeof(name), "[lof](%s%c%c) (%s): ", ent->client->pers.netname, Q_COLOR_ESCAPE, COLOR_WHITE, loc);
		color = COLOR_YELLOW;
		break;
	case SAY_TEAM:
		localize = qtrue;
		G_LogPrintf( "sayteam: %s: %s\n", ent->client->pers.netname, text );
		loc = BG_GetLocationString( ent->r.currentOrigin );
		Com_sprintf (name, sizeof(name), "[lof](%s%c%c) (%s): ", ent->client->pers.netname, Q_COLOR_ESCAPE, COLOR_WHITE, loc);
		color = COLOR_CYAN;
		break;
	case SAY_TEAMNL:
		G_LogPrintf( "sayteamnl: %s: %s\n", ent->client->pers.netname, text );
		Com_sprintf (name, sizeof(name), "(%s^7): ", ent->client->pers.netname);
		color = COLOR_CYAN;
		break;
	}


	if ( target ) {
		if( !COM_BitCheck( target->client->sess.ignoreClients, ent - g_entities ) ) {
			G_SayTo( ent, target, mode, color, name, text, localize );
		}
		return;
	}

	// echo the text to the console
	if ( g_dedicated.integer ) {
		G_Printf( "%s%s\n", name, text);
	}

	// send it to all the apropriate clients
	for(j=0; j<level.numConnectedClients; j++) {
		other = &g_entities[level.sortedClients[j]];
		if( !COM_BitCheck( other->client->sess.ignoreClients, ent - g_entities ) ) {
			G_SayTo( ent, other, mode, color, name, text, localize );
		}
	}
}


/* Original ClientIsFlooding's Lua query does not consume a command. */
static qboolean G_NITMOD_CheckClientFlood(gentity_t *ent, qboolean queryOnly) {
	clientPersistant_t *pers;
	if(!ent || !ent->client || !G_NITMOD_LegacyCvarInteger("g_floodprotect", 1))
		return qfalse;
	pers = &ent->client->pers;
	if(!queryOnly && (int)((unsigned int)level.time - (unsigned int)pers->nitmodFloodWindowTime) > 30000)
		pers->nitmodFloodWindowTime = level.time;
	if(pers->nitmodFloodNextTime > level.time) return qtrue;
	if(!G_NITMOD_AdminPrivilege((int)(ent - g_entities), "nocensorflood") &&
		(int)((unsigned int)level.time - (unsigned int)pers->nitmodFloodWindowTime) <= 30000 &&
		pers->nitmodFloodCount > G_NITMOD_LegacyCvarInteger("g_floodthreshold", 6)) {
		if(!queryOnly) pers->nitmodFloodNextTime = (int)((unsigned int)level.time + 500u);
		return qtrue;
	}
	if(!queryOnly) {
		pers->nitmodFloodCount = (int)((unsigned int)pers->nitmodFloodCount + 1u);
		pers->nitmodFloodNextTime = (int)((unsigned int)level.time + (unsigned int)G_NITMOD_LegacyCvarInteger("g_floodWait", 1000));
	}
	return qfalse;
}

qboolean G_NITMOD_ClientIsFlooding(gentity_t *ent) {
	return G_NITMOD_CheckClientFlood(ent, qfalse);
}

qboolean G_NITMOD_ClientFloodStatus(gentity_t *ent) {
	return G_NITMOD_CheckClientFlood(ent, qtrue);
}

/*
==================
Cmd_Say_f

Reconstructed from the original qagame (Cmd_Say_f @ 0x71e30).

The original does not do any flood or mute handling here: ClientCommand owns
both and only calls Cmd_Say_f once the player is allowed to talk.  What this
function does add is the "/m", "/pm" and "/ma" chat shortcuts, which are
recognised by prefix-matching the re-concatenated command line.  That is why
the check is Q_stricmpn over ConcatArgs(0) and not trap_Argv(0).
==================
*/
void Cmd_Say_f( gentity_t *ent, int mode, qboolean arg0 )
{
	char *text;

	if ( trap_Argc() < 2 && !arg0 ) {
		return;
	}

#ifdef NITMOD_NEW_ADMIN
	if ( G_shrubbot_cmd_check( ent ) ) {
		return;
	}
#endif

	text = ConcatArgs( 0 );

	if ( G_NITMOD_LegacyCvarInteger( "g_privateMessages", 1 ) ) {
		if ( !Q_stricmpn( text, "say /m ", 7 ) ||
		     !Q_stricmpn( text, "say_team /m ", 12 ) ||
		     !Q_stricmpn( text, "say_buddy /m ", 13 ) ||
		     !Q_stricmpn( text, "say /pm ", 8 ) ||
		     !Q_stricmpn( text, "say_team /pm ", 13 ) ||
		     !Q_stricmpn( text, "say_buddy /pm ", 14 ) ) {
			G_PrivateMessage( ent );
			return;
		}
	}

	if ( !Q_stricmpn( text, "say /ma ", 8 ) ||
	     !Q_stricmpn( text, "say_team /ma ", 13 ) ||
	     !Q_stricmpn( text, "say_buddy /ma ", 14 ) ) {
		Nit_AdminChat( ent );
		return;
	}

	G_Say( ent, NULL, mode, ConcatArgs( arg0 ? 0 : 1 ) );
}


// NERVE - SMF
void G_VoiceTo( gentity_t *ent, gentity_t *other, int mode, const char *id, qboolean voiceonly, float selection ) {
	int color;
	char *cmd;

	if (!other) {
		return;
	}
	if (!other->inuse) {
		return;
	}
	if (!other->client) {
		return;
	}
	if ( mode == SAY_TEAM && !OnSameTeam(ent, other) ) {
		return;
	}

	// OSP - spec vchat rules follow the same as normal chatting rules
	if(match_mutespecs.integer > 0 && ent->client->sess.referee == 0 &&
	  ent->client->sess.sessionTeam == TEAM_SPECTATOR && other->client->sess.sessionTeam != TEAM_SPECTATOR) {
		return;
	}

	// send only to people who have the sender on their buddy list
	if ( mode == SAY_BUDDY ) {
		if(ent->s.clientNum != other->s.clientNum) {
			fireteamData_t *ft1, *ft2;
			if(!G_IsOnFireteam( other-g_entities, &ft1 )) {
				return;
			}
			if(!G_IsOnFireteam( ent-g_entities, &ft2 )) {
				return;
			}
			if(ft1 != ft2) {
				return;
			}
		}
	}

	if( mode == SAY_TEAM ) {
		color = COLOR_CYAN;
		cmd = "vtchat";
	} else if( mode == SAY_BUDDY ) {
		color = COLOR_YELLOW;
		cmd = "vbchat";
	} else {
		color = COLOR_GREEN;
		cmd = "vchat";
	}

	/* Original G_VoiceTo: a bot recipient gets the voice macro event and no vchat command. */
	if ( other->r.svFlags & SVF_BOT ) {
		Bot_Event_VoiceMacro( other - g_entities, ent, mode, id );
		return;
	}

	if (voiceonly == 2) {
		voiceonly = qfalse;
	}

	if( mode == SAY_TEAM || mode == SAY_BUDDY ) {
		CPx( other-g_entities, va("%s %d %d %d %s %i %i %i %f", cmd, voiceonly, (int)(ent - g_entities), color, id, (int)ent->s.pos.trBase[0], (int)ent->s.pos.trBase[1], (int)ent->s.pos.trBase[2], selection ));
	} else {
		CPx( other-g_entities, va("%s %d %d %d %s %f", cmd, voiceonly, (int)(ent - g_entities), color, id, selection ));
	}
}

static void G_VoiceWithText( gentity_t *ent, gentity_t *target, int mode, const char *id, const char *text, qboolean voiceonly ) {
	int			j;
	/* Original G_Voice: one variant for the entire recipient set. */
	float selection = random();

	// DHM - Nerve :: Don't allow excessive spamming of voice chats
	/* Original G_Voice 0x588ac..0x588b4 wraps before the signed clamp. */
	ent->voiceChatSquelch = (int)((unsigned int)ent->voiceChatSquelch +
		(unsigned int)ent->voiceChatPreviousTime - (unsigned int)level.time);
	ent->voiceChatPreviousTime = level.time;

	if ( ent->voiceChatSquelch < 0 )
		ent->voiceChatSquelch = 0;

	// Only do the spam check for MP
	if ( ent->voiceChatSquelch >= 30000 &&
		!G_NITMOD_AdminPrivilege((int)(ent - g_entities), "nocensorflood") ) {
		trap_SendServerCommand( ent-g_entities, "cpm \"^1Spam Protection^7: VoiceChat ignored\n\"" );
		return;
	}

	if ( g_voiceChatsAllowed.integer )
		ent->voiceChatSquelch = (int)((unsigned int)ent->voiceChatSquelch +
			(unsigned int)(34000 / g_voiceChatsAllowed.integer));
	else
		return;
	// dhm
	/* Original Nitmod sends custom text through normal chat, then suppresses
	 * the voice script's default subtitle. One-character text is ignored. */
	if( text && strlen(text) > 1 ) {
		G_Say(ent, target, mode, text);
		voiceonly = qtrue;
	}

	// OSP - Charge for the lame spam!
	/*if(mode == SAY_ALL && (!Q_stricmp(id, "DynamiteDefused") || !Q_stricmp(id, "DynamitePlanted"))) {
		return;
	}*/

	if ( target ) {
		G_VoiceTo( ent, target, mode, id, voiceonly, selection );
		return;
	}

	// echo the text to the console
	if ( g_dedicated.integer ) {
		G_Printf( "voice: %s %s\n", ent->client->pers.netname, id);
	}

	if( mode == SAY_BUDDY ) {
		char buffer[32];
		int	cls = -1, i, cnt, num;
		qboolean allowclients[MAX_CLIENTS];

		memset( allowclients, 0, sizeof( allowclients ) );

		trap_Argv( 1, buffer, 32 );

		cls = atoi( buffer );

		trap_Argv( 2, buffer, 32 );
		cnt = atoi( buffer );
		if( cnt > MAX_CLIENTS ) {
			cnt = MAX_CLIENTS;
		}

		for( i = 0; i < cnt; i++ ) {
			trap_Argv( 3 + i, buffer, 32 );

			num = atoi( buffer );
			if( num < 0 ) {
				continue;
			}
			if( num >= MAX_CLIENTS ) {
				continue;
			}

			allowclients[ num ] = qtrue;
		}

		for( j = 0; j < level.numConnectedClients; j++ ) {

			if( level.sortedClients[j] != ent->s.clientNum ) {
				if( cls != -1 && cls != level.clients[level.sortedClients[j]].sess.playerType ) {
					continue;
				}
			}

			if( cnt ) {
				if( !allowclients[ level.sortedClients[j] ] ) {
					continue;
				}
			}

			if( !COM_BitCheck( level.clients[level.sortedClients[j]].sess.ignoreClients,
				ent - g_entities ) ) {
				G_VoiceTo(ent, &g_entities[level.sortedClients[j]], mode, id, voiceonly, selection);
			}
		}
	} else {

		// send it to all the apropriate clients
		for( j = 0; j < level.numConnectedClients; j++ ) {
			if( !COM_BitCheck( level.clients[level.sortedClients[j]].sess.ignoreClients,
				ent - g_entities ) ) {
				G_VoiceTo(ent, &g_entities[level.sortedClients[j]], mode, id, voiceonly, selection);
			}
		}
	}
}

/*
==================
Cmd_Voice_f
==================
*/
void G_Voice( gentity_t *ent, gentity_t *target, int mode, const char *id, qboolean voiceonly ) {
	G_VoiceWithText(ent, target, mode, id, "", voiceonly);
}

static void Cmd_Voice_f( gentity_t *ent, int mode, qboolean arg0, qboolean voiceonly ) {
	char id[32];
	if(G_NITMOD_ClientIsFlooding(ent) &&
		!G_NITMOD_AdminPrivilege((int)(ent - g_entities), "nocensorflood")) return;
	if( mode != SAY_BUDDY ) {
		if(trap_Argc() < 2 && !arg0) {
			return;
		}
		trap_Argv(arg0 ? 0 : 1, id, sizeof(id));
		G_VoiceWithText(ent, NULL, mode, id, ConcatArgs(arg0 ? 1 : 2), voiceonly);
	} else {
		char buffer[16];
		int index;
	
		trap_Argv( 2, buffer, sizeof( buffer ) );
		index = atoi( buffer );
		if( index < 0 ) {
			index = 0;
		}
		if( index > MAX_CLIENTS ) {
			return;
		}

		if( trap_Argc() < 3 + index && !arg0 ) {
			return;
		}
		trap_Argv(arg0 ? 2 + index : 3 + index, id, sizeof(id));
		G_VoiceWithText(ent, NULL, mode, id, ConcatArgs(arg0 ? 3 + index : 4 + index), voiceonly);
	}
}

// TTimo gcc: defined but not used
#if 0
/*
==================
Cmd_VoiceTell_f
==================
*/
static void Cmd_VoiceTell_f( gentity_t *ent, qboolean voiceonly ) {
	int			targetNum;
	gentity_t	*target;
	char		*id;
	char		arg[MAX_TOKEN_CHARS];

	if ( trap_Argc () < 2 ) {
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	targetNum = atoi( arg );
	if ( targetNum < 0 || targetNum >= level.maxclients ) {
		return;
	}

	target = &g_entities[targetNum];
	if ( !target || !target->inuse || !target->client ) {
		return;
	}

	id = ConcatArgs( 2 );

	G_LogPrintf( "vtell: %s to %s: %s\n", ent->client->pers.netname, target->client->pers.netname, id );
	G_Voice( ent, target, SAY_TELL, id, voiceonly );
	// don't tell to the player self if it was already directed to this player
	// also don't send the chat back to a bot
	if ( ent != target && !(ent->r.svFlags & SVF_BOT)) {
		G_Voice( ent, ent, SAY_TELL, id, voiceonly );
	}
}
#endif

// TTimo gcc: defined but not used
#if 0
/*
==================
Cmd_VoiceTaunt_f
==================
*/
static void Cmd_VoiceTaunt_f( gentity_t *ent ) {
	gentity_t *who;
	int i;

	if (!ent->client) {
		return;
	}

	// insult someone who just killed you
	if (ent->enemy && ent->enemy->client && ent->enemy->client->lastkilled_client == ent->s.number) {
		// i am a dead corpse
		if (!(ent->enemy->r.svFlags & SVF_BOT)) {
//			G_Voice( ent, ent->enemy, SAY_TELL, VOICECHAT_DEATHINSULT, qfalse );
		}
		if (!(ent->r.svFlags & SVF_BOT)) {
//			G_Voice( ent, ent,        SAY_TELL, VOICECHAT_DEATHINSULT, qfalse );
		}
		ent->enemy = NULL;
		return;
	}
	// insult someone you just killed
	if (ent->client->lastkilled_client >= 0 && ent->client->lastkilled_client != ent->s.number) {
		who = g_entities + ent->client->lastkilled_client;
		if (who->client) {
			// who is the person I just killed
			if (who->client->lasthurt_mod == MOD_GAUNTLET) {
				if (!(who->r.svFlags & SVF_BOT)) {
//					G_Voice( ent, who, SAY_TELL, VOICECHAT_KILLGAUNTLET, qfalse );	// and I killed them with a gauntlet
				}
				if (!(ent->r.svFlags & SVF_BOT)) {
//					G_Voice( ent, ent, SAY_TELL, VOICECHAT_KILLGAUNTLET, qfalse );
				}
			} else {
				if (!(who->r.svFlags & SVF_BOT)) {
//					G_Voice( ent, who, SAY_TELL, VOICECHAT_KILLINSULT, qfalse );	// and I killed them with something else
				}
				if (!(ent->r.svFlags & SVF_BOT)) {
//					G_Voice( ent, ent, SAY_TELL, VOICECHAT_KILLINSULT, qfalse );
				}
			}
			ent->client->lastkilled_client = -1;
			return;
		}
	}

	if (g_gametype.integer >= GT_TEAM) {
		// praise a team mate who just got a reward
		for(i = 0; i < MAX_CLIENTS; i++) {
			who = g_entities + i;
			if (who->client && who != ent && who->client->sess.sessionTeam == ent->client->sess.sessionTeam) {
				if (who->client->rewardTime > level.time) {
					if (!(who->r.svFlags & SVF_BOT)) {
//						G_Voice( ent, who, SAY_TELL, VOICECHAT_PRAISE, qfalse );
					}
					if (!(ent->r.svFlags & SVF_BOT)) {
//						G_Voice( ent, ent, SAY_TELL, VOICECHAT_PRAISE, qfalse );
					}
					return;
				}
			}
		}
	}

	// just say something
//	G_Voice( ent, NULL, SAY_ALL, VOICECHAT_TAUNT, qfalse );
}
// -NERVE - SMF
#endif

/*
==================
Cmd_Where_f
==================
*/
void Cmd_Where_f( gentity_t *ent ) {
	trap_SendServerCommand( ent-g_entities, va("print \"%s\n\"", vtos( ent->s.origin ) ) );
}

/*
==================
Cmd_CallVote_f
==================
*/
qboolean Cmd_CallVote_f( gentity_t *ent, unsigned int dwCommand, qboolean fRefCommand ) {
	int		i;
	char	arg1[MAX_STRING_TOKENS];
	char	arg2[MAX_STRING_TOKENS];

	// Normal checks, if its not being issued as a referee command
	if( !fRefCommand ) {
		if( level.voteInfo.voteTime ) {
			CP("cpm \"A vote is already in progress.\n\"");
			return qfalse;
		} else if( level.intermissiontime ) {
			CP("cpm \"Cannot callvote during intermission.\n\"");
			return qfalse;
		} else if( !ent->client->sess.referee ) {
			if( voteFlags.integer == VOTING_DISABLED ) {
				CP("cpm \"Voting not enabled on this server.\n\"");
				return qfalse;
			} else if( vote_limit.integer > 0 && ent->client->pers.voteCount >= vote_limit.integer ) {
				CP(va("cpm \"You have already called the maximum number of votes (%d).\n\"", vote_limit.integer));
				return qfalse;
			} else if( ent->client->sess.sessionTeam == TEAM_SPECTATOR) {
				CP("cpm \"Not allowed to call a vote as a spectator.\n\"");
				return qfalse;
			}
		}
	}

	// make sure it is a valid command to vote on
	if(!fRefCommand && G_NITMOD_AdminPrivilege((int)(ent-g_entities),"novote")) {
		trap_SendServerCommand((int)(ent-g_entities),"ncp 32"); return qfalse;
	}
	trap_Argv( 1, arg1, sizeof( arg1 ) );
	trap_Argv( 2, arg2, sizeof( arg2 ) );

	if(strchr( arg1, ';' ) || strchr( arg2, ';' ) ) {
		char *strCmdBase = (!fRefCommand) ? "vote" : "ref command";

		G_refPrintf(ent, "Invalid %s string.", strCmdBase);
		return(qfalse);
	}


	if(trap_Argc() > 1 && (i = G_voteCmdCheck(ent, arg1, arg2, fRefCommand)) != G_NOTFOUND) {	//  --OSP
		if(i != G_OK)	 {
			if(i == G_NOTFOUND) return(qfalse);	// Command error
			else return(qtrue);
		}
	} else {
		if(!fRefCommand) {
			CP(va("print \"\n^3>>> Unknown vote command: ^7%s %s\n\"", arg1, arg2));
			G_voteHelp(ent, qtrue);
		}
		return(qfalse);
	}

	/* Original Cmd_CallVote_f (0x69679): cap a requested timelimit after
	 * validating the vote type. Other numeric vote arguments are untouched. */
	if( !Q_stricmp(arg1, "timelimit") ) {
		int maximum = G_NITMOD_LegacyCvarInteger("n_voteMaxTimelimit", 0);
		if( maximum > 0 && strtol(arg2, NULL, 10) > maximum ) {
			Q_strncpyz(arg2, va("%i", maximum), sizeof(arg2));
		}
	}

	Com_sprintf(level.voteInfo.voteString, sizeof(level.voteInfo.voteString), "%s %s", arg1, arg2);
	level.voteInfo.callerClientNum = fRefCommand ? -1 : (int)(ent - g_entities);

	// start the voting, the caller automatically votes yes
	// If a referee, vote automatically passes.	// OSP
	if( fRefCommand ) {
//		level.voteInfo.voteYes = level.voteInfo.numVotingClients + 10;	// JIC :)
		// Don't announce some votes, as in comp mode, it is generally a ref
		// who is policing people who shouldn't be joining and players don't want
		// this sort of spam in the console
		if(level.voteInfo.vote_fn != G_Kick_v && level.voteInfo.vote_fn != G_Mute_v) {
			AP("cp \"^1** Referee Server Setting Change **\n\"");
		}

		// Gordon: just call the stupid thing.... don't bother with the voting faff
		level.voteInfo.vote_fn(NULL, 0, NULL, NULL, qfalse);

		G_globalSound("sound/misc/referee.wav");
	} else {
		level.voteInfo.voteYes = 1;
		AP(va("print \"[lof]%s^7 [lon]called a vote.[lof]  Voting for: %s\n\"", ent->client->pers.netname, level.voteInfo.voteString));
		AP(va("cp \"[lof]%s\n^7[lon]called a vote.\n\"", ent->client->pers.netname));
		G_globalSound("sound/misc/vote.wav");
	}

	level.voteInfo.voteTime = level.time;
	level.voteInfo.voteNo = 0;

	// Don't send the vote info if a ref initiates (as it will automatically pass)
	if(!fRefCommand) {
		for(i=0; i<level.numConnectedClients; i++) {
			level.clients[level.sortedClients[i]].ps.eFlags &= ~EF_VOTED;
		}

		ent->client->pers.voteCount++;
		ent->client->ps.eFlags |= EF_VOTED;

		trap_SetConfigstring(CS_VOTE_YES,	 va("%i", level.voteInfo.voteYes));
		trap_SetConfigstring(CS_VOTE_NO,	 va("%i", level.voteInfo.voteNo));
		if( G_NITMOD_LegacyCvarInteger("g_voting", 1) & 4 ) {
			trap_SetConfigstring(CS_VOTE_STRING, va("%s (called by %s)",
				level.voteInfo.voteString, ent->client->pers.netname));
		} else {
			trap_SetConfigstring(CS_VOTE_STRING, level.voteInfo.voteString);
		}
		trap_SetConfigstring(CS_VOTE_TIME,	 va("%i", level.voteInfo.voteTime));
	}

	return(qtrue);
}

qboolean StringToFilter( const char *s, ipFilter_t *f );

qboolean G_FindFreeComplainIP( gclient_t* cl, ipFilter_t* ip ) {
	int i = 0;

	if( !g_ipcomplaintlimit.integer ) {
		return qtrue;
	}

	for( i = 0; i < MAX_COMPLAINTIPS && i < g_ipcomplaintlimit.integer; i++ ) {
		if( !cl->pers.complaintips[i].compare && !cl->pers.complaintips[i].mask ) {
			cl->pers.complaintips[i].compare = ip->compare;
			cl->pers.complaintips[i].mask = ip->mask;
			return qtrue;
		}
		if( ( cl->pers.complaintips[i].compare & cl->pers.complaintips[i].mask ) == ( ip->compare & ip->mask ) ) {
			return qtrue;
		}
	}
	return qfalse;
}

/*
==================
Cmd_Vote_f
==================
*/
void Cmd_Vote_f( gentity_t *ent ) {
	char		msg[64];
	int			num;

	// DHM - Nerve :: Complaints supercede voting (and share command)
	if ( ent->client->pers.complaintEndTime > level.time && g_gamestate.integer == GS_PLAYING && g_complaintlimit.integer ) {

		gentity_t* other = &g_entities[ ent->client->pers.complaintClient ];
		gclient_t *cl = other->client;
		if ( !cl )
			return;
		if ( cl->pers.connected != CON_CONNECTED )
			return;
		if ( cl->pers.localClient ) {
			trap_SendServerCommand( ent-g_entities, "complaint -3" );
			return;
		}

		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			// Increase their complaint counter
			cl->pers.complaints++;

			num = g_complaintlimit.integer - cl->pers.complaints;

			if( !cl->pers.localClient ) {
				
				const char* value;
				char userinfo[MAX_INFO_STRING];
				ipFilter_t ip;

				trap_GetUserinfo( ent-g_entities, userinfo, sizeof( userinfo ) );
				value = Info_ValueForKey( userinfo, "ip" );

				StringToFilter( value, &ip );

				if( num <= 0 || !G_FindFreeComplainIP( cl, &ip ) ) {
					trap_DropClient( cl - level.clients, "kicked after too many complaints.", cl->sess.referee ? 0 : 300 );
					trap_SendServerCommand( ent-g_entities, "complaint -1" );
					return;
				}
			}

			trap_SendServerCommand( ent->client->pers.complaintClient, va("cpm \"^1Warning^7: Complaint filed against you by %s^7 You have Lost XP.\n\"", ent->client->pers.netname ) );
			trap_SendServerCommand( ent-g_entities, "complaint -1" );
			
			AddScore( other, WOLF_FRIENDLY_PENALTY );

			G_LoseKillSkillPoints( other, ent->sound2to1, ent->sound1to2, ent->sound2to3 ? qtrue : qfalse );
		} else {
			trap_SendServerCommand( ent->client->pers.complaintClient, "cpm \"No complaint filed against you.\n\"" );
			trap_SendServerCommand( ent-g_entities, "complaint -2" );
		}

		// Reset this ent's complainEndTime so they can't send multiple complaints
		ent->client->pers.complaintEndTime = -1;
		ent->client->pers.complaintClient = -1;

		return;
	}
	// dhm

	if ( ent->client->pers.applicationEndTime > level.time ) {

		gclient_t *cl = g_entities[ ent->client->pers.applicationClient ].client;
		if ( !cl )
			return;
		if ( cl->pers.connected != CON_CONNECTED )
			return;

		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			trap_SendServerCommand( ent-g_entities, "application -4" );
			trap_SendServerCommand( ent->client->pers.applicationClient, "application -3" );

			G_AddClientToFireteam( ent->client->pers.applicationClient, ent-g_entities );
		}
		else {
			trap_SendServerCommand( ent-g_entities, "application -4" );
			trap_SendServerCommand( ent->client->pers.applicationClient, "application -2" );
		}

		ent->client->pers.applicationEndTime = 0;
		ent->client->pers.applicationClient = -1;

		return;
	}

	ent->client->pers.applicationEndTime = 0;
	ent->client->pers.applicationClient = -1;

	if ( ent->client->pers.invitationEndTime > level.time ) {

		gclient_t *cl = g_entities[ ent->client->pers.invitationClient ].client;
		if ( !cl )
			return;
		if ( cl->pers.connected != CON_CONNECTED )
			return;

		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			trap_SendServerCommand( ent-g_entities, "invitation -4" );
			trap_SendServerCommand( ent->client->pers.invitationClient, "invitation -3" );

			G_AddClientToFireteam( ent-g_entities, ent->client->pers.invitationClient );
		} else {
			trap_SendServerCommand( ent-g_entities, "invitation -4" );
			trap_SendServerCommand( ent->client->pers.invitationClient, "invitation -2" );
		}

		ent->client->pers.invitationEndTime = 0;
		ent->client->pers.invitationClient = -1;

		return;
	}

	ent->client->pers.invitationEndTime = 0;
	ent->client->pers.invitationClient = -1;

	if( ent->client->pers.propositionEndTime > level.time ) {
		gclient_t *cl = g_entities[ ent->client->pers.propositionClient ].client;
		if ( !cl )
			return;
		if ( cl->pers.connected != CON_CONNECTED )
			return;

		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			trap_SendServerCommand( ent-g_entities, "proposition -4" );
			trap_SendServerCommand( ent->client->pers.propositionClient2, "proposition -3" );

			G_InviteToFireTeam( ent-g_entities, ent->client->pers.propositionClient );
		} else {
			trap_SendServerCommand( ent-g_entities, "proposition -4" );
			trap_SendServerCommand( ent->client->pers.propositionClient2, "proposition -2" );
		}

		ent->client->pers.propositionEndTime = 0;
		ent->client->pers.propositionClient = -1;
		ent->client->pers.propositionClient2 = -1;

		return;
	}

	if( ent->client->pers.autofireteamEndTime > level.time ) {
		fireteamData_t* ft;

		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			trap_SendServerCommand( ent-g_entities, "aft -2" );

			if( G_IsFireteamLeader( ent-g_entities, &ft ) ) {
				ft->priv = qtrue;
			}
		} else {
			trap_SendServerCommand( ent-g_entities, "aft -2" );
		}

		ent->client->pers.autofireteamEndTime = 0;

		return;
	}

	if( ent->client->pers.autofireteamCreateEndTime > level.time ) {
		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			trap_SendServerCommand( ent-g_entities, "aftc -2" );

			G_RegisterFireteam( ent-g_entities );
		} else {
			trap_SendServerCommand( ent-g_entities, "aftc -2" );
		}

		ent->client->pers.autofireteamCreateEndTime = 0;

		return;
	}

	if( ent->client->pers.autofireteamJoinEndTime > level.time ) {
		trap_Argv( 1, msg, sizeof( msg ) );

		if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
			fireteamData_t* ft;

			trap_SendServerCommand( ent-g_entities, "aftj -2" );


			ft = G_FindFreePublicFireteam( ent->client->sess.sessionTeam );
			if( ft ) {
				G_AddClientToFireteam( ent-g_entities, ft->joinOrder[0] );
			}
		} else {
			trap_SendServerCommand( ent-g_entities, "aftj -2" );
		}

		ent->client->pers.autofireteamCreateEndTime = 0;

		return;
	}

	ent->client->pers.propositionEndTime = 0;
	ent->client->pers.propositionClient = -1;
	ent->client->pers.propositionClient2 = -1;

	// dhm
	// Reset this ent's complainEndTime so they can't send multiple complaints
	ent->client->pers.complaintEndTime = -1;
	ent->client->pers.complaintClient = -1;

	if ( !level.voteInfo.voteTime ) {
		trap_SendServerCommand( ent-g_entities, "print \"No vote in progress.\n\"" );
		return;
	}
	if ( ent->client->ps.eFlags & EF_VOTED ) {
		trap_SendServerCommand( ent-g_entities, "print \"Vote already cast.\n\"" );
		return;
	}
	if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		trap_SendServerCommand( ent-g_entities, "print \"Not allowed to vote as spectator.\n\"" );
		return;
	}

	if(level.voteInfo.vote_fn == G_NITMOD_SurrenderVote && !G_NITMOD_CanVoteSurrender(ent)) {
		trap_SendServerCommand(ent - g_entities, "print \"Cannot vote on the opposing team's surrender.\n\"");
		return;
	}
	if( level.voteInfo.vote_fn == G_Kick_v ) {
		int pid = atoi( level.voteInfo.vote_value );
		if( !g_entities[ pid ].client ) {
			return;
		}

		if( g_entities[ pid ].client->sess.sessionTeam != TEAM_SPECTATOR && ent->client->sess.sessionTeam != g_entities[ pid ].client->sess.sessionTeam ) {
			trap_SendServerCommand( ent - g_entities, "print \"Cannot vote to kick player on opposing team.\n\"" );
			return;
		}
	}

	trap_SendServerCommand( ent-g_entities, "print \"Vote cast.\n\"" );

	ent->client->ps.eFlags |= EF_VOTED;

	trap_Argv( 1, msg, sizeof( msg ) );

	if ( msg[0] == 'y' || msg[1] == 'Y' || msg[1] == '1' ) {
		level.voteInfo.voteYes++;
		trap_SetConfigstring( CS_VOTE_YES, va("%i", level.voteInfo.voteYes ) );
	} else {
		level.voteInfo.voteNo++;
		trap_SetConfigstring( CS_VOTE_NO, va("%i", level.voteInfo.voteNo ) );	
	}

	// a majority will be determined in G_CheckVote, which will also account
	// for players entering or leaving
}


qboolean G_canPickupMelee(gentity_t *ent) {
// JPW NERVE -- no "melee" weapons in net play
		return qfalse;
}
// jpw




/*
=================
Cmd_SetViewpos_f
=================
*/
void Cmd_SetViewpos_f( gentity_t *ent ) {
	vec3_t		origin, angles;
	char		buffer[MAX_TOKEN_CHARS];
	int			i;

	if ( !g_cheats.integer ) {
		trap_SendServerCommand( ent-g_entities, va("print \"Cheats are not enabled on this server.\n\""));
		return;
	}
	if ( trap_Argc() != 5 ) {
		trap_SendServerCommand( ent-g_entities, va("print \"usage: setviewpos x y z yaw\n\""));
		return;
	}

	VectorClear( angles );
	for ( i = 0 ; i < 3 ; i++ ) {
		trap_Argv( i + 1, buffer, sizeof( buffer ) );
		origin[i] = atof( buffer );
	}

	trap_Argv( 4, buffer, sizeof( buffer ) );
	angles[YAW] = atof( buffer );

	TeleportPlayer( ent, origin, angles );
}

/*
=================
Cmd_StartCamera_f
=================
*/
void Cmd_StartCamera_f( gentity_t *ent ) {

	if( ent->client->cameraPortal  )
		G_FreeEntity( ent->client->cameraPortal );
	ent->client->cameraPortal = G_Spawn();

	ent->client->cameraPortal->s.eType = ET_CAMERA;
	ent->client->cameraPortal->s.apos.trType = TR_STATIONARY;
	ent->client->cameraPortal->s.apos.trTime = 0;
	ent->client->cameraPortal->s.apos.trDuration = 0;
	VectorClear( ent->client->cameraPortal->s.angles );
	VectorClear( ent->client->cameraPortal->s.apos.trDelta );
	G_SetOrigin( ent->client->cameraPortal, ent->r.currentOrigin );
	VectorCopy( ent->r.currentOrigin, ent->client->cameraPortal->s.origin2 );

	ent->client->cameraPortal->s.frame = 0;

	ent->client->cameraPortal->r.svFlags |= (SVF_PORTAL|SVF_SINGLECLIENT);
	ent->client->cameraPortal->r.singleClient = ent->client->ps.clientNum;
	
	ent->client->ps.eFlags |= EF_VIEWING_CAMERA;
	ent->s.eFlags |= EF_VIEWING_CAMERA;

	VectorCopy( ent->r.currentOrigin, ent->client->cameraOrigin );	// backup our origin

// (SA) trying this in client to avoid 1 frame of player drawing
//	ent->client->ps.eFlags |= EF_NODRAW;
//	ent->s.eFlags |= EF_NODRAW;
}

/*
=================
Cmd_StopCamera_f
=================
*/
void Cmd_StopCamera_f( gentity_t *ent ) {
//	gentity_t *sp;

	if( ent->client->cameraPortal && (ent->client->ps.eFlags & EF_VIEWING_CAMERA) ) {
		// send a script event
//		G_Script_ScriptEvent( ent->client->cameraPortal, "stopcam", "" );

		// go back into noclient mode
		G_FreeEntity( ent->client->cameraPortal );
		ent->client->cameraPortal = NULL;

		ent->s.eFlags &= ~EF_VIEWING_CAMERA;
		ent->client->ps.eFlags &= ~EF_VIEWING_CAMERA;

		//G_SetOrigin( ent, ent->client->cameraOrigin );	// restore our origin
		//VectorCopy( ent->client->cameraOrigin, ent->client->ps.origin );

// (SA) trying this in client to avoid 1 frame of player drawing
//		ent->s.eFlags &= ~EF_NODRAW;
//		ent->client->ps.eFlags &= ~EF_NODRAW;

		// RF, if we are near the spawn point, save the "current" game, for reloading after death
//		sp = NULL;
    // gcc: suggests () around assignment used as truth value
//		while ((sp = G_Find( sp, FOFS(classname), "info_player_deathmatch" ))) {	// info_player_start becomes info_player_deathmatch in it's spawn functon
//			if (Distance( ent->s.pos.trBase, sp->s.origin ) < 256 && trap_InPVS( ent->s.pos.trBase, sp->s.origin )) {
//				G_SaveGame( NULL );
//				break;
//			}
//		}
	}
}

/*
=================
Cmd_SetCameraOrigin_f
=================
*/
void Cmd_SetCameraOrigin_f( gentity_t *ent ) {
	char		buffer[MAX_TOKEN_CHARS];
	int i;
	vec3_t		origin;

	if ( trap_Argc() != 4 ) {
		return;
	}

	for ( i = 0 ; i < 3 ; i++ ) {
		trap_Argv( i + 1, buffer, sizeof( buffer ) );
		origin[i] = atof( buffer );
	}

	if( ent->client->cameraPortal ) {
		//G_SetOrigin( ent->client->cameraPortal, origin );	// set our origin
		VectorCopy( origin, ent->client->cameraPortal->s.origin2 );
		trap_LinkEntity( ent->client->cameraPortal );
	//	G_SetOrigin( ent, origin );	// set our origin
	//	VectorCopy( origin, ent->client->ps.origin );
	}
}

extern gentity_t *BotFindEntityForName( char *name );

/*
==============
Cmd_InterruptCamera_f
==============
*/
void Cmd_InterruptCamera_f( gentity_t *ent ) {
	gentity_t *player;

	if( g_gametype.integer != GT_SINGLE_PLAYER && g_gametype.integer != GT_COOP )
		return;

	player = BotFindEntityForName( "player" );

	if( !player )
		return;

	G_Script_ScriptEvent( player, "trigger", "cameraInterrupt" );
}

extern vec3_t playerMins;
extern vec3_t playerMaxs;

qboolean G_TankIsOccupied( gentity_t* ent ) {
	if( !ent->tankLink ) {
		return qfalse;
	}

	return qtrue;
}

qboolean G_TankIsMountable( gentity_t* ent, gentity_t* other, qboolean notify ) {
	int mountDelay;
	if( !(ent->spawnflags & 128) ) {
		return qfalse;
	}

	if( level.disableTankEnter ) {
		return qfalse;
	}

	if( BG_IsScopedWeapon( other->client->ps.weapon ) ) {
		return qfalse;
	}

	if( G_TankIsOccupied( ent ) ) {
		return qfalse;
	}

	if( ent->health <= 0 ) {
		return qfalse;
	}

	if( other->client->ps.stats[STAT_HEALTH] <= 0 || other->client->ps.weaponDelay ) {
		return qfalse;
	}

	/* Original G_TankIsMountable (ELF 0x5ab60) stores the deadline on the player
	 * entity. Cursor-hint probes are silent; an actual use attempt reports
	 * the configured delay. */
	mountDelay = G_NITMOD_LegacyCvarInteger("n_tankMountDelay", 0);
	if( mountDelay > 0 && other->nitmodTankMountTime > 0 &&
	    other->nitmodTankMountTime > level.time ) {
		if( notify ) {
			trap_SendServerCommand( other->s.number,
				va("cp \"You must wait %d seconds before you can mount a tank again.^7\" 1",
				mountDelay) );
		}
		return qfalse;
	}

	return qtrue;
}

/* Original G_ClassSteal_RemoveTools (0x5b190) preserves ammunition while
 * replacing tool ownership. G_ClassSteal then drops disallowed primaries. */
static void G_NITMOD_RemoveClassTools(gclient_t *client) {
	static const weapon_t tools[] = {
		WP_DYNAMITE, WP_PLIERS, WP_LANDMINE, WP_SMOKE_BOMB,
		WP_BOMB, WP_SATCHEL, WP_SATCHEL_DET, WP_SMOKE_MARKER,
		WP_AMMO, WP_MEDKIT, WP_MEDIC_SYRINGE, WP_POISON_SYRINGE,
		WP_MEDIC_ADRENALINE, WP_POISON_BOMB, WP_TRIPMINE, WP_POISON_MINE
	};
	unsigned int i;
	for(i = 0; i < sizeof(tools) / sizeof(tools[0]); ++i)
		COM_BitClear(client->ps.weapons, tools[i]);
	if(client->sess.playerType == PC_COVERTOPS) {
		client->pmext.silencedSideArm = 1;
		COM_BitSet(client->ps.weapons, WP_SILENCER);
		COM_BitSet(client->ps.weapons, WP_SILENCED_COLT);
		if(COM_BitCheck(client->ps.weapons, WP_AKIMBO_LUGER)) {
			COM_BitClear(client->ps.weapons, WP_AKIMBO_LUGER);
			COM_BitSet(client->ps.weapons, WP_AKIMBO_SILENCEDLUGER);
		}
		if(COM_BitCheck(client->ps.weapons, WP_AKIMBO_COLT)) {
			COM_BitClear(client->ps.weapons, WP_AKIMBO_COLT);
			COM_BitSet(client->ps.weapons, WP_AKIMBO_SILENCEDCOLT);
		}
	} else {
		client->pmext.silencedSideArm = 0;
		COM_BitClear(client->ps.weapons, WP_SILENCER);
		COM_BitClear(client->ps.weapons, WP_SILENCED_COLT);
		if(COM_BitCheck(client->ps.weapons, WP_AKIMBO_SILENCEDLUGER)) {
			COM_BitClear(client->ps.weapons, WP_AKIMBO_SILENCEDLUGER);
			COM_BitSet(client->ps.weapons, WP_AKIMBO_LUGER);
		}
		if(COM_BitCheck(client->ps.weapons, WP_AKIMBO_SILENCEDCOLT)) {
			COM_BitClear(client->ps.weapons, WP_AKIMBO_SILENCEDCOLT);
			COM_BitSet(client->ps.weapons, WP_AKIMBO_COLT);
		}
	}
}

static qboolean G_NITMOD_ClassSteal(gentity_t *ent, gentity_t *body) {
	weapon_t primary;
	int fps;
	if(!ent || !ent->client || !body || body->s.eType != ET_CORPSE ||
	   (unsigned int)G_NITMOD_ConfiguredWarMode() - 1u < 4u ||
	   g_gametype.integer == GT_WOLF_DM ||
	   !G_NITMOD_LegacyCvarInteger("g_classChange", 0) ||
	   BODY_CLASS(body) < 0 || BODY_CLASS(body) >= NUM_PLAYER_CLASSES ||
	   BODY_CLASS(body) == ent->client->sess.playerType || body->activator)
		return qfalse;
	if(BODY_VALUE(body) < 250) {
		if(BODY_VALUE(body) == 0)
			trap_SendServerCommand(ent->s.number, "cp \"^3Stealing class...\"");
		fps = trap_Cvar_VariableIntegerValue("sv_fps");
		/* Original signed division permits a zero increment above100fps.
		 * A malformed zero denominator is rejected instead of trapping. */
		if(!fps) return qfalse;
		BODY_VALUE(body) += 100 / fps;
		return qtrue;
	}
	body->nextthink = body->timestamp + 20000;
	body->s.time2 = (body->s.time2 & NITMOD_ES_GLOW) | 1;
	body->activator = ent;
	G_AddEvent(ent, EV_DISGUISE_SOUND, 0);
	BODY_TEAM(body) += 4;
	primary = G_GetPrimaryWeaponForClient(ent->client);
	ent->client->sess.playerType = BODY_CLASS(body);
	G_NITMOD_RemoveClassTools(ent->client);
	G_NITMOD_AddClassSpecificTools(ent->client);
	if(primary > WP_NONE && primary < WP_NUM_WEAPONS) {
		if(!G_CanPickupWeapon(primary, ent)) G_DropWeapon(ent, primary);
		primary = G_GetPrimaryWeaponForClient(ent->client);
		if(primary != WP_NONE && !G_CanPickupWeapon(primary, ent))
			G_DropWeapon(ent, primary);
	}
	ent->client->ps.powerups[PW_OPS_DISGUISED] = 0;
	/* The respawn class latch stays untouched, as in original0x5b5a2. */
	ClientUserinfoChanged(ent->s.number);
	return qtrue;
}

// Rafael
/*
==================
Cmd_Activate_f
==================
*/
qboolean Do_Activate2_f(gentity_t *ent, gentity_t *traceEnt) {
	qboolean found = qfalse;
	if(!ent || !ent->client || !traceEnt || ent->health <= 0 ||
	   (ent->client->ps.eFlags & EF_SPARE0)) return qfalse;
	if(traceEnt->s.eType == ET_CORPSE && BODY_TEAM(traceEnt) &&
	   !(traceEnt->s.time2 & ~NITMOD_ES_GLOW) &&
	   BODY_TEAM(traceEnt) == ent->client->sess.sessionTeam &&
	   BODY_CLASS(traceEnt) != ent->client->sess.playerType)
		return G_NITMOD_ClassSteal(ent, traceEnt);

	if( ent->client->sess.playerType == PC_COVERTOPS && !ent->client->ps.powerups[PW_OPS_DISGUISED] && ent->health > 0 ) {
		if( !ent->client->ps.powerups[PW_BLUEFLAG] && !ent->client->ps.powerups[PW_REDFLAG] ) {
			if( traceEnt->s.eType == ET_CORPSE ) {
				if( BODY_TEAM(traceEnt) > 0 && BODY_TEAM(traceEnt) < 4 &&
				   !(traceEnt->s.time2 & ~NITMOD_ES_GLOW) &&
				   BODY_TEAM(traceEnt) != ent->client->sess.sessionTeam ) {
					found = qtrue;

					if( BODY_VALUE(traceEnt) >= 250 ) {

						traceEnt->nextthink = traceEnt->timestamp + BODY_TIME(BODY_TEAM(traceEnt));
			
//						BG_AnimScriptEvent( &ent->client->ps, ent->client->pers.character->animModelInfo, ANIM_ET_PICKUPGRENADE, qfalse, qtrue );
//						ent->client->ps.pm_flags |= PMF_TIME_LOCKPLAYER;
//						ent->client->ps.pm_time = 2100;

						ent->client->ps.powerups[PW_OPS_DISGUISED] = 1;
						ent->client->ps.powerups[PW_OPS_CLASS_1] = BODY_CLASS(traceEnt) & 1;
						ent->client->ps.powerups[PW_OPS_CLASS_2] = BODY_CLASS(traceEnt) & 2;
						ent->client->ps.powerups[PW_OPS_CLASS_3] = BODY_CLASS(traceEnt) & 4;

						BODY_TEAM(traceEnt) += 4;
						traceEnt->activator = ent;

						traceEnt->s.time2 = (traceEnt->s.time2 & NITMOD_ES_GLOW) | 1;

						// sound effect
						G_AddEvent( ent, EV_DISGUISE_SOUND, 0 );

						G_AddSkillPoints( ent, SK_MILITARY_INTELLIGENCE_AND_SCOPED_WEAPONS, 5.f );
						G_DebugAddSkillPoints( ent, SK_MILITARY_INTELLIGENCE_AND_SCOPED_WEAPONS, 5, "stealing uniform" ); 
						if(traceEnt->s.clientNum>=0 && traceEnt->s.clientNum<MAX_CLIENTS &&
						   !(g_entities[traceEnt->s.clientNum].r.svFlags&SVF_BOT))
							G_NITMOD_GlobalStatsEvent(ent->s.number,14);

						Q_strncpyz( ent->client->disguiseNetname, g_entities[traceEnt->s.clientNum].client->pers.netname, sizeof(ent->client->disguiseNetname) );
						ent->client->disguiseRank = g_entities[traceEnt->s.clientNum].client ? g_entities[traceEnt->s.clientNum].client->sess.rank : 0;

						ClientUserinfoChanged( ent->s.clientNum );
						/* Original G_UniformSteal 0x5b115 shares the living-uniform counter. */
						ent->client->pers.nitmodUniformsStolen = ent->client->pers.nitmodUniformsStolen == INT_MAX ? INT_MIN : ent->client->pers.nitmodUniformsStolen + 1;
					} else {
						BODY_VALUE( traceEnt ) += 5;
					}
				}
			}
		}
	}

	return found;
}

// TAT 1/14/2003 - extracted out the functionality of Cmd_Activate_f from finding the object to use
//		so we can force bots to use items, without worrying that they are looking EXACTLY at the target
qboolean Do_Activate_f(gentity_t *ent, gentity_t *traceEnt) {
	qboolean found = qfalse;
	qboolean	walking = qfalse;
	vec3_t		forward;	//, offset, end;
	//trace_t		tr;

	// Arnout: invisible entities can't be used

	if( traceEnt->entstate == STATE_INVISIBLE || traceEnt->entstate == STATE_UNDERCONSTRUCTION ) {
		return qfalse;
	}

	if(ent->client->pers.cmd.buttons & BUTTON_WALKING)
		walking = qtrue;

	if (traceEnt->classname)
	{
		traceEnt->flags &= ~FL_SOFTACTIVATE;	// FL_SOFTACTIVATE will be set if the user is holding 'walk' key

		if (traceEnt->s.eType == ET_ALARMBOX)
		{
			trace_t		trace;

			if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR )
				return qfalse;
			
			memset( &trace, 0, sizeof(trace) );

			if(traceEnt->use)
				G_UseEntity( traceEnt, ent, 0 );
			found = qtrue;
		}
		else if (traceEnt->s.eType == ET_ITEM)
		{
			trace_t		trace;

			if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR )
				return qfalse;
			
			memset( &trace, 0, sizeof(trace) );

			if( traceEnt->touch ) {
				if( ent->client->pers.autoActivate == PICKUP_ACTIVATE )
					ent->client->pers.autoActivate = PICKUP_FORCE;		//----(SA) force pickup
				traceEnt->active = qtrue;
				traceEnt->touch( traceEnt, ent, &trace );
			}

			found = qtrue;
		} else if ( traceEnt->s.eType == ET_MOVER && G_TankIsMountable( traceEnt, ent, qtrue ) ) {
			G_Script_ScriptEvent( traceEnt, "mg42", "mount" );
			ent->tagParent = traceEnt->nextTrain;
			Q_strncpyz( ent->tagName, "tag_player", MAX_QPATH );
			ent->backupWeaponTime = ent->client->ps.weaponTime;
			ent->client->ps.weaponTime = traceEnt->backupWeaponTime;
			ent->client->ps.weapHeat[WP_DUMMY_MG42] = traceEnt->mg42weapHeat;
			
			ent->tankLink = traceEnt;
			traceEnt->tankLink = ent;

			G_ProcessTagConnect( ent, qtrue );
			found = qtrue;
		} else if( G_EmplacedGunIsMountable( traceEnt, ent ) ) {
			gclient_t* cl = &level.clients[ ent->s.clientNum ];
			vec3_t	point;

			AngleVectors (traceEnt->s.apos.trBase, forward, NULL, NULL);
			VectorMA (traceEnt->r.currentOrigin, -36, forward, point);
			point[2] = ent->r.currentOrigin[2];

			// Save initial position
			VectorCopy( point, ent->TargetAngles );

			// Zero out velocity
			VectorCopy( vec3_origin, ent->client->ps.velocity );
			VectorCopy( vec3_origin, ent->s.pos.trDelta );

			traceEnt->active = qtrue;
			ent->active = qtrue;
			traceEnt->r.ownerNum = ent->s.number;
			VectorCopy (traceEnt->s.angles, traceEnt->TargetAngles);
			traceEnt->s.otherEntityNum = ent->s.number;

			cl->pmext.harc = traceEnt->harc;
			cl->pmext.varc = traceEnt->varc;
			VectorCopy( traceEnt->s.angles, cl->pmext.centerangles );
			cl->pmext.centerangles[PITCH] = AngleNormalize180( cl->pmext.centerangles[PITCH] );
			cl->pmext.centerangles[YAW] = AngleNormalize180( cl->pmext.centerangles[YAW] );
			cl->pmext.centerangles[ROLL] = AngleNormalize180( cl->pmext.centerangles[ROLL] );

			ent->backupWeaponTime = ent->client->ps.weaponTime;
			ent->client->ps.weaponTime = traceEnt->backupWeaponTime;
			ent->client->ps.weapHeat[WP_DUMMY_MG42] = traceEnt->mg42weapHeat;

			G_UseTargets( traceEnt, ent);	//----(SA)	added for Mike so mounting an MG42 can be a trigger event (let me know if there's any issues with this)
			found = qtrue;
		} else if ( ( (Q_stricmp (traceEnt->classname, "func_door") == 0) || (Q_stricmp (traceEnt->classname, "func_door_rotating") == 0) ) ) {
			if( walking ) {
				traceEnt->flags |= FL_SOFTACTIVATE;		// no noise
			}
			G_TryDoor(traceEnt, ent, ent);		// (door,other,activator)
			found = qtrue;
		} else if ( (Q_stricmp (traceEnt->classname, "team_WOLF_checkpoint") == 0) ) {
			if( traceEnt->count != ent->client->sess.sessionTeam ) {
				traceEnt->health++;
			}
			found = qtrue;
		} else if ( (Q_stricmp (traceEnt->classname, "func_button") == 0) && ( traceEnt->s.apos.trType == TR_STATIONARY && traceEnt->s.pos.trType == TR_STATIONARY) && traceEnt->active == qfalse ) {
			Use_BinaryMover (traceEnt, ent, ent);
			traceEnt->active = qtrue;
			found = qtrue;
		} else if ( !Q_stricmp (traceEnt->classname, "func_invisible_user") ) {
			if( walking ) {
				traceEnt->flags |= FL_SOFTACTIVATE;		// no noise
			}
			G_UseEntity( traceEnt, ent, ent );
			found = qtrue;
		} else if ( !Q_stricmp (traceEnt->classname, "props_footlocker") ) {
			G_UseEntity( traceEnt, ent, ent );
			found = qtrue;
		}
	}

	return found;
}

void G_LeaveTank( gentity_t* ent, qboolean position, qboolean applyDelay ) {
	gentity_t* tank;

	// found our tank (or whatever)
	vec3_t axis[3];
	vec3_t pos;
	trace_t tr;

	tank = ent->tankLink;
	if( !tank ) {
		return;
	}

	if( position ) {

		AnglesToAxis( tank->s.angles, axis );

		VectorMA( ent->client->ps.origin, 128, axis[1], pos );
		trap_Trace( &tr, pos, playerMins, playerMaxs, pos, -1, CONTENTS_SOLID );

		if( tr.startsolid ) {
			// try right
			VectorMA( ent->client->ps.origin, -128, axis[1], pos );
			trap_Trace( &tr, pos, playerMins, playerMaxs, pos, -1, CONTENTS_SOLID );

			if( tr.startsolid ) {
				// try back
				VectorMA( ent->client->ps.origin, -224, axis[0], pos );
				trap_Trace( &tr, pos, playerMins, playerMaxs, pos, -1, CONTENTS_SOLID );

				if( tr.startsolid ) {
					// try front
					VectorMA( ent->client->ps.origin, 224, axis[0], pos );
					trap_Trace( &tr, pos, playerMins, playerMaxs, pos, -1, CONTENTS_SOLID );

					if( tr.startsolid ) {
						// give up
						return;
					}
				}
			}
		}

		VectorClear( ent->client->ps.velocity ); // Gordon: dont want them to fly away ;D
		TeleportPlayer( ent, pos, ent->client->ps.viewangles );
	}


	tank->mg42weapHeat = ent->client->ps.weapHeat[WP_DUMMY_MG42];
	tank->backupWeaponTime = ent->client->ps.weaponTime;
	ent->client->ps.weaponTime = ent->backupWeaponTime;

	G_Script_ScriptEvent( tank, "mg42", "unmount" );
	ent->tagParent = NULL;
	*ent->tagName = '\0';
	ent->s.eFlags &= ~EF_MOUNTEDTANK;
	ent->client->ps.eFlags &= ~EF_MOUNTEDTANK;
	tank->s.powerups = -1;

	tank->tankLink = NULL;
	ent->tankLink = NULL;
	/* Original G_LeaveTank 0x5c09d..0x5c0f0: delay is independent of
	 * positioning. Script-forced exits do not start a new cooldown. */
	if( applyDelay ) {
		int delay = G_NITMOD_LegacyCvarInteger("n_tankMountDelay", 0);
		if( delay != 0 ) {
			unsigned int deadline = (unsigned int)level.time + (unsigned int)delay * 1000u;
			/* Defined original signed32 multiplication/addition wrap. */
			ent->nitmodTankMountTime = deadline <= 0x7fffffffu ?
				(int)deadline : -1 - (int)(~deadline);
		}
	}
}

void Cmd_Activate_f( gentity_t *ent ) {
	trace_t		tr;
	vec3_t		end;
	gentity_t	*traceEnt;
	vec3_t		forward, right, up, offset;
//	int			activatetime = level.time;
	qboolean	found = qfalse;
	qboolean	pass2 = qfalse;
	int			i;

	if( ent->health <= 0 ) {
		return;
	}

	if( ent->s.weapon == WP_MORTAR_SET || ent->s.weapon == WP_MOBILE_MG42_SET ) {
		return;
	}

	if (ent->active) {
		if (ent->client->ps.persistant[PERS_HWEAPON_USE]) {
			// DHM - Nerve :: Restore original position if current position is bad
			trap_Trace (&tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, ent->r.currentOrigin, ent->s.number, MASK_PLAYERSOLID);
			if ( tr.startsolid ) {
				VectorCopy( ent->TargetAngles, ent->client->ps.origin );
				VectorCopy( ent->TargetAngles, ent->r.currentOrigin );
				ent->r.contents = CONTENTS_CORPSE;		// DHM - this will correct itself in ClientEndFrame
			}

			ent->client->ps.eFlags &= ~EF_MG42_ACTIVE;			// DHM - Nerve :: unset flag
			ent->client->ps.eFlags &= ~EF_AAGUN_ACTIVE;

			ent->client->ps.persistant[PERS_HWEAPON_USE] = 0;
			ent->active = qfalse;
			
			for( i = 0; i < level.num_entities; i++ ) {
				if( g_entities[i].s.eType == ET_MG42_BARREL && g_entities[i].r.ownerNum == ent->s.number ) {
					g_entities[i].mg42weapHeat = ent->client->ps.weapHeat[WP_DUMMY_MG42];
					g_entities[i].backupWeaponTime = ent->client->ps.weaponTime;
					break;
				}
			}
			ent->client->ps.weaponTime = ent->backupWeaponTime;
		} else {
			ent->active = qfalse;
		}
		return;
	} else if( ent->client->ps.eFlags & EF_MOUNTEDTANK && ent->s.eFlags & EF_MOUNTEDTANK && !level.disableTankExit ) {
		G_LeaveTank( ent, qtrue, qtrue );
		return;
	}

	AngleVectors( ent->client->ps.viewangles, forward, right, up);

	VectorCopy( ent->client->ps.origin, offset );
	offset[2] += ent->client->ps.viewheight;

	// lean
	if( ent->client->ps.leanf ) {
		VectorMA( offset, ent->client->ps.leanf, right, offset );
	}

	//VectorMA( offset, 256, forward, end );
	VectorMA( offset, 96, forward, end );

	trap_Trace( &tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_MISSILECLIP|CONTENTS_BODY|CONTENTS_CORPSE)  );

	if ( tr.surfaceFlags & SURF_NOIMPACT || tr.entityNum == ENTITYNUM_WORLD) {
		trap_Trace (&tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE|CONTENTS_MISSILECLIP|CONTENTS_TRIGGER));
		pass2 = qtrue;
	}

tryagain:

	if ( tr.surfaceFlags & SURF_NOIMPACT || tr.entityNum == ENTITYNUM_WORLD) {
		return;
	}

	traceEnt = &g_entities[ tr.entityNum ];

	found = Do_Activate_f(ent, traceEnt);

	if(!found && !pass2) {
		pass2 = qtrue;
		trap_Trace (&tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_MISSILECLIP|CONTENTS_BODY|CONTENTS_CORPSE|CONTENTS_TRIGGER));
		goto tryagain;
	}
}


/* Original G_PushPlayer 0x5b660: keep integer wrap, admission and entity event. */
qboolean G_PushPlayer(gentity_t *actor, gentity_t *target) {
	vec3_t direction;
	double impulse[3];
	int axis, scale;
	if(!actor || !actor->client || !target || !target->client ||
	   !g_shove.integer || actor->health <= 0 ||
	   actor->client->ps.powerups[PW_INVULNERABLE] ||
	   (int)((unsigned int)level.time - (unsigned int)actor->client->nitmodLastShoveTime) < 500)
		return qfalse;
	actor->client->nitmodLastShoveTime = level.time;
	AngleVectors(actor->client->ps.viewangles, direction, NULL, NULL);
	VectorNormalizeFast(direction);
	/* Original LEA multiplies in signed 32-bit before fild; do not multiply
	 * a prematurely rounded float or introduce signed-overflow undefined behavior. */
	scale = (int)((unsigned int)g_shove.integer * 5u);
	for(axis = 0; axis < 3; ++axis)
		impulse[axis] = (double)direction[axis] * scale;
	impulse[2] = !g_shoveNoZ.integer && impulse[2] > fabs(impulse[0]) &&
		impulse[2] > fabs(impulse[1]) ? (double)direction[2] * g_shove.integer * 4.0 : 64.0;
	for(axis = 0; axis < 3; ++axis) {
		target->s.pos.trDelta[axis] = (float)(target->s.pos.trDelta[axis] + impulse[axis]);
		target->client->ps.velocity[axis] = (float)(target->client->ps.velocity[axis] + impulse[axis]);
	}
	target->client->nitmodPushed = qtrue;
	target->client->nitmodPushedBy = (int)(actor - g_entities);
	/* Use the existing original-event envelope so snapshot/PVS delivery and
	 * repeat bits follow G_AddEvent, instead of a reliable global command. */
	G_AddEvent(target, NITMOD_LuaEventEncode(96), 0);
	target->client->ps.pm_time = 100;
	target->client->ps.pm_flags |= PMF_TIME_KNOCKBACK;
	return qtrue;
}

/* Original G_DragCorpse 0x5b860: horizontal pull only. Activation owns
 * target selection; body-queue entities without a client cannot be pulled. */
qboolean G_DragCorpse(gentity_t *actor, gentity_t *body) {
	vec3_t direction;
	float distance, delta;
	int axis;
	if(!g_dragCorpse.integer || !actor || !body || !body->client || actor == body)
		return qfalse;
	VectorSubtract(actor->r.currentOrigin, body->r.currentOrigin, direction);
	direction[2] = 0;
	distance = VectorNormalize(direction);
	if(!(distance >= 40.0f && distance <= 85.0f)) return qfalse;
	for(axis = 0; axis < 2; ++axis) {
		delta = direction[axis] * 110.0f - body->client->ps.velocity[axis];
		body->s.pos.trDelta[axis] += delta;
		body->client->ps.velocity[axis] += delta;
	}
	return qtrue;
}

/* Original G_UniformSteal_2 0x5ac80: the caller has checked the enemy,
 * Covert reward, g_misc bit128, stripped state and strict facing angle. */
static qboolean G_NITMOD_UniformStealLiving(gentity_t *actor, gentity_t *target) {
 gclient_t *client, *identity;
 int slot;
 if(!actor || !actor->client || !target || !target->client ||
    g_gametype.integer==GT_WOLF_DM || actor->health<=0) return qfalse;
 client=actor->client;
 if(client->ps.powerups[PW_OPS_DISGUISED] || client->ps.powerups[PW_BLUEFLAG] ||
    client->ps.powerups[PW_REDFLAG]) return qfalse;
 /* The original indexes the victim identity by entityState.clientNum. Bound
  * invalid engine state before any mutation instead of reproducing its OOB. */
 slot=target->s.clientNum;
 if(slot<0 || slot>=MAX_CLIENTS || !(identity=g_entities[slot].client)) return qfalse;
 client->ps.powerups[PW_OPS_DISGUISED]=1;
 client->ps.powerups[PW_OPS_CLASS_1]=target->client->sess.playerType&1;
 client->ps.powerups[PW_OPS_CLASS_2]=target->client->sess.playerType&2;
 client->ps.powerups[PW_OPS_CLASS_3]=target->client->sess.playerType&4;
 target->client->ps.eFlags|=NITMOD_EF_STRIPPED;
 G_AddEvent(actor,EV_DISGUISE_SOUND,0);
 G_AddSkillPoints(actor,SK_MILITARY_INTELLIGENCE_AND_SCOPED_WEAPONS,5.f);
 if(g_debugSkills.integer)
  G_DebugAddSkillPoints(actor,SK_MILITARY_INTELLIGENCE_AND_SCOPED_WEAPONS,5.f,"back stealing uniform");
 Q_strncpyz(client->disguiseNetname,identity->pers.netname,sizeof(client->disguiseNetname));
 client->disguiseRank=identity->sess.rank;
 ClientUserinfoChanged(actor->s.clientNum);
 /* Original INCL wraps signed32; use defined arithmetic for its boundary. */
 client->pers.nitmodUniformsStolen=client->pers.nitmodUniformsStolen==INT_MAX ? INT_MIN : client->pers.nitmodUniformsStolen+1;
 if(!(g_entities[slot].r.svFlags&SVF_BOT)) G_NITMOD_GlobalStatsEvent(actor->s.number,14);
 return qtrue;
}

void Cmd_Activate2_f( gentity_t *ent ) {
	trace_t		tr;
	vec3_t		end;
	gentity_t	*traceEnt;
	vec3_t		forward, right, up, offset;
//	int			activatetime = level.time;
	qboolean	found = qfalse;
	qboolean	pass2 = qfalse;

	if(!ent || !ent->client || ent->health <= 0 ||
	   (ent->client->ps.eFlags & EF_SPARE0) ||
	   ent->s.weapon == WP_MORTAR_SET || ent->s.weapon == WP_MOBILE_MG42_SET) {
		return;
	}

	if(g_canisterKick.integer) G_CanisterKick(ent);

	AngleVectors (ent->client->ps.viewangles, forward, right, up);
	CalcMuzzlePointForActivate (ent, forward, right, up, offset);
	VectorMA (offset, 96, forward, end);

	/* Nitmod checks client-backed corpses before the class-specific action. */
	trap_Trace(&tr, offset, NULL, NULL, end, ent->s.number, CONTENTS_CORPSE);
	if(tr.entityNum >= 0 && tr.entityNum < MAX_GENTITIES &&
	   g_entities[tr.entityNum].client) {
		G_DragCorpse(ent, &g_entities[tr.entityNum]);
		return;
	}
	/* Original 0x5d0f8: bot BODY activation requires OmniBot option64. */
	if(!(ent->r.svFlags&SVF_BOT) || (g_OmniBotFlags.integer&64)) {
		trap_Trace(&tr, offset, NULL, NULL, end, ent->s.number, CONTENTS_BODY);
		if(tr.entityNum >= 0 && tr.entityNum < MAX_GENTITIES &&
		   g_entities[tr.entityNum].client) {
			traceEnt=&g_entities[tr.entityNum];
			if(traceEnt->client->ps.eFlags&EF_SPARE0) {
				G_DragCorpse(ent,traceEnt);
				return;
			}
			if(!OnSameTeam(ent,traceEnt) && ent->client->sess.playerType==PC_COVERTOPS &&
			   (ent->client->sess.nitmodSkillMasks[SK_MILITARY_INTELLIGENCE_AND_SCOPED_WEAPONS]&16u) &&
			   (G_NITMOD_LegacyCvarInteger("g_misc",0)&128) &&
			   !(traceEnt->client->ps.eFlags&NITMOD_EF_STRIPPED)) {
				vec3_t angleDelta;
				AnglesSubtract(traceEnt->client->ps.viewangles,ent->client->ps.viewangles,angleDelta);
				if(fabs((double)angleDelta[YAW])<50.0) {
					G_NITMOD_UniformStealLiving(ent,traceEnt);
					return; /* Original does not push if this selected helper declines. */
				}
			}
			G_PushPlayer(ent,traceEnt);
			return;
		}
	}
	trap_Trace (&tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE));

	if ( tr.surfaceFlags & SURF_NOIMPACT || tr.entityNum == ENTITYNUM_WORLD) {
		trap_Trace (&tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE|CONTENTS_TRIGGER));
		pass2 = qtrue;
	}

tryagain:

	if ( tr.surfaceFlags & SURF_NOIMPACT || tr.entityNum == ENTITYNUM_WORLD) {
		return;
	}

	traceEnt = &g_entities[ tr.entityNum ];

	found = Do_Activate2_f(ent, traceEnt);

	if(!found && !pass2) {
		pass2 = qtrue;
		trap_Trace (&tr, offset, NULL, NULL, end, ent->s.number, (CONTENTS_SOLID|CONTENTS_BODY|CONTENTS_CORPSE|CONTENTS_TRIGGER));
		goto tryagain;
	}
}

/*
============================
Cmd_ClientMonsterSlickAngle 
============================
*/
/*
void Cmd_ClientMonsterSlickAngle (gentity_t *clent) {

	char s[MAX_STRING_CHARS];
	int	entnum;
	int angle;
	gentity_t *ent;
	vec3_t	dir, kvel;
	vec3_t	forward;

	if (trap_Argc() != 3) {
		G_Printf( "ClientDamage command issued with incorrect number of args\n" );
	}

	trap_Argv( 1, s, sizeof( s ) );
	entnum = atoi(s);
	ent = &g_entities[entnum];

	trap_Argv( 2, s, sizeof( s ) );
	angle = atoi(s);

	// sanity check (also protect from cheaters)
	if (g_gametype.integer != GT_SINGLE_PLAYER && entnum != clent->s.number) {
		trap_DropClient( clent->s.number, "Dropped due to illegal ClientMonsterSlick command\n" );
		return;
	}

	VectorClear (dir);
	dir[YAW] = angle;
	AngleVectors (dir, forward, NULL, NULL);
	
	VectorScale (forward, 32, kvel);
	VectorAdd (ent->client->ps.velocity, kvel, ent->client->ps.velocity);
}
*/

void G_UpdateSpawnCounts( void ) {
	int		i, j;
	char	cs[MAX_STRING_CHARS];
	int		current, count, team;

	for( i = 0; i < level.numspawntargets; i++ ) {
		trap_GetConfigstring( CS_MULTI_SPAWNTARGETS + i, cs, sizeof(cs) );

		current = atoi(Info_ValueForKey( cs, "c" ));
		team = atoi(Info_ValueForKey( cs, "t" )) & ~256;

		count = 0;
		for( j = 0; j < level.numConnectedClients; j++ ) {
			gclient_t* client = &level.clients[ level.sortedClients[ j ] ];

			if( client->sess.sessionTeam != TEAM_AXIS && client->sess.sessionTeam != TEAM_ALLIES ) {
				continue;
			}

			if( client->sess.sessionTeam == team && client->sess.spawnObjectiveIndex == i + 1) {
				count++;
				continue;
			}

			if( client->sess.spawnObjectiveIndex == 0 ) {
				if( client->sess.sessionTeam == TEAM_AXIS ) {
					if( level.axisAutoSpawn == i ) {
						count++;
						continue;
					}
				} else {
					if( level.alliesAutoSpawn == i ) {
						count++;
						continue;
					}
				}
			}
		}

		if(count == current) {
			continue;
		}

		Info_SetValueForKey( cs, "c", va("%i", count));
		trap_SetConfigstring( CS_MULTI_SPAWNTARGETS + i, cs );
		G_NITMOD_MirrorEngineConfigString( CS_MULTI_SPAWNTARGETS + i, cs );
	}
}

/*
============
Cmd_SetSpawnPoint_f
============
*/
void SetPlayerSpawn( gentity_t* ent, int spawn, qboolean update ) {
	ent->client->sess.spawnObjectiveIndex = spawn;
	if( ent->client->sess.spawnObjectiveIndex >= MAX_MULTI_SPAWNTARGETS || ent->client->sess.spawnObjectiveIndex < 0 ) {
		ent->client->sess.spawnObjectiveIndex = 0;
	}

	if( update ) {
		G_UpdateSpawnCounts();
	}
}

void Cmd_SetSpawnPoint_f( gentity_t* ent ) {
	char arg[MAX_TOKEN_CHARS];
	int val, i;

	if ( trap_Argc() != 2 ) {
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	val = atoi( arg );

	if( ent->client ) {
		SetPlayerSpawn( ent, val, qtrue);
	}

//	if( ent->client->sess.sessionTeam != TEAM_SPECTATOR && !(ent->client->ps.pm_flags & PMF_LIMBO) ) {
//		return;
//	}

	for( i = 0; i < level.numLimboCams; i++ ) {
		int x = (g_entities[level.limboCams[i].targetEnt].count - CS_MULTI_SPAWNTARGETS) + 1;
		if( level.limboCams[i].spawn && x == val ) {
			VectorCopy( level.limboCams[i].origin, ent->s.origin2 );
			ent->r.svFlags |= SVF_SELF_PORTAL_EXCLUSIVE;
			trap_SendServerCommand( ent-g_entities, va( "portalcampos %i %i %i %i %i %i %i %i", val-1, (int)level.limboCams[i].origin[0], (int)level.limboCams[i].origin[1], (int)level.limboCams[i].origin[2], (int)level.limboCams[i].angles[0], (int)level.limboCams[i].angles[1], (int)level.limboCams[i].angles[2], level.limboCams[i].hasEnt ? level.limboCams[i].targetEnt : -1) );
			break;
		}
	}
}

/*
============
Cmd_SetSniperSpot_f
============
*/
void Cmd_SetSniperSpot_f( gentity_t *clent ) {
	gentity_t *spot;

	vmCvar_t	cvar_mapname;
	char		filename[MAX_QPATH];
	fileHandle_t f;
	char		buf[1024];

	if (!g_cheats.integer) return;
	if (!trap_Cvar_VariableIntegerValue("cl_running")) return;	// only allow locally playing client
	if (clent->s.number != 0) return;	// only allow locally playing client

	// drop a sniper spot here
	spot = G_Spawn();
	spot->classname = "bot_sniper_spot";
	VectorCopy( clent->r.currentOrigin, spot->s.origin );
	VectorCopy( clent->client->ps.viewangles, spot->s.angles );
	spot->aiTeam = clent->client->sess.sessionTeam;

	// output to text file
	trap_Cvar_Register( &cvar_mapname, "mapname", "", CVAR_SERVERINFO | CVAR_ROM );

	Com_sprintf( filename, sizeof(filename), "maps/%s.botents", cvar_mapname.string );
	if (trap_FS_FOpenFile( filename, &f, FS_APPEND ) < 0) {
		G_Error("Cmd_SetSniperSpot_f: cannot open %s for writing", filename );
	}

	Com_sprintf( buf, sizeof(buf), "{\n\"classname\" \"%s\"\n\"origin\" \"%.3f %.3f %.3f\"\n\"angles\" \"%.2f %.2f %.2f\"\n\"aiTeam\" \"%i\"\n}\n\n", spot->classname, spot->s.origin[0], spot->s.origin[1], spot->s.origin[2], spot->s.angles[0], spot->s.angles[1], spot->s.angles[2], spot->aiTeam );
	trap_FS_Write( buf, strlen(buf), f );

	trap_FS_FCloseFile( f );

	G_Printf( "dropped sniper spot\n" );

	return;
}

void G_PrintAccuracyLog( gentity_t *ent );

/*
============
Cmd_SetWayPoint_f
============
*/
/*void Cmd_SetWayPoint_f( gentity_t *ent ) {
	char	arg[MAX_TOKEN_CHARS];
	vec3_t	forward, muzzlePoint, end, loc;
	trace_t	trace;

	if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		trap_SendServerCommand( ent-g_entities, "print \"Not allowed to set waypoints as spectator.\n\"" );
		return;
	}

	if ( trap_Argc() != 2 ) {
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );

	AngleVectors( ent->client->ps.viewangles, forward, NULL, NULL );

	VectorCopy( ent->r.currentOrigin, muzzlePoint );
	muzzlePoint[2] += ent->client->ps.viewheight;

	VectorMA( muzzlePoint, 8192, forward, end );
	trap_Trace( &trace, muzzlePoint, NULL, NULL, end, ent->s.number, MASK_SHOT );

	if( trace.surfaceFlags & SURF_NOIMPACT )
		return;

	VectorCopy( trace.endpos, loc );

	G_SetWayPoint( ent, atoi(arg), loc );
}*/

/*
============
Cmd_ClearWayPoint_f
============
*/
/*void Cmd_ClearWayPoint_f( gentity_t *ent ) {

	if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		trap_SendServerCommand( ent-g_entities, "print \"Not allowed to clear waypoints as spectator.\n\"" );
		return;
	}

	G_RemoveWayPoint( ent->client );
}*/

void Cmd_WeaponStat_f ( gentity_t* ent ) {
	char buffer[16];
	extWeaponStats_t stat;

	if(!ent || !ent->client) {
		return;
	}

	if( trap_Argc() != 2 ) {
		return;
	}
	trap_Argv( 1, buffer, 16 );
	stat = atoi(buffer);

	trap_SendServerCommand( ent-g_entities, va( "rws %i %i", ent->client->sess.aWeaponStats[stat].atts, ent->client->sess.aWeaponStats[stat].hits ) );
}

void Cmd_IntermissionWeaponStats_f ( gentity_t* ent ) {
	char buffer[1024];
	int i, clientNum;

	if( !ent || !ent->client ) {
		return;
	}

	trap_Argv( 1, buffer, sizeof( buffer ) );

	if( trap_Argc() != 2 || !NITMOD_ParseProtocolSigned( buffer, &clientNum ) ||
		clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		return;
	}

	Q_strncpyz( buffer, "imws ", sizeof( buffer ) );
	for( i = 0; i < WS_MAX; i++ ) {
		Q_strcat( buffer, sizeof( buffer ), va( "%i %i %i ", level.clients[clientNum].sess.aWeaponStats[i].atts, level.clients[clientNum].sess.aWeaponStats[i].hits, level.clients[clientNum].sess.aWeaponStats[i].kills ) );
	}

	trap_SendServerCommand( ent-g_entities, buffer );
}

void Cmd_IntermissionHitRegions_f( gentity_t *ent ) {
	char buffer[1024], argument[16];
	int clientNum, i, total = 0;

	if( !ent || !ent->client || trap_Argc() != 2 ) return;
	trap_Argv( 1, argument, sizeof( argument ) );
	if( !NITMOD_ParseProtocolSigned( argument, &clientNum ) ||
		clientNum < 0 || clientNum >= MAX_CLIENTS ) return;

	for( i = 0; i < HR_NUM_HITREGIONS; i++ ) {
		total += level.clients[clientNum].pers.playerStats.hitRegions[i];
	}
	Q_strncpyz( buffer, "imhr ", sizeof( buffer ) );
	for( i = 0; i < HR_NUM_HITREGIONS; i++ ) {
		int hits = level.clients[clientNum].pers.playerStats.hitRegions[i];
		Q_strcat( buffer, sizeof( buffer ), va( "%i %.1f ", hits,
			total ? 100.f * (float)hits / (float)total : 0.f ) );
	}
	trap_SendServerCommand( ent - g_entities, buffer );
}

void G_MakeReady( gentity_t* ent ) {
	ent->client->ps.eFlags |= EF_READY;
	ent->s.eFlags |= EF_READY;
	// rain - #105 - moved this set here
	ent->client->pers.ready = qtrue;
}

void G_MakeUnready( gentity_t* ent ) {
	ent->client->ps.eFlags &= ~EF_READY;
	ent->s.eFlags &= ~EF_READY;
	// rain - #105 - moved this set here
	ent->client->pers.ready = qfalse;
}

void Cmd_IntermissionReady_f ( gentity_t* ent ) {
	if( !ent || !ent->client ) {
		return;
	}

	G_MakeReady( ent );
}

void Cmd_IntermissionPlayerKillsDeaths_f ( gentity_t* ent ) {
	char buffer[1024];
	int i;

	if( !ent || !ent->client ) {
		return;
	}

	Q_strncpyz( buffer, "impkd ", sizeof( buffer ) );
	for( i = 0; i < MAX_CLIENTS; i++ ) {
		if( g_entities[i].inuse ) {
			Q_strcat( buffer, sizeof( buffer ), va( "%i %i ", level.clients[i].sess.kills, level.clients[i].sess.deaths ) );
		} else {
			Q_strcat( buffer, sizeof( buffer ), "0 0 " );
		}
	}

	trap_SendServerCommand( ent-g_entities, buffer );
}

void G_CalcClientAccuracies( void ) {
	int i, j;
	int shots, hits;

	for( i = 0; i < MAX_CLIENTS; i++ ) {
		shots = 0;
		hits = 0;

		if( g_entities[i].inuse ) {
			for( j = 0; j < WS_MAX; j++ ) {
				shots += level.clients[i].sess.aWeaponStats[j].atts;
				hits += level.clients[i].sess.aWeaponStats[j].hits;
			}

			level.clients[ i ].acc = shots ? (100 * hits) / (float)shots : 0;
		} else {
			level.clients[ i ].acc = 0;
		}
	}	
}


void Cmd_IntermissionWeaponAccuracies_f ( gentity_t* ent ) {
	char buffer[1024];
	int i;

	if( !ent || !ent->client ) {
		return;
	}

	G_CalcClientAccuracies();

	Q_strncpyz( buffer, "imwa ", sizeof( buffer ) );
	for( i = 0; i < MAX_CLIENTS; i++ ) {
		Q_strcat( buffer, sizeof( buffer ), va( "%i ", (int)level.clients[ i ].acc ) );
	}

	trap_SendServerCommand( ent-g_entities, buffer );
}

void Cmd_SelectedObjective_f ( gentity_t* ent ) {
	int i, val;
	char buffer[16];
	vec_t dist, neardist = 0;
	int nearest = -1;


	if(!ent || !ent->client) {
		return;
	}

//	if( ent->client->sess.sessionTeam != TEAM_SPECTATOR && !(ent->client->ps.pm_flags & PMF_LIMBO) ) {
//		return;
//	}

	if( trap_Argc() != 2 ) {
		return;
	}
	trap_Argv( 1, buffer, 16 );
	val = atoi(buffer) + 1;


	for( i = 0; i < level.numLimboCams; i++ ) {
		if( !level.limboCams[i].spawn && level.limboCams[i].info == val ) {			
			if( !level.limboCams[i].hasEnt ) {
				VectorCopy( level.limboCams[i].origin, ent->s.origin2 );
				ent->r.svFlags |= SVF_SELF_PORTAL_EXCLUSIVE;
				trap_SendServerCommand( ent-g_entities, va( "portalcampos %i %i %i %i %i %i %i %i", val-1, (int)level.limboCams[i].origin[0], (int)level.limboCams[i].origin[1], (int)level.limboCams[i].origin[2], (int)level.limboCams[i].angles[0], (int)level.limboCams[i].angles[1], (int)level.limboCams[i].angles[2], level.limboCams[i].hasEnt ? level.limboCams[i].targetEnt : -1) );

				break;
			} else {
				dist = VectorDistanceSquared( level.limboCams[i].origin, g_entities[level.limboCams[i].targetEnt].r.currentOrigin );
				if( nearest == -1 || dist < neardist ) {
					nearest = i;
					neardist = dist;
				}
			}
		}
	}

	if( nearest != -1 ) {
		i = nearest;

		VectorCopy( level.limboCams[i].origin, ent->s.origin2 );
		ent->r.svFlags |= SVF_SELF_PORTAL_EXCLUSIVE;
		trap_SendServerCommand( ent-g_entities, va( "portalcampos %i %i %i %i %i %i %i %i", val-1, (int)level.limboCams[i].origin[0], (int)level.limboCams[i].origin[1], (int)level.limboCams[i].origin[2], (int)level.limboCams[i].angles[0], (int)level.limboCams[i].angles[1], (int)level.limboCams[i].angles[2], level.limboCams[i].hasEnt ? level.limboCams[i].targetEnt : -1) );
	}
}

void Cmd_Ignore_f (gentity_t* ent ) {
	char	cmd[MAX_TOKEN_CHARS];
	int		matches[MAX_CLIENTS],count,cnum;

	trap_Argv( 1, cmd, sizeof( cmd ) );		

	if(!*cmd) {
		trap_SendServerCommand( ent-g_entities, "print \"^9usage: ^gignore [name|slot#]\n\"" );
		return;
	}

	count = ClientNumbersFromString(cmd,matches);
	if(count != 1) {
		char error[1024];
		G_NITMOD_MatchOnePlayerText(matches,count,error,sizeof(error));
		trap_SendServerCommand( ent-g_entities, va("print \"^1ignore %s\n\"",error) );
		return;
	}

	cnum = matches[0];
	if(cnum == ent-g_entities) {
		trap_SendServerCommand( ent-g_entities, "print \"^1ignore error: ^9You can't ignore yourself\n\"" );
		return;
	}
	if(!g_entities[cnum].client) return;
	if(COM_BitCheck( ent->client->sess.ignoreClients, cnum )) {
		trap_SendServerCommand( ent-g_entities, va("print \"^1ignore error: ^9You are already ignoring ^7%s\n\"",g_entities[cnum].client->pers.netname) );
		return;
	}

	COM_BitSet( ent->client->sess.ignoreClients, cnum );
	trap_SendServerCommand( ent-g_entities, va("print \"^xignore: ^7%s^9 added to your ignore list\n\"",g_entities[cnum].client->pers.netname) );
	trap_SendServerCommand( cnum, va("chat \"%s^9 is now ignoring you\" -2",ent->client->pers.netname) );
}

void Cmd_TicketTape_f ( void ) {
/*	char	cmd[MAX_TOKEN_CHARS];

	trap_Argv( 1, cmd, sizeof( cmd ) );

	trap_SendServerCommand( -1, va( "tt \"LANDMINES SPOTTED <STOP> CHECK COMMAND MAP FOR DETAILS <STOP>\"\n", cmd ));*/
}

void Cmd_UnIgnore_f (gentity_t* ent ) {
	char	cmd[MAX_TOKEN_CHARS];
	int		matches[MAX_CLIENTS],count,cnum,i;

	trap_Argv( 1, cmd, sizeof( cmd ) );		

	if(!*cmd) {
		trap_SendServerCommand( ent-g_entities, "print \"^9usage: ^gunignore [name|slot#]\n\"" );
		if(*(long long *)ent->client->sess.ignoreClients != 0) {
			trap_SendServerCommand( ent-g_entities, "print \"^xunignore: ^9You are currently ignoring:\n\"" );
			for(i=0;i<g_maxclients.integer && i<MAX_CLIENTS;++i) {
				if(!COM_BitCheck( ent->client->sess.ignoreClients, i )) continue;
				if(!g_entities[i].client) continue;
				trap_SendServerCommand( ent-g_entities, va("print \" ^9%2d^g: ^7%s\n\"",i,g_entities[i].client->pers.netname) );
			}
		}
		return;
	}

	count = ClientNumbersFromString(cmd,matches);
	cnum = -1;
	if(count > 0) {
		/* The reference build walks the matches, remembers the last ignored
		 * one and drops the slots that are not ignored from the count. */
		int remaining = count;
		for(i=0;i<count;++i) {
			if(COM_BitCheck( ent->client->sess.ignoreClients, matches[i] )) {
				cnum = matches[i];
				if(i+1 >= count) break;
				continue;
			}
			remaining--;
			if(remaining <= i+1) break;
		}
		if(remaining == 1 && cnum >= 0 && g_entities[cnum].client) {
			COM_BitClear( ent->client->sess.ignoreClients, cnum );
			trap_SendServerCommand( ent-g_entities, va("print \"^xunignore: ^7%s^9 removed from your ignore list\n\"",g_entities[cnum].client->pers.netname) );
			trap_SendServerCommand( cnum, va("chat \"^7%s ^9has stopped ignoring you\" -2",ent->client->pers.netname) );
			return;
		}
	}

	trap_SendServerCommand( ent-g_entities, "print \"^1unignore error: ^9No match found. Use /unignore with no parameter for a list\n\"" );
}

static void G_NITMOD_CleanPrivateMessage(const char *input, char *output, int outputSize) {
	int used = 0;
	if(!output || outputSize < 1) return;
	while(input && *input && used < outputSize - 1) {
		unsigned char c = (unsigned char)*input++;
		if(c < 32 || c == '"' || c == '\\') continue;
		output[used++] = (char)c;
	}
	output[used] = '\0';
}

qboolean G_NITMOD_ClientMuted(gentity_t *ent) {
	if(ent && ent->client && G_NITMOD_AccountMuted((int)(ent-g_entities))) return qtrue;
	if(!ent || !ent->client || !ent->client->sess.muted) return qfalse;
	if(ent->client->nitmodMuteUntil > 0 && level.time >= ent->client->nitmodMuteUntil) {
		ent->client->sess.muted = qfalse;
		ent->client->nitmodMuteUntil = 0;
		trap_SendServerCommand(ent - g_entities, "cpm \"^3You have been un-muted\"");
		ClientUserinfoChanged(ent - g_entities);
		return qfalse;
	}
	return qtrue;
}

/* Original ClientThink_real checks the current Cvar against the start time,
 * including duration zero, before its msec early return. */
void G_NITMOD_UpdateCensorMute(gentity_t *ent) {
	gclient_t *client;
	int duration, elapsed;
	if(!ent || !(client = ent->client) || !client->sess.muted ||
		client->sess.nitmodCensorMuteTime == -1) return;
	/* Original ClientThink_real 0x403b2..0x403c3: wrapping SUB/IMUL,
	 * followed by a signed, strictly-greater comparison. */
	duration = (int)((unsigned int)G_NITMOD_LegacyCvarInteger("g_censorMuteTime", 0) * 1000u);
	elapsed = (int)((unsigned int)level.time - (unsigned int)client->sess.nitmodCensorMuteTime);
	if(elapsed <= duration) return;
	trap_SendServerCommand(ent - g_entities,
		"print \"^5You've been auto-unmuted. Language penalty lifted.\n\"");
	client->sess.muted = qfalse;
	client->sess.nitmodCensorMuteTime = -1;
	trap_SendServerCommand(-1, va("pop \"^8CENSOR: ^7%s^7 has been auto-unmuted.\"",
		client->pers.netname));
	/* Re-evaluate a separately persisted admin mute when publishing userinfo. */
	ClientUserinfoChanged(ent - g_entities);
}

void G_NITMOD_SetClientMute(gentity_t *ent, qboolean muted, int durationSeconds) {
	if(!ent || !ent->client) return;
	if(durationSeconds > 2147483) durationSeconds = 2147483;
	ent->client->sess.muted = muted;
	ent->client->sess.nitmodCensorMuteTime = -1;
	ent->client->nitmodMuteUntil = muted && durationSeconds > 0 ?
		level.time + durationSeconds * 1000 : 0;
	ClientUserinfoChanged(ent - g_entities);
}

/*
 * Original unescape_string @ 0x1105d0.
 *
 * Expands the "=XY" form used by the chat/private-message protocols back into
 * the byte it encodes.  The high digit deliberately excludes 0 and 1 so that
 * escaped text can never produce control bytes.  Anything that does not match
 * the pattern is copied through unchanged.
 */
void unescape_string( char *text )
{
	static const char *const highDigits = "23456789ABCDEF";
	static const char *const lowDigits = "0123456789ABCDEF";
	char	*src, *dst, code[3];

	if ( strlen( text ) <= 2 || !strchr( text, '=' ) ) {
		return;
	}

	src = text;
	dst = text;
	while ( *src ) {
		if ( *src == '=' && src[1] && src[2] &&
			 strchr( highDigits, src[1] ) && strchr( lowDigits, src[2] ) ) {
			code[0] = src[1];
			code[1] = src[2];
			code[2] = '\0';
			*dst++ = (char)strtol( code, NULL, 16 );
			src += 3;
			continue;
		}
		*dst++ = *src++;
	}
	*dst = '\0';
}

/*
 * Original G_PrivateMessage @ 0x6d050.
 *
 * Called from ClientCommand for "m"/"pm" and from Cmd_Say_f for the
 * "say /m ..." family, so it re-derives both the command word and the
 * argument positions from the re-concatenated command line instead of
 * trap_Argv():  "m target text" uses tokens 1/2, "say /m target text"
 * uses tokens 2/3.
 *
 * Order of operations in the original:
 *   mute -> g_privateMessages -> nopm permission (ncp 56) -> argument parse
 *   -> resolve targets -> per-target delivery -> PMSpec observers -> echo -> log
 *
 * The flood check is *not* here: ClientCommand performs it before calling.
 */
void G_PrivateMessage( gentity_t *ent ) {
	char		commandName[16];
	char		targetName[36];
	char		*message;
	const char	*senderName;
	int			targets[MAX_CLIENTS];
	int			count, i, senderNum;
	int			targetIndex, messageIndex;
	qboolean	isPlayer = qfalse;
	qboolean	selfSelected = qfalse;
	gentity_t	*lastTarget = NULL;

	senderNum = ent ? (int)( ent - g_entities ) : -1;

	if ( ent ) {
		if ( G_NITMOD_ClientMuted( ent ) ) {
			trap_SendServerCommand( senderNum, "chat \"^1PM Error^9: You are muted\" -2" );
			return;
		}
		if ( !G_NITMOD_LegacyCvarInteger( "g_privateMessages", 1 ) ) {
			trap_SendServerCommand( senderNum,
				"chat \"^1PM Error^9: Private messages disabled on this server\" -2" );
			return;
		}
		isPlayer = qtrue;
	}

	/* nopm: the original answers with nitmod_cp(ent, 0x38) == "ncp 56". */
	if ( nitrox_CheckPermission( ent, 0xe ) ) {
		nitmod_cp( ent, 0x38 );
		return;
	}

	commandName[0] = '\0';
	Q_SayArgv( 0, commandName, 12 );
	targetIndex = 1;
	messageIndex = 2;
	if ( !strcmp( commandName, "say" ) ) {
		commandName[0] = '\0';
		Q_SayArgv( 1, commandName, 12 );
		targetIndex = 2;
		messageIndex = 3;
	}

	if ( Q_SayArgc() <= messageIndex ) {
		trap_SendServerCommand( senderNum,
			va( "chat \"^9usage: ^g%s [name|slot#] [message]\" -2", commandName ) );
		return;
	}

	Q_SayArgv( targetIndex, targetName, sizeof( targetName ) );
	message = Q_SayConcatArgs( messageIndex );

	count = ClientNumbersFromString( targetName, targets );
	senderName = isPlayer ? ent->client->pers.netname : "console";

	if ( count >= 1 ) {
		for ( i = 0; i < count; i++ ) {
			int			n = targets[i];
			gentity_t	*target = &g_entities[n];

			lastTarget = target;
			if ( n == senderNum ) {
				selfSelected = qtrue;
			}

			if ( !COM_BitCheck( target->client->sess.ignoreClients, senderNum ) ) {
				trap_SendServerCommand( n,
					va( "pop \"^xPrivate message from ^7%s\"", senderName ) );
				trap_SendServerCommand( n,
					va( "chat \"^7%s ^0-> ^7%s ^0(^f%d^0):^7\" -2",
						senderName, targetName, count ) );
				trap_SendServerCommand( n, va( "lc \"%s\"", Q_CleanStr( message ) ) );
				G_AddEvent( target, NITMOD_LuaEventEncode( 98 ), 0 );
			} else {
				/* The original passes this format string without its %s
				 * argument; the placeholder therefore stays literal. */
				trap_SendServerCommand( senderNum,
					"chat \"^1PM Error^9: ^7%s ^9is ignoring you\" -2" );
			}
		}
	} else {
		trap_SendServerCommand( senderNum, "chat \"^1PM Error ^9: Player not found\" -2" );
		unescape_string( message );
		G_LogPrintf( "privmsg: %s: %s: %s\n", senderName, targetName, message );
		return;
	}

	/* PMSpec: spectators holding the pmspec permission see every private
	 * message except the ones they sent and the last resolved target. */
	for ( i = 0; i < level.numConnectedClients; i++ ) {
		int			n = level.sortedClients[i];
		gentity_t	*observer;

		if ( n < 0 || n >= MAX_CLIENTS ) {
			continue;
		}
		observer = &g_entities[n];
		if ( !observer->client ) {
			continue;
		}
		if ( !nitrox_CheckPermission( observer, 0xc ) ) {
			continue;
		}
		if ( observer->client->sess.sessionTeam != TEAM_SPECTATOR ) {
			continue;
		}
		if ( observer == ent || observer == lastTarget ) {
			continue;
		}
		trap_SendServerCommand( n,
			va( "chat \"^xPMSpec : ^7%s ^9-> ^7%s^9 (^f%d^9): ^7\" -2",
				senderName, targetName, count ) );
		trap_SendServerCommand( n, va( "lc \"%s\"", Q_CleanStr( message ) ) );
	}

	if ( !selfSelected ) {
		trap_SendServerCommand( senderNum,
			va( "chat \"^7%s^7 ^9-> ^7%s^9: (^f%d^9):^7\" -2",
				senderName, targetName, count ) );
		trap_SendServerCommand( senderNum, va( "lc \"%s\"", Q_CleanStr( message ) ) );
	}

	unescape_string( message );
	G_LogPrintf( "privmsg: %s: %s: %s\n", senderName, targetName, message );
}

/*
=================
Cmd_SwapPlacesWithBot_f
=================
*/
void Cmd_SwapPlacesWithBot_f( gentity_t *ent, int botNum ) {
	gentity_t *botent;
	gclient_t cl, *client;
	clientPersistant_t	saved;
	clientSession_t sess;
	int		persistant[MAX_PERSISTANT];
	//
	client = ent->client;
	//
	botent = &g_entities[botNum];
	if (!botent->client) return;
	// if this bot is dead
	if (botent->health <= 0 && (botent->client->ps.pm_flags & PMF_LIMBO)) {
		trap_SendServerCommand( ent-g_entities, "print \"Bot is in limbo mode, cannot swap places.\n\"" );
		return;
	}
	//
	if (client->sess.sessionTeam != botent->client->sess.sessionTeam) {
		trap_SendServerCommand( ent-g_entities, "print \"Bot is on different team, cannot swap places.\n\"" );
		return;
	}
	//
	// copy the client information
	cl = *botent->client;
	//
	G_DPrintf( "Swapping places: %s in for %s\n", ent->client->pers.netname, botent->client->pers.netname);
	// kill the bot
	botent->flags &= ~FL_GODMODE;
	botent->client->ps.stats[STAT_HEALTH] = botent->health = 0;
	player_die (botent, ent, ent, 100000, MOD_SWAP_PLACES);
	// make sure they go into limbo mode right away, and dont show a corpse
	limbo( botent, qfalse );
	// respawn the player
	ent->client->ps.pm_flags &= ~PMF_LIMBO; // JPW NERVE turns off limbo
	// copy the location
	VectorCopy( cl.ps.origin, ent->s.origin );
	VectorCopy( cl.ps.viewangles, ent->s.angles );
	// copy session data, so we spawn in as the same class
	// save items
	saved = client->pers;
	sess = client->sess;
	memcpy( persistant, ent->client->ps.persistant, sizeof(persistant) );
	// give them the right weapons/etc
	*client = cl;
	client->sess = sess;
	client->sess.playerType = ent->client->sess.latchPlayerType = cl.sess.playerType;
	client->sess.playerWeapon = ent->client->sess.latchPlayerWeapon = cl.sess.playerWeapon;
	client->sess.playerWeapon2 = ent->client->sess.latchPlayerWeapon2 = cl.sess.playerWeapon2;
	// spawn them in
	ClientSpawn(ent, qtrue);
	// restore items
	client->pers = saved;
	memcpy( ent->client->ps.persistant, persistant, sizeof(persistant) );
	client->ps = cl.ps;
	client->ps.clientNum = ent->s.number;
	ent->health = client->ps.stats[STAT_HEALTH];
	SetClientViewAngle( ent, cl.ps.viewangles );
	// make sure they dont respawn immediately after they die
	client->pers.lastReinforceTime = 0;
}

/* Original Nitmod G_PlayDead, reconstructed against typed ET 2.60 state. */
static void G_NITMOD_PlayDead_f( gentity_t *ent ) {
	playerState_t *ps;

	if( !ent || !ent->client || ent->health < 0 ) {
		return;
	}
	ps = &ent->client->ps;
	/* Original0x51a74..0x51aa5 checks poison, weaponDelay and only the
	 * movement-lock bit; ducking or knockback alone do not prevent toggling. */
	if( (ps->eFlags & NITMOD_EF_POISONED) || ps->weaponDelay != 0 ||
		(ps->pm_flags & PMF_TIME_LOCKPLAYER) ) {
		return;
	}

	if( ps->eFlags & EF_SPARE0 ) {
		if( ps->pm_type != PM_DEAD ) {
			return;
		}
	} else {
		if( !G_NITMOD_LegacyCvarInteger("g_playDead", 1) ||
			ps->pm_type != PM_NORMAL ) {
			return;
		}
	}

	ps->pm_type = PM_PLAYDEAD;
	ent->r.contents = CONTENTS_CORPSE;
}


/*
=================
ClientCommand
=================
*/
/* Original ClientCommand 0x61a24..0x61aa0 and Nit_AdminChat 0x10cbe0.
 * SHA256 84a7e7958952f804d65fbe6db6b4758ea0cf6b596b26a514a68de0ba3bd9ef49. */
static void G_NITMOD_DamageCommand(gentity_t *ent) {
	float total=ent->client->sess.nitmodTotalHits;
	float team=ent->client->sess.nitmodTeamHits;
	float percent=total!=0.0f ? team/total*100.0f : 0.0f;
	trap_SendServerCommand((int)(ent-g_entities),
		va("print \"Team Hits: %.2f Total Hits: %.2f Pct: %.2f Limit: %d\n\"",
		(double)team,(double)total,(double)percent,
		G_NITMOD_LegacyCvarInteger("g_teamDamageRestriction",0)));
}
/*
 * Original Nit_AdminChat @ 0x218780 ("ma" / "say /ma").
 *
 * Demo/replay clients are refused, mute is checked before the permission, the
 * message is re-derived from ConcatArgs(0) with a two-token shift for the
 * "say /ma" form, and the loop *stops* at the first replay client it meets.
 * Both the recipient list and the pop/chat lines use the raw netname; the lc
 * line uses Q_CleanStr in place.
 */
void Nit_AdminChat( gentity_t *ent ) {
	char	*message;
	char	command[12];
	int		argIndex, i;

	if ( !ent || !ent->client ) {
		return;
	}
	if ( ent->client->pers.nitmodDemoClient ) {
		return;
	}
	if ( G_NITMOD_ClientMuted( ent ) ) {
		G_shrubbot_print( ent, "^1Adminchat Error ^9: You are muted\n" );
		return;
	}
	if ( !nitrox_CheckPermission( ent, 0xd ) ) {
		G_shrubbot_print( ent, "^1Error ^9: You don't have the permission to use AdminChat\n" );
		return;
	}

	argIndex = 1;
	command[0] = '\0';
	Q_SayArgv( 0, command, sizeof( command ) );
	if ( command[0] == 's' && command[1] == 'a' && command[2] == 'y' ) {
		if ( command[3] == '\0' ) {
			argIndex = 2;
			Q_SayArgv( 1, command, sizeof( command ) );
		} else {
			argIndex = 1;
		}
	}

	message = Q_SayConcatArgs( argIndex );
	if ( argIndex >= Q_SayArgc() || !message || !*message ) {
		G_shrubbot_print( ent, "^9usage: ma [message]\n" );
		return;
	}

	for ( i = 0; i < level.numConnectedClients; i++ ) {
		int			target = level.sortedClients[i];
		gentity_t	*recipient;

		if ( target < 0 || target >= MAX_CLIENTS ) {
			continue;
		}
		recipient = &g_entities[target];
		if ( ( recipient->r.svFlags & SVF_BOT ) || !recipient->client ) {
			continue;
		}
		/* Original stops at a replay client in this sorted recipient list. */
		if ( recipient->client->pers.nitmodDemoClient ) {
			return;
		}
		if ( !nitrox_CheckPermission( recipient, 0xd ) ) {
			continue;
		}
		trap_SendServerCommand( target,
			va( "pop \"^xAdminChat from ^7%s\"", ent->client->pers.netname ) );
		trap_SendServerCommand( target,
			va( "chat \"^7%s^1(AdminChat):\" -2", ent->client->pers.netname ) );
		trap_SendServerCommand( target, va( "lc \"%s\"", Q_CleanStr( message ) ) );
		G_AddEvent( recipient, NITMOD_LuaEventEncode( 98 ), 0 );
	}

	G_LogPrintf( "adminchat: %s: %s\n", ent->client->pers.netname, message );
}

/*
 * Inline flood window used by ClientCommand for say / say_team / m / pm.
 *
 * Original behaviour (0x7a26b and 0x7a36c):
 *   - the 30 s window start is re-armed once it has expired;
 *   - while the cooldown (nitmodFloodNextTime) is still in the future the
 *     command is rejected unless the client holds nocensorflood; a client
 *     that does hold it additionally re-arms the cooldown;
 *   - otherwise a client without the permission whose counter exceeds
 *     g_floodthreshold inside the window is rejected and gets a 500 ms
 *     cooldown;
 *   - accepted commands bump the counter and arm the g_floodWait cooldown.
 * Only the private-message path prints a rejection notice.
 */
static qboolean G_NITMOD_InlineFloodReject( gentity_t *ent, qboolean privateMessage ) {
	clientPersistant_t	*pers;
	int					now;

	if ( !ent || !ent->client ) {
		return qfalse;
	}
	if ( !G_NITMOD_LegacyCvarInteger( "g_floodprotect", 1 ) ) {
		return qfalse;
	}

	pers = &ent->client->pers;
	now = level.time;

	if ( now - pers->nitmodFloodWindowTime > 30000 ) {
		pers->nitmodFloodWindowTime = now;
	}

	if ( now < pers->nitmodFloodNextTime ) {
		if ( !nitrox_CheckPermission( ent, 1 ) ) {
			if ( privateMessage ) {
				G_shrubbot_print( ent, "^1Flood Protection ^3: ^7Rejecting private message!\n" );
			}
			return qtrue;
		}
		pers->nitmodFloodCount++;
		pers->nitmodFloodNextTime = now + G_NITMOD_LegacyCvarInteger( "g_floodWait", 1000 );
		return qfalse;
	}

	if ( !nitrox_CheckPermission( ent, 1 ) ) {
		if ( ( now - pers->nitmodFloodWindowTime < 30001 ) &&
			 pers->nitmodFloodCount > G_NITMOD_LegacyCvarInteger( "g_floodthreshold", 6 ) ) {
			pers->nitmodFloodNextTime = now + 500;
			if ( privateMessage ) {
				G_shrubbot_print( ent, "^1Flood Protection ^3: ^7Rejecting private message!\n" );
			}
			return qtrue;
		}
	}

	pers->nitmodFloodCount++;
	pers->nitmodFloodNextTime = now + G_NITMOD_LegacyCvarInteger( "g_floodWait", 1000 );
	return qfalse;
}

/*
 * Original ClientCommand @ 0x7a1b0.
 *
 * Dispatch order recovered from the binary.  The behaviours that differ from
 * the upstream ET:Legacy chain are:
 *
 *   - the mute state (sess.muted OR the shrubbot mute list) is sampled once,
 *     before the command word is inspected;
 *   - say / say_team / m / pm share the inline flood window and only the
 *     private-message form prints a rejection notice;
 *   - say_team has no spectator rejection at all;
 *   - vsay / vsay_team / say_buddy / vsay_buddy use ClientIsFlooding()
 *     instead of the inline window;
 *   - the admin/custom command chain is entered only when the client holds
 *     silentcmds, and everything in it is refused during intermission.
 */
void ClientCommand( int clientNum ) {
	gentity_t	*ent;
	char		cmd[MAX_TOKEN_CHARS];
	char		argument[MAX_TOKEN_CHARS];
	char		id[32];
	char		buffer[16];
	int			index;
	qboolean	muted;

	ent = g_entities + clientNum;
	if ( !ent->client ) {
		return;		// not fully in game yet
	}

	/* 0x7a1c6: sess.muted OR the shrubbot mute list, sampled once. */
	muted = G_shrubbot_mute_check( ent );

	trap_Argv( 0, cmd, sizeof( cmd ) );

	if ( !strcmp( cmd, "lua_status" ) ) {
		G_NITMOD_LuaStatus( clientNum );
		return;
	}
	if ( G_NITMOD_LuaCommand( clientNum, cmd ) ) {
		return;
	}

	/* Rebuild-only protocol extension; the 2.3.5 binary has no equivalent. */
	if ( !Q_stricmp( cmd, NITMOD_CAPABILITIES_COMMAND ) ) {
		int			 version;
		unsigned int capabilities;
		/* This is a fixed two-field protocol message.  Do not let a malformed
		 * client command accidentally negotiate a partial capability set. */
		if ( trap_Argc() != 3 ) {
			return;
		}
		trap_Argv( 1, argument, sizeof( argument ) );
		if( !NITMOD_ParseProtocolInteger( argument, &version ) ) {
			return;
		}
		trap_Argv( 2, argument, sizeof( argument ) );
		if( !NITMOD_ParseProtocolUnsigned( argument, &capabilities ) ) {
			return;
		}
		G_NITMOD_ClientCapabilities( clientNum, version, capabilities );
		return;
	}

	/* Rebuild-only security logins (sslogin/sclogin live in a table-driven
	 * dispatcher in the original). */
	if ( G_NITMOD_ShoutcasterCommand( clientNum, cmd ) ) {
		return;
	}

	if ( !strcmp( cmd, "say" ) ) {
		if ( G_NITMOD_InlineFloodReject( ent, qfalse ) ) {
			return;
		}
		if ( muted ) {
			return;
		}
		Cmd_Say_f( ent, SAY_ALL, qfalse );
		return;
	}

	if ( G_NITMOD_GlobalStatsCommand( clientNum, cmd ) ) {
		return;
	}

	if ( !strcmp( cmd, "m" ) ) {
		if ( G_NITMOD_InlineFloodReject( ent, qtrue ) ) {
			return;
		}
		G_PrivateMessage( ent );
		return;
	}

	if ( !strcmp( cmd, "ma" ) ) {
		Nit_AdminChat( ent );
		return;
	}

	if ( !strcmp( cmd, "pm" ) ) {
		if ( G_NITMOD_InlineFloodReject( ent, qtrue ) ) {
			return;
		}
		G_PrivateMessage( ent );
		return;
	}

	if ( !strcmp( cmd, "damage" ) ) {
		G_NITMOD_DamageCommand( ent );
		return;
	}

	if ( !strcmp( cmd, "say_team" ) ) {
		if ( G_NITMOD_InlineFloodReject( ent, qfalse ) ) {
			return;
		}
		if ( muted ) {
			return;
		}
		Cmd_Say_f( ent, SAY_TEAM, qfalse );
		return;
	}

	if ( !strcmp( cmd, "vsay" ) ) {
		if ( ClientIsFlooding( ent, 0 ) && !nitrox_CheckPermission( ent, 1 ) ) {
			return;
		}
		if ( muted || trap_Argc() < 2 ) {
			return;
		}
		trap_Argv( 1, id, sizeof( id ) );
		G_VoiceWithText( ent, NULL, SAY_ALL, id, ConcatArgs( 2 ), qfalse );
		return;
	}

	if ( !strcmp( cmd, "vsay_team" ) ) {
		if ( ClientIsFlooding( ent, 0 ) && !nitrox_CheckPermission( ent, 1 ) ) {
			return;
		}
		if ( muted || trap_Argc() < 2 ) {
			return;
		}
		trap_Argv( 1, id, sizeof( id ) );
		G_VoiceWithText( ent, NULL, SAY_TEAM, id, ConcatArgs( 2 ), qfalse );
		return;
	}

	if ( !strcmp( cmd, "say_buddy" ) ) {
		if ( ClientIsFlooding( ent, 0 ) && !nitrox_CheckPermission( ent, 1 ) ) {
			return;
		}
		if ( muted ) {
			return;
		}
		Cmd_Say_f( ent, SAY_BUDDY, qfalse );
		return;
	}

	if ( !strcmp( cmd, "vsay_buddy" ) ) {
		if ( ClientIsFlooding( ent, 0 ) && !nitrox_CheckPermission( ent, 1 ) ) {
			return;
		}
		if ( muted ) {
			return;
		}
		trap_Argv( 2, buffer, sizeof( buffer ) );
		index = (int)strtol( buffer, NULL, 10 );
		if ( index < 0 ) {
			index = 0;
		}
		if ( trap_Argc() <= index + 2 ) {
			return;
		}
		trap_Argv( index + 3, id, sizeof( id ) );
		G_VoiceWithText( ent, NULL, SAY_BUDDY, id, ConcatArgs( index + 4 ), qfalse );
		return;
	}

	if ( !strcmp( cmd, "score" ) ) {
		Cmd_Score_f( ent );
		return;
	}
	if ( !strcmp( cmd, "vote" ) ) {
		Cmd_Vote_f( ent );
		return;
	}
	if ( !strcmp( cmd, "fireteam" ) ) {
		Cmd_FireTeam_MP_f( ent );
		return;
	}
	if ( !strcmp( cmd, "showstats" ) ) {
		G_PrintAccuracyLog( ent );
		return;
	}
	if ( !strcmp( cmd, "rconAuth" ) ) {
		Cmd_AuthRcon_f( ent );
		return;
	}
	if ( !strcmp( cmd, "ignore" ) ) {
		Cmd_Ignore_f( ent );
		return;
	}
	if ( !strcmp( cmd, "unignore" ) ) {
		Cmd_UnIgnore_f( ent );
		return;
	}
	if ( !strcmp( cmd, "obj" ) ) {
		Cmd_SelectedObjective_f( ent );
		return;
	}
	if ( !strcmp( cmd, "impkd" ) ) {
		Cmd_IntermissionPlayerKillsDeaths_f( ent );
		return;
	}
	if ( !strcmp( cmd, "imwa" ) ) {
		Cmd_IntermissionWeaponAccuracies_f( ent );
		return;
	}
	if ( !strcmp( cmd, "imws" ) ) {
		Cmd_IntermissionWeaponStats_f( ent );
		return;
	}
	if ( !strcmp( cmd, "imhr" ) ) {
		Cmd_IntermissionHitRegions_f( ent );
		return;
	}
	if ( !strcmp( cmd, "imready" ) ) {
		Cmd_IntermissionReady_f( ent );
		return;
	}
	if ( !strcmp( cmd, "mapvote" ) ) {
		G_NITMOD_MapVoteCast( ent );
		return;
	}
	if ( !strcmp( cmd, "immaplist" ) ) {
		G_NITMOD_MapVoteSendList( ent );
		return;
	}
	if ( !strcmp( cmd, "imvotetally" ) ) {
		G_NITMOD_MapVoteSendTally( ent );
		return;
	}
	if ( !strcmp( cmd, "ws" ) ) {
		Cmd_WeaponStat_f( ent );
		return;
	}
	if ( !strcmp( cmd, "forcetapout" ) ) {
		/* Original: only a dead client on Axis or Allies is forced out. */
		if ( ent->health > 0 ) {
			return;
		}
		if ( (unsigned)( ent->client->sess.sessionTeam - 1 ) > 1 ) {
			return;
		}
		limbo( ent, qtrue );
		return;
	}

	// OSP
	// Do these outside as we don't want to advertise it in the help screen
	if( !strcmp( cmd, "wstats" ) ) {
		G_statsPrint( ent, 1 );
		return;
	}
	if( !strcmp( cmd, "sgstats" ) ) {	// Player game stats
		G_statsPrint( ent, 2 );
		return;
	}
	if( !strcmp( cmd, "stshots" ) ) {	// "Topshots" accuracy rankings
		G_weaponStatsLeaders_cmd( ent, qtrue, qtrue );
		return;
	}
	if( !strcmp( cmd, "rs" ) ) {
		Cmd_ResetSetup_f( ent );
		return;
	}

	if ( G_commandCheck( ent, cmd, qtrue ) ) {
		return;
	}

	if ( !strcmp( cmd, "fu" ) ) {
		Cmd_FullUpdate_f( ent );
		return;
	}

	if ( G_NITMOD_LegacySessionCommand( clientNum, cmd ) ) {
		return;
	}

	if ( !strcmp( cmd, "register" ) ) {
                nitrox_user_register( ent );
                return;
        }
        if ( !strcmp( cmd, "login" ) ) {
                nitrox_user_login( ent );
                return;
        }
        if ( !strcmp( cmd, "mailto" ) ) {
                nitrox_MailTo( ent );
                return;
        }
        if ( !strcmp( cmd, "mails" ) ) {
                nitrox_CheckMails( ent );
                return;
        }
        if ( !strcmp( cmd, "deletemail" ) ) {
                char mailId[3];
                trap_Argv( 1, mailId, 3 );
                if ( mailId[0] == '\0' ) {
                        trap_SendServerCommand( clientNum, "print \"^1Deletemail: ^9You must specify a mail ID\n\"" );
                        return;
                }
                nitrox_DeleteMail( ent, (int)strtol( mailId, NULL, 10 ) );
                return;
        }

        if ( G_NITMOD_AccountCommand( clientNum, cmd ) ) {
		return;
	}


	/* Original 0x7b37c: the shrubbot/custom command table is only consulted
	 * for clients holding silentcmds; everyone else falls through. */
#ifdef NITMOD_NEW_ADMIN
	if ( nitrox_CheckPermission( ent, 2 ) && G_shrubbot_cmd_check( ent ) ) {
		return;
	}
#else
	if ( nitrox_CheckPermission( ent, 2 ) && G_NITMOD_AdminCommand( clientNum, cmd ) ) {
		return;
	}
#endif

	// ignore all other commands when at intermission
	if ( level.intermissiontime ) {
		CPx( clientNum, va( "print \"^3%s^7 not allowed during intermission.\n\"", cmd ) );
		return;
	}

	/* Rebuild-only commands: the 2.3.5 binary does not dispatch these at all
	 * (they come from the ET:Legacy base).  They are handled here so the
	 * recovered give/.../dropweapon chain below stays exactly as found. */
	if ( !strcmp( cmd, "listbotgoals" ) ) {
		Cmd_ListBotGoals_f( ent );
		return;
	}
	if ( !strcmp( cmd, "stopCamera" ) ) {
		Cmd_StopCamera_f( ent );
		return;
	}
	if ( !strcmp( cmd, "setCameraOrigin" ) ) {
		Cmd_SetCameraOrigin_f( ent );
		return;
	}
	if ( !strcmp( cmd, "cameraInterrupt" ) ) {
		Cmd_InterruptCamera_f( ent );
		return;
	}
	if ( !strcmp( cmd, "setsniperspot" ) ) {
		Cmd_SetSniperSpot_f( ent );
		return;
	}

	if ( !strcmp( cmd, "give" ) ) {
		Cmd_Give_f( ent );
	} else if ( !strcmp( cmd, "god" ) ) {
		Cmd_God_f( ent );
	} else if ( !strcmp( cmd, "nofatigue" ) ) {
		Cmd_Nofatigue_f( ent );
	} else if ( !strcmp( cmd, "notarget" ) ) {
		Cmd_Notarget_f( ent );
	} else if ( !strcmp( cmd, "noclip" ) ) {
		Cmd_Noclip_f( ent );
	} else if ( !strcmp( cmd, "kill" ) ) {
		Cmd_Kill_f( ent );
	} else if ( !strcmp( cmd, "follownext" ) ) {
		Cmd_FollowCycle_f( ent, 1 );
	} else if ( !strcmp( cmd, "followprev" ) ) {
		Cmd_FollowCycle_f( ent, -1 );
	} else if ( !strcmp( cmd, "where" ) ) {
		Cmd_Where_f( ent );
	} else if ( !strcmp( cmd, "setviewpos" ) ) {
		Cmd_SetViewpos_f( ent );
	} else if ( !strcmp( cmd, "setspawnpt" ) ) {
		Cmd_SetSpawnPoint_f( ent );
	} else if ( G_commandCheck( ent, cmd, qfalse ) ) {
		return;
	} else if ( !strcmp( cmd, "playdead" ) ) {
		G_NITMOD_PlayDead_f( ent );
	} else if ( !strcmp( cmd, "dropobj" ) ) {
		G_NITMOD_DropObjective_f( ent );
	} else if ( !strcmp( cmd, "dropweapon" ) &&
				G_NITMOD_LegacyCvarInteger( "n_allowDropWeapon", 0 ) ) {
		G_DropWeapon( ent, G_GetPrimaryWeaponForClient( ent->client ) );
	} else {
		trap_SendServerCommand( clientNum, va( "print \"unknown cmd[lof] %s\n\"", cmd ) );
	}
}

/* Original ExecGive, invoked only after command authorization. */
#include "nitmod_weapon_ids.h"
#include "nitmod_skills.h"
void G_NITMOD_ExecGive(gentity_t *ent,const char *name,const char *arg,const char *extra) {
    static const char *skillCvars[]={"skill_battlesense","skill_engineer","skill_medic","skill_fieldops","skill_lightweapons","skill_soldier","skill_covertops"};
    int amount=atoi(arg),i,all=!strcmp(name,"all");gitem_t *item;
    if(!ent || !ent->client) return;
    if(!Q_stricmpn(name,"skill",5)) {
        nitmodSkillThresholds_t thresholds;char text[MAX_CVAR_VALUE_STRING];
        NITMOD_DefaultSkillThresholds(&thresholds);
        for(i=0;i<SK_NUM_SKILLS;++i) if(!*arg || amount==i) {
            int current=ent->client->sess.skill[i];float points=20,reportedPoints;
            trap_Cvar_VariableStringBuffer(skillCvars[i],text,sizeof(text));
            NITMOD_ParseSkillThresholdRow(text,thresholds.threshold[i]);
            if(current>=0 && current<5) points=roundf(thresholds.threshold[i][current+1]-ent->client->sess.skillpoints[i]);
            reportedPoints=points;
            if(*arg && *extra) points=atoi(extra);
            G_AddSkillPoints(ent,i,points);
            if(g_debugSkills.integer) G_DebugAddSkillPoints(ent,i,reportedPoints,"give skill");
        }
        return;
    }
    if(!Q_stricmpn(name,"medal",5)) {
        for(i=0;i<SK_NUM_SKILLS;++i) if(!ent->client->sess.medals[i]) ent->client->sess.medals[i]=1;
        ClientUserinfoChanged(ent-g_entities);return;
    }
    if(all || !Q_stricmpn(name,"health",6)) {
        if((ent->client->ps.pm_flags & PMF_LIMBO) || ent->health<=0) return;
        ent->health=amount?(int)((unsigned int)ent->health+(unsigned int)amount):ent->client->ps.stats[STAT_MAX_HEALTH];
        if(!all) return;
    }
    if(all || !strcmp(name,"weapons")) {
        for(i=0;i<52;++i) { int weapon=NITMOD_NativeWeaponId(i);if(BG_WeaponInWolfMP(weapon)) COM_BitSet(ent->client->ps.weapons,weapon); }
        if(!all) return;
    }
    if(all || !Q_stricmpn(name,"ammo",4)) {
        if(amount) { i=ent->client->ps.weapon;if(i && i!=WP_SATCHEL && i!=WP_SATCHEL_DET) Add_Ammo(ent,i,amount,qtrue); }
        else for(i=1;i<52;++i) { int weapon=NITMOD_NativeWeaponId(i);if(i!=26 && i!=27 && COM_BitCheck(ent->client->ps.weapons,weapon)) Add_Ammo(ent,weapon,9999,qtrue); }
        if(!all) return;
    }
    if(!Q_stricmpn(name,"allammo",7) && amount) {
        for(i=1;i<52;++i) Add_Ammo(ent,NITMOD_NativeWeaponId(i),amount,qtrue);
        if(!all) return;
    }
    if(all || !strcmp(name,"keys")) { ent->client->ps.stats[STAT_KEYS]=0x1fffe;if(!all) return; }
    if(all || !strcmp(name,"charge")) ent->client->ps.classWeaponTime=(int)0xfff0bdc1u;
    if(all) return;
    item=BG_FindItem(name);if(!item) item=BG_FindItemForClassName(name);
    if(item) Drop_Item(ent,item,0,qfalse);
}
