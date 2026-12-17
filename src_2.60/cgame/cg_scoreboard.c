// cg_scoreboard -- draw the scoreboard on top of the game screen
#include "cg_local.h"
#include "cg_nitmod_hud.h"
#include "cg_nitmod_config.h"
#include "cg_nitmod_scoreboard.h"
#include "cg_nitmod_mapvote.h"

vmCvar_t cg_pingColors;


/* Original CG_ScoresDown_f: released double press <=249 ms, with a
 * strictly greater than 500 ms toggle cooldown. State belongs to cg and
 * is reset on a new map. Double arithmetic avoids signed timer overflow. */
void CG_NitmodScoreKeyDown(void) {
	double sincePress = (double)cg.time - cg.nitmodScoreLastPress;
	double sinceToggle = (double)cg.time - cg.nitmodScoreLastToggle;
	if (!NITMOD_UsesNitmodHud()) return;
	if (!cg.showScores && cg.nitmodScorePressSeen && sincePress >= 0 &&
	    sincePress <= 249 && sinceToggle > 500) {
		cg.nitmodScoreSortKD = !cg.nitmodScoreSortKD;
		cg.nitmodScoreLastToggle = cg.time;
	}
	cg.nitmodScoreLastPress = cg.time;
	cg.nitmodScorePressSeen = qtrue;
}

/* Sort a view, never the score storage consumed by multipart sc/kd updates.
 * Original comparison is kills descending, then deaths ascending, NOT ratio.
 * Equal pairs retain server order (deterministic tie handling). */
int CG_NitmodScoreOrder(int *order, int capacity) {
	int i, count = 0, limit = cg.numScores;
	if (!order || capacity <= 0) return 0;
	if (limit > MAX_CLIENTS) limit = MAX_CLIENTS;
	for (i = 0; i < limit && count < capacity; ++i) {
		int client = cg.scores[i].client;
		if (client < 0 || client >= MAX_CLIENTS) continue;
		order[count++] = i;
	}
	if (NITMOD_UsesNitmodHud() && cg.nitmodScoreSortKD) {
		for (i = 1; i < count; ++i) {
			int row = order[i], j = i;
			const score_t *a = &cg.scores[row];
			while (j > 0) {
				const score_t *b = &cg.scores[order[j - 1]];
				if (a->kills < b->kills || (a->kills == b->kills && a->deaths >= b->deaths)) break;
				order[j] = order[j - 1];
				--j;
			}
			order[j] = row;
		}
	}
	return count;
}

int CG_NitmodPingColor(int ping) {
	if(!cg_pingColors.integer) return 7;
	if(ping <= 100) return 2;
	if(ping <= 200) return 3;
	if(ping <= 350) return 8;
	return 1;
}

const char *CG_NitmodPingText(int ping) {
	if(ping == -1) return "^2CONN.^7";
	return va("^%i%4i^7", CG_NitmodPingColor(ping), ping);
}

nitmodScoreboardPlan_t CG_NitmodScoreboardPlan(int gametype, qboolean intermission) {
	nitmodScoreboardPlan_t plan;
	plan.axisRows = plan.alliedRows = intermission ? 20 : 25;
	plan.deathmatch = gametype == 8;
	if(gametype == GT_WOLF_STOPWATCH && intermission)
		plan.axisRows = plan.alliedRows = 15;
	return plan;
}

qboolean CG_NitmodCountryFlagUV(int code, float *s0, float *t0, float *s1, float *t1) {
	int column, row;
	if(code < 0 || code >= 255 || !s0 || !t0 || !s1 || !t1) return qfalse;
	column = code & 15;
	row = code >> 4;
	*s0 = column / 16.0f; *t0 = row / 16.0f;
	*s1 = (column + 1) / 16.0f; *t1 = (row + 1) / 16.0f;
	return qtrue;
}

static qboolean CG_NitmodDrawCountryFlag(float x, float y, const clientInfo_t *client) {
	float s0, t0, s1, t1;
	if(!client || !NITMOD_UsesNitmodHud() || !cg_countryflags.integer ||
	   !cgs.media.countryFlags || !CG_NitmodCountryFlagUV(client->countryCode, &s0, &t0, &s1, &t1)) return qfalse;
	CG_DrawPicST(x - 11, y - 7, 32, 32, s0, t0, s1, t1, cgs.media.countryFlags);
	return qtrue;
}


#define	SCOREBOARD_WIDTH	(31*BIGCHAR_WIDTH)

vec4_t clrUiBack = { .039f, .047f, .067f, .88f };
vec4_t clrUiBar = { .055f, .066f, .09f, .95f };

/*
=================
WM_DrawObjectives
=================
*/

#define INFO_PLAYER_WIDTH		134
#define INFO_SCORE_WIDTH		56
#define INFO_XP_WIDTH			36
#define INFO_CLASS_WIDTH		50
#define INFO_LATENCY_WIDTH		40
#define INFO_LIVES_WIDTH		20
#define INFO_TEAM_HEIGHT		24
#define INFO_BORDER				2
#define INFO_LINE_HEIGHT		30
#define INFO_TOTAL_WIDTH		(INFO_PLAYER_WIDTH + INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH)

int WM_DrawObjectives( int x, int y, int width, float fade ) {
	const char *s, *str;
	int tempy, rows;
	int msec, mins, seconds, tens; // JPW NERVE
	vec4_t tclr =	{ 0.6f,		0.6f,		0.6f,		1.0f };
	vec4_t ncDim = { .45f, .49f, .56f, 1.f }, ncWhite = { .96f, .95f, .93f, 1.f }, ncLineV = { .15f, .18f, .23f, 1.f };
	qboolean ncl = NITMOD_UsesNitmodHud() && cg_legacyScoreboard.integer;

	if ( cg.snap->ps.pm_type == PM_INTERMISSION ) {
		const char *s, *buf, *shader = NULL, *flagshader = NULL, *nameshader = NULL;

		// Moved to CG_DrawIntermission
/*		static int doScreenshot = 0, doDemostop = 0;

		// OSP - End-of-level autoactions
		if(!cg.demoPlayback) {
			if(!cg.latchVictorySound) {
				if(cg_autoAction.integer & AA_SCREENSHOT) {
					doScreenshot = cg.time + 1000;
				}
				if(cg_autoAction.integer & AA_STATSDUMP) {
					CG_dumpStats_f();
				}
				if((cg_autoAction.integer & AA_DEMORECORD) && (cgs.gametype == GT_WOLF_STOPWATCH && cgs.currentRound != 1)) {
					doDemostop = cg.time + 5000;	// stats should show up within 5 seconds
				}
			}
			if(doScreenshot > 0 && doScreenshot < cg.time) {
				CG_autoScreenShot_f();
				doScreenshot = 0;
			}
			if(doDemostop > 0 && doDemostop < cg.time) {
				trap_SendConsoleCommand("stoprecord\n");
				doDemostop = 0;
			}
		}
*/
		rows = 8;
		y += SMALLCHAR_HEIGHT * ( rows - 1 );

		s = CG_ConfigString( CS_MULTI_MAPWINNER );
		buf = Info_ValueForKey( s, "winner" );

		if ( atoi( buf ) == -1 )
			str = "ITS A TIE!";
		else if ( atoi( buf ) ) {
			str = "ALLIES";
//			shader = "ui/assets/portraits/allies_win";
			flagshader = "ui/assets/portraits/allies_win_flag.tga";
			nameshader = "ui/assets/portraits/text_allies.tga";

/*			if ( !cg.latchVictorySound ) {
				cg.latchVictorySound = qtrue;
				trap_S_StartLocalSound( trap_S_RegisterSound( "sound/music/allies_win.wav", qtrue ), CHAN_LOCAL_SOUND );	// FIXME: stream
			}*/
		}
		else {
			str = "AXIS";
//			shader = "ui/assets/portraits/axis_win";
			flagshader = "ui/assets/portraits/axis_win_flag.tga";
			nameshader = "ui/assets/portraits/text_axis.tga";

/*			if ( !cg.latchVictorySound ) {
				cg.latchVictorySound = qtrue;
				trap_S_StartLocalSound( trap_S_RegisterSound( "sound/music/axis_win.wav", qtrue ), CHAN_LOCAL_SOUND );	// FIXME: stream
			}*/
		}

		y += SMALLCHAR_HEIGHT * ( ( rows - 2 ) / 2 );

		if ( flagshader ) {
			CG_DrawPic( 100, 10, 210, 136, trap_R_RegisterShaderNoMip( flagshader ) );
			CG_DrawPic( 325, 10, 210, 136, trap_R_RegisterShaderNoMip( flagshader ) );
		}

		if ( shader )
			CG_DrawPic( 229, 10, 182, 136, trap_R_RegisterShaderNoMip( shader ) );
		if ( nameshader ) {
			CG_DrawPic( 140, 50, 127, 64, trap_R_RegisterShaderNoMip( nameshader ) );
			CG_DrawPic( 365, 50, 127, 64, trap_R_RegisterShaderNoMip( "ui/assets/portraits/text_win.tga" ) );
		}
		return y;
	}
// JPW NERVE -- mission time & reinforce time
	else {
		tempy = y;
		rows = 1;

		{
                int barH = ( NITMOD_UsesNitmodHud() && cg_legacyScoreboard.integer ) ? 38 : 21;
                CG_FillRect( x-5, y-2, width+5, barH, clrUiBack );
                CG_FillRect( x-5, y-2, width+5, barH, clrUiBar );
                CG_DrawRect_FixedBorder( x-5, y-2, width+5, barH, 1, ncLineV );
        }

		y += SMALLCHAR_HEIGHT * ( rows - 1 );
		if( cgs.timelimit > 0.0f ) {
			msec = ( cgs.timelimit * 60.f * 1000.f ) - ( cg.time - cgs.levelStartTime );

			seconds = msec / 1000;
			mins = seconds / 60;
			seconds -= mins * 60;
			tens = seconds / 10;
			seconds -= tens * 10;
		} else {
			msec = mins = tens = seconds = 0;
		}

		if( cgs.gamestate != GS_PLAYING ) {
			s = va("%s %s", CG_TranslateString("MISSION TIME:"),  CG_TranslateString("WARMUP"));
		} else if ( msec < 0 && cgs.timelimit > 0.0f ) {
			if ( cgs.gamestate == GS_WAITING_FOR_PLAYERS )
				s = va( "%s %s", CG_TranslateString( "MISSION TIME:" ),  CG_TranslateString( "GAME STOPPED" ) );
			else
				s = va( "%s %s", CG_TranslateString( "MISSION TIME:" ),  CG_TranslateString( "SUDDEN DEATH" ) );
		} else {
			s = va( "%s   %2.0f:%i%i", CG_TranslateString( "MISSION TIME:" ), (float)mins, tens, seconds ); // float cast to line up with reinforce time
		}

		if ( ncl ) {
			const char *val;
			if ( cgs.gamestate == GS_PLAYING && !( msec < 0 && cgs.timelimit > 0.0f ) ) {
				val = va( "%i:%i%i", mins, tens, seconds );
			} else {
				const char *c = strrchr( s, ':' );
				val = c ? c + 1 : s;
				while ( *val == ' ' ) val++;
			}
			CG_Text_Paint_Ext( x + 6, y + 8, 0.15f, 0.15f, ncDim, "MISSION TIME", 0, 0, 0, &cgs.media.limboFont1 );
			CG_Text_Paint_Ext( x + 6, y + 31, 0.36f, 0.36f, ncWhite, val, 0, 0, 0, &cgs.media.limboFont1 );
			if ( cgs.gamestate == GS_PLAYING && cgs.timelimit > 0.0f && msec >= 0 ) {
				float vw = CG_Text_Width_Ext( val, 0.36f, 0, &cgs.media.limboFont1 );
				int rs = (int)( cgs.timelimit * 60.f ), rm = rs / 60;
				rs -= rm * 60;
				CG_Text_Paint_Ext( x + 6 + vw + 6, y + 31, 0.20f, 0.20f, ncDim, va( "/ %i:%02i", rm, rs ), 0, 0, 0, &cgs.media.limboFont1 );
			}
		} else {
			CG_Text_Paint_Ext( x, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		}

		if( cgs.gametype != GT_WOLF_LMS ) {
			if(cgs.clientinfo[cg.snap->ps.clientNum].team == TEAM_AXIS || cgs.clientinfo[cg.snap->ps.clientNum].team == TEAM_ALLIES) {
				msec = CG_CalculateReinfTime( qfalse ) * 1000;
			}
			else // no team (spectator mode)
				msec = 0;

			if (msec) {
				seconds = msec / 1000;
				mins = seconds / 60;
				seconds -= mins * 60;
				tens = seconds / 10;
				seconds -= tens * 10;

				s = va( "%s %2.0f:%i%i", CG_TranslateString( "REINFORCE TIME:" ), (float)mins, tens, seconds );
				if ( ncl ) {
					const char *rv = va( "%i:%i%i", mins, tens, seconds );
					float rr = x + width - 10;
					CG_Text_Paint_Ext( rr - CG_Text_Width_Ext( "REINFORCE", 0.15f, 0, &cgs.media.limboFont1 ), y + 8, 0.15f, 0.15f, ncDim, "REINFORCE", 0, 0, 0, &cgs.media.limboFont1 );
					CG_Text_Paint_Ext( rr - CG_Text_Width_Ext( rv, 0.36f, 0, &cgs.media.limboFont1 ), y + 31, 0.36f, 0.36f, ncWhite, rv, 0, 0, 0, &cgs.media.limboFont1 );
				} else
				CG_Text_Paint_Ext( ( ( NITMOD_UsesNitmodHud() && cg_legacyScoreboard.integer ) ? x + width - 10 : 640 - 20 ) - CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 ), y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
			}
		}

		// NERVE - SMF
		if ( cgs.gametype == GT_WOLF_STOPWATCH ) {
			int w;
			s = va( "%s %i", CG_TranslateString( "STOPWATCH ROUND" ), cgs.currentRound + 1 );

			w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );

			CG_Text_Paint_Ext( x + ( width - 5 ) * 0.5f - w * 0.5f, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		} else if( cgs.gametype == GT_WOLF_LMS ) {
			int w;
			s = va( "%s %i  %s %i-%i", CG_TranslateString( "ROUND" ), cgs.currentRound + 1, CG_TranslateString( "SCORE" ), cg.teamWonRounds[1], cg.teamWonRounds[0] );
			w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );

			CG_Text_Paint_Ext( x + ( width - 5 ) * 0.5f - w * 0.5f, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		} else if( cgs.gametype == GT_WOLF_CAMPAIGN ) {
			int w;
			s = va( "MAP %i of %i", cgs.currentCampaignMap + 1, cgs.campaignData.mapCount );
			w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );

			CG_Text_Paint_Ext( x + ( width - 5 ) * 0.5f - w * 0.5f, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		} else if(NITMOD_UsesNitmodHud()) {
			char cycle[64];
			if(CG_NitmodScoreboardCycleText(NITMOD_GameState(), cgs.gametype, cycle, sizeof(cycle))) {
					int w = CG_Text_Width_Ext(cycle, .15f, 0, &cgs.media.limboFont1);
					CG_Text_Paint_Ext(x + ( width - 5 ) * 0.5f - w * 0.5f, y + 8, .15f, .15f, ncDim, cycle, 0, 0, 0, &cgs.media.limboFont1);
			} else if ( cg_legacyScoreboard.integer ) {
                                int mw = CG_Text_Width_Ext( "MAP", .15f, 0, &cgs.media.limboFont1 );
                                CG_Text_Paint_Ext( x + ( width - 5 ) * 0.5f - mw * 0.5f, y + 8, .15f, .15f, ncDim, "MAP", 0, 0, 0, &cgs.media.limboFont1 );
                        }
		}
		
		if ( ncl ) {
                const char *mapName = cgs.arenaInfoLoaded ? cgs.arenaData.longname : cgs.rawmapname;
                float mapW = CG_Text_Width_Ext( mapName, 0.30f, 0, &cgs.media.limboFont1 );
                CG_Text_Paint_Ext( x + ( width - 5 ) * 0.5f - mapW * 0.5f, y + 31, 0.30f, 0.30f, ncWhite, mapName, 0, 0, 0, &cgs.media.limboFont1 );
                y += 8;
        }
		
		y += SMALLCHAR_HEIGHT * 2;
	}
// jpw

	return y;
}

static void WM_DrawClientScore( int x, int y, score_t *score, float *color, float fade ) {
	int maxchars, offset;
	int i, j;
	float tempx;
	vec4_t hcolor;
	clientInfo_t *ci;
	char buf[64];

	if ( y + SMALLCHAR_HEIGHT >= 470 )
		return;

	ci = &cgs.clientinfo[score->client];

	if ( score->client == cg.snap->ps.clientNum ) {
		tempx = x;

		hcolor[3] = fade * 0.3;
		VectorSet( hcolor, .88f, .64f, .23f );

		CG_FillRect( tempx, y + 1, INFO_PLAYER_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
		tempx += INFO_PLAYER_WIDTH;

		if ( ci->team == TEAM_SPECTATOR ) {
			int width;
			width = INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH;

			CG_FillRect( tempx, y + 1, width - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
			tempx += width;
		} else {
			CG_FillRect( tempx, y + 1, INFO_CLASS_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
			tempx += INFO_CLASS_WIDTH;

			if( cg_gameType.integer == GT_WOLF_LMS ) {
				CG_FillRect( tempx, y + 1, INFO_SCORE_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
				tempx += INFO_SCORE_WIDTH;
			} else {
				CG_FillRect( tempx, y + 1, INFO_XP_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
				tempx += INFO_XP_WIDTH;				
			}

			CG_FillRect( tempx, y + 1, INFO_LATENCY_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
			tempx += INFO_LATENCY_WIDTH;

			if( cg_gameType.integer != GT_WOLF_LMS ) {
				CG_FillRect( tempx, y + 1, INFO_LIVES_WIDTH - INFO_BORDER, SMALLCHAR_HEIGHT - 1, hcolor );
				tempx += INFO_LIVES_WIDTH;
			}
		}
	}

	tempx = x;

	// DHM - Nerve
	VectorSet( hcolor, 1, 1, 1 );
	hcolor[3] = fade;

	maxchars = 16;
	offset = 0;

	if ( ci->team != TEAM_SPECTATOR ) {
		if ( ci->powerups & ( (1 << PW_REDFLAG) | (1 << PW_BLUEFLAG) ) ) {
			CG_DrawPic( tempx-4, y, 16, 16, cgs.media.objectiveShader );
			offset += 8;
			tempx += 12;
			maxchars -= 2;
		}

		// draw the skull icon if out of lives
		if( score->respawnsLeft == -2 || (cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR && ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == -1 ) ) {
			CG_DrawPic( tempx, y, 18, 18, cgs.media.scoreEliminatedShader );
			offset += 18;
			tempx += 18;
			maxchars -= 2;
		} else if( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR && ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == 0 ) {
			CG_DrawPic( tempx + 1, y + 1, 16, 16, cgs.media.medicIcon );
			offset += 18;
			tempx += 18;
			maxchars -= 2;			
		}
	}

	// draw name
	if(CG_NitmodDrawCountryFlag(tempx, y, ci)) { tempx += 16; maxchars -= 2; offset += 16; }
	CG_DrawStringExt( tempx, y, ci->name, hcolor, qfalse, qfalse, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, maxchars );
	maxchars -= CG_DrawStrlen( ci->name );

	// draw medals
	buf[0] = '\0';
	for( i = 0; i < SK_NUM_SKILLS; i++ ) {
		for( j = 0; j < ci->medals[i]; j++ )
			Q_strcat( buf, sizeof(buf), va( "^%c%c", COLOR_RED + i, skillNames[i][0] ) );
	}
	maxchars--;
	CG_DrawStringExt( tempx + (BG_drawStrlen(ci->name) * SMALLCHAR_WIDTH + SMALLCHAR_WIDTH), y, buf, hcolor, qfalse, qfalse, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, maxchars );

	tempx += INFO_PLAYER_WIDTH - offset;

	if ( ci->team == TEAM_SPECTATOR ) {
		const char *s;
		int w, totalwidth;

		totalwidth = INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH - 8;

		s = NITMOD_UsesNitmodHud() ? CG_NitmodSpectatorLabel(ci, score->ping) : CG_TranslateString( "^3SPECTATOR" );
		w = CG_DrawStrlen( s ) * SMALLCHAR_WIDTH;

		CG_DrawSmallString( tempx + totalwidth - w, y, s, fade );
		return;
	}
	// OSP - allow MV clients see the class of its merged client's on the scoreboard
	else if (NITMOD_UsesNitmodHud()) {
		CG_DrawStringExt(tempx, y + 1, va("^2%i^7/^1%i", score->kills, score->deaths),
			hcolor, qfalse, qfalse, 7, 14, 7);
	}
	else if ( cg.snap->ps.persistant[PERS_TEAM] == ci->team || CG_mvMergedClientLocate(score->client) ) {
		CG_DrawSmallString( tempx, y, CG_TranslateString( BG_ShortClassnameForNumber( score->playerClass ) ), fade );
	}
	tempx += INFO_CLASS_WIDTH;

	CG_DrawSmallString( tempx, y, va( "%3i", score->score ), fade );
	if( cg_gameType.integer == GT_WOLF_LMS ) {
		tempx += INFO_SCORE_WIDTH;
	} else {
		tempx += INFO_XP_WIDTH;
	}

	CG_DrawSmallString( tempx, y, CG_NitmodPingText(score->ping), fade );
	tempx += INFO_LATENCY_WIDTH;

	if( cg_gameType.integer != GT_WOLF_LMS ) {
		if( score->respawnsLeft >= 0 ) {
			CG_DrawSmallString( tempx, y, va( "%2i", score->respawnsLeft ), fade );
		} else {
			CG_DrawSmallString( tempx, y, " -", fade );
		}
		tempx += INFO_LIVES_WIDTH;
	}
}

const char* WM_TimeToString( float msec ) {
	int mins, seconds, tens;

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;
	tens = seconds / 10;
	seconds -= tens * 10;

	return va( "%i:%i%i", mins, tens, seconds );
}

static void WM_DrawClientScore_Small( int x, int y, score_t *score, float *color, float fade ) {
	int maxchars, offset;
	float tempx;
	vec4_t hcolor;
	clientInfo_t *ci;

	if ( y + SMALLCHAR_HEIGHT >= 470 )
		return;

	ci = &cgs.clientinfo[score->client];

	if ( score->client == cg.snap->ps.clientNum ) {
		tempx = x;

		hcolor[3] = fade * 0.3;
		VectorSet( hcolor, .88f, .64f, .23f );

		CG_FillRect( tempx, y + 1, INFO_PLAYER_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
		tempx += INFO_PLAYER_WIDTH;

		if ( ci->team == TEAM_SPECTATOR ) {
			int width;
			width = INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH;

			CG_FillRect( tempx, y + 1, width - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
			tempx += width;
		} else {
			CG_FillRect( tempx, y + 1, INFO_CLASS_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
			tempx += INFO_CLASS_WIDTH;

			if( cg_gameType.integer == GT_WOLF_LMS ) {
				CG_FillRect( tempx, y + 1, INFO_SCORE_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
				tempx += INFO_SCORE_WIDTH;
			} else {
				CG_FillRect( tempx, y + 1, INFO_XP_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
				tempx += INFO_XP_WIDTH;				
			}

			CG_FillRect( tempx, y + 1, INFO_LATENCY_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
			tempx += INFO_LATENCY_WIDTH;

			if( cg_gameType.integer != GT_WOLF_LMS ) {
				CG_FillRect( tempx, y + 1, INFO_LIVES_WIDTH - INFO_BORDER, MINICHAR_HEIGHT - 1, hcolor );
				tempx += INFO_LIVES_WIDTH;
			}
		}
	}

	tempx = x;

	// DHM - Nerve
	VectorSet( hcolor, 1, 1, 1 );
	hcolor[3] = fade;

	maxchars = 17;
	offset = 0;

	if ( ci->team != TEAM_SPECTATOR ) {
		if ( ci->powerups & ( (1 << PW_REDFLAG) | (1 << PW_BLUEFLAG) ) ) {
			CG_DrawPic( tempx-2, y-4, 20, 20, trap_R_RegisterShader( "models/multiplayer/treasure/treasure" ) );
			offset += 14;
			tempx += 14;
			maxchars -= 2;
		}

		// draw the skull icon if out of lives
		if ( score->respawnsLeft == -2 || ( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR && ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == -1 ) ) {
			CG_DrawPic( tempx, y, 12, 12, cgs.media.scoreEliminatedShader );
			offset += 14;
			tempx += 14;
			maxchars -= 2;
		} else if( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR && ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == 0 ) {
			CG_DrawPic( tempx + 1, y + 1, 10, 10, cgs.media.medicIcon );
			offset += 14;
			tempx += 14;
			maxchars -= 2;
		}
	}

	// draw name
	if(CG_NitmodDrawCountryFlag(tempx, y, ci)) { tempx += 16; maxchars -= 3; offset += 16; }
	CG_DrawStringExt( tempx, y, ci->name, hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, maxchars );
	tempx += INFO_PLAYER_WIDTH - offset;
	// dhm - nerve

	if ( ci->team == TEAM_SPECTATOR ) {
		const char *s;
		int w, totalwidth;

		totalwidth = INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH - 8;

		s = NITMOD_UsesNitmodHud() ? CG_NitmodSpectatorLabel(ci, score->ping) : CG_TranslateString( "^3SPECTATOR" );
		w = CG_DrawStrlen( s ) * MINICHAR_WIDTH;

		CG_DrawSmallString( tempx + totalwidth - w, y, s, fade );
		return;
	}
	else if (NITMOD_UsesNitmodHud()) {
		CG_DrawStringExt(tempx, y, va("^2%i^7/^1%i", score->kills, score->deaths),
			hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 8);
	}
	else if ( cg.snap->ps.persistant[PERS_TEAM] == ci->team ) {
		CG_DrawStringExt(	tempx, y, CG_TranslateString( BG_ShortClassnameForNumber( score->playerClass ) ), hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 0 );
//		CG_DrawSmallString( tempx, y, CG_TranslateString( s ), fade );
	}
	tempx += INFO_CLASS_WIDTH;

	CG_DrawStringExt( tempx, y, va( "%3i", score->score ), hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 0 );
	if( cg_gameType.integer == GT_WOLF_LMS ) {
		tempx += INFO_SCORE_WIDTH;
	} else {
		tempx += INFO_XP_WIDTH;
	}

	CG_DrawStringExt( tempx, y, CG_NitmodPingText(score->ping), hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 0 );
	tempx += INFO_LATENCY_WIDTH;

	if( cg_gameType.integer != GT_WOLF_LMS ) {
		if( score->respawnsLeft >= 0 ) {
			CG_DrawStringExt( tempx, y, va( "%2i", score->respawnsLeft ), hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 0 );
		} else {
			CG_DrawStringExt( tempx, y, " -", hcolor, qfalse, qfalse, MINICHAR_WIDTH, MINICHAR_HEIGHT, 0 );
		}
		tempx += INFO_LIVES_WIDTH;
	}
}

static int WM_DrawInfoLine( int x, int y, float fade ) {
	int w, defender, winner;
	const char *s;
	vec4_t tclr =	{ 0.6f,		0.6f,		0.6f,		1.0f };

	if ( cg.snap->ps.pm_type != PM_INTERMISSION ) {
		return y;
	}

	w = 360;
//	CG_DrawPic( 320 - w/2, y, w, INFO_LINE_HEIGHT, trap_R_RegisterShaderNoMip( "ui/assets/mp_line_strip.tga" ) );

	s = CG_ConfigString( CS_MULTI_INFO );
	defender = atoi( Info_ValueForKey( s, "defender" ) );

	s = CG_ConfigString( CS_MULTI_MAPWINNER );
	winner = atoi( Info_ValueForKey( s, "winner" ) );

	if ( cgs.currentRound ) {
		// first round
		s = va( CG_TranslateString( "CLOCK IS NOW SET TO %s!" ), WM_TimeToString( cgs.nextTimeLimit * 60.f * 1000.f ) );
	}
	else {
		// second round
		if ( !defender ) {
			if ( winner != defender )
				s = "ALLIES SUCCESSFULLY BEAT THE CLOCK!";
			else
				s = "ALLIES COULDN'T BEAT THE CLOCK!";
		}
		else {
			if ( winner != defender )
				s = "AXIS SUCCESSFULLY BEAT THE CLOCK!";
			else
				s = "AXIS COULDN'T BEAT THE CLOCK!";
		}

		s = CG_TranslateString( s );
	}

	CG_FillRect( 320 - w/2, y, w, 20, clrUiBar );
	CG_DrawRect_FixedBorder( 320 - w/2, y, w, 20, 1, colorBlack );

	w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );

	CG_Text_Paint_Ext( 320 - w*0.5f, y + 15, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
//	CG_DrawSmallString( 320 - w/2, ( y + INFO_LINE_HEIGHT / 2 ) - SMALLCHAR_HEIGHT / 2, s, fade );
	return y + INFO_LINE_HEIGHT + 6;
}

/* ---- Legacy-style scoreboard layout (Name, C, R, K/D, XP, Ping) ---- */
static void CG_NitmodLegacyRight( float right, float y, int cw, int ch, const char *s, float fade ) {
    vec4_t color = { 1.f, 1.f, 1.f, 1.f };
    color[3] = fade;
    CG_DrawStringExt( (int)( right - CG_DrawStrlen( s ) * cw ), (int)y, s, color, qfalse, qtrue, cw, ch, 0 );
}

static void CG_NitmodLegacyHeader( int x, int y, qboolean livesleft, team_t team, float fade ) {
    CG_DrawSmallString( x, y, CG_TranslateString( "Name" ), fade );
    CG_DrawSmallString( x + 110, y, "C", fade );
    CG_DrawSmallString( x + 126, y, "R", fade );
    CG_DrawSmallString( x + 190 - 3 * SMALLCHAR_WIDTH, y, "K/D", fade );
    CG_DrawSmallString( x + 246 - 2 * SMALLCHAR_WIDTH, y, cgs.gametype == GT_WOLF_LMS ? "Score" : "XP", fade );
    CG_DrawSmallString( x + 288 - 4 * SMALLCHAR_WIDTH, y, "Ping", fade );
    if ( livesleft && cgs.gametype != GT_WOLF_LMS ) {
        CG_DrawPicST( x + 289, y, 16, 16, 0.f, 0.f, 0.5f, 1.f,
            team == TEAM_ALLIES ? cgs.media.hudAlliedHelmet : cgs.media.hudAxisHelmet );
    }
}

static void CG_NitmodLegacyRow( int x, int y, score_t *score, float fade, qboolean compact, qboolean livesleft ) {
    clientInfo_t *ci = &cgs.clientinfo[score->client];
    int cw = compact ? 6 : 7, ch = compact ? 12 : 14;
    int rowHeight = compact ? MINICHAR_HEIGHT : SMALLCHAR_HEIGHT;
    int ty = y + ( compact ? -1 : 1 );
    int tx = x, maxchars = compact ? 18 : 15;
    int iconSize = rowHeight - 2;
    vec4_t white = { 1.f, 1.f, 1.f, 1.f }, hl = { .88f, .64f, .23f, .5f };
    char kd[32];

    if ( y + rowHeight >= 470 ) {
        return;
    }
    white[3] = fade;

    if ( score->client == cg.snap->ps.clientNum ) {
        hl[3] = .28f * fade;
        CG_FillRect( x - 5, y + 1, 310, rowHeight - 1, hl );
    }

    if ( ci->team != TEAM_SPECTATOR ) {
        if ( ci->powerups & ( ( 1 << PW_REDFLAG ) | ( 1 << PW_BLUEFLAG ) ) ) {
            CG_DrawPic( tx - 4, y, 16, 16, cgs.media.objectiveShader );
            tx += 12;
            maxchars -= 2;
        }
        if ( score->respawnsLeft == -2 || ( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR &&
                ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == -1 ) ) {
            CG_DrawPic( tx, y, 18, 18, cgs.media.scoreEliminatedShader );
            tx += 18;
            maxchars -= 2;
        } else if ( cgs.clientinfo[cg.clientNum].team != TEAM_SPECTATOR &&
                ci->team == cgs.clientinfo[cg.clientNum].team && cgs.clientinfo[score->client].health == 0 ) {
            CG_DrawPic( tx + 1, y + 1, 16, 16, cgs.media.medicIcon );
            tx += 18;
            maxchars -= 2;
        }
    }

    if ( CG_NitmodDrawCountryFlag( tx, y, ci ) ) {
        tx += 16;
        maxchars -= 2;
    }
    CG_DrawStringExt( tx, ty, ci->name, white, qfalse, qtrue, cw, ch, maxchars );

    if ( ci->team == TEAM_SPECTATOR ) {
        const char *sp = CG_NitmodSpectatorLabel( ci, score->ping );
        CG_NitmodLegacyRight( x + 288, ty, cw, ch, sp, fade );
        return;
    }

    if ( cg.snap->ps.persistant[PERS_TEAM] == ci->team || cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ||
            cg.snap->ps.pm_type == PM_INTERMISSION || CG_mvMergedClientLocate( score->client ) ) {
        CG_DrawPic( x + 110, y + 1, iconSize, iconSize, cgs.media.skillPics[BG_ClassSkillForClass( ci->cls )] );
        if ( ci->rank > 0 ) {
            CG_DrawPic( x + 126, y + 1, iconSize, iconSize, rankicons[ci->rank][0].shader );
        }
    }

    Com_sprintf( kd, sizeof( kd ), "^2%i^7/^1%i", score->kills, score->deaths );
    CG_NitmodLegacyRight( x + 190, ty, cw, ch, kd, fade );
    CG_NitmodLegacyRight( x + 246, ty, cw, ch, va( "^7%i", score->score ), fade );
    CG_NitmodLegacyRight( x + 288, ty, cw, ch,
        ( score->nitmodFlags & 2 ) ? "^3BOT" : CG_NitmodPingText( score->ping ), fade );

    if ( livesleft && cgs.gametype != GT_WOLF_LMS ) {
        CG_NitmodLegacyRight( x + 304, ty, cw, ch, score->respawnsLeft >= 0 ? va( "^7%i", score->respawnsLeft ) : "^7-", fade );
    }
}

static int WM_TeamScoreboard( int x, int y, team_t team, float fade, int maxrows ) {
	vec4_t hcolor;
	float tempx, tempy;
	int height, width;
	int i;
	int order[MAX_CLIENTS], orderedCount = CG_NitmodScoreOrder(order, MAX_CLIENTS);
	int count = 0;
	qboolean compact;
	qboolean nitmodMode = NITMOD_UsesNitmodHud(), legacy = nitmodMode && cg_legacyScoreboard.integer, original = nitmodMode && !legacy, lives = qtrue;
	int rowHeight;
	vec4_t tclr =	{ 0.88f,	0.64f,		0.23f,		1.0f };
	vec4_t ncLine = { .15f, .18f, .23f, 1.f };
	vec4_t ncTeam;
	if(nitmodMode) {
		const char *info = CG_ConfigString(CS_SERVERINFO);
		const char *value = Info_ValueForKey(info, "g_maxlives");
		lives = !*value || atoi(value) > 0 ||
		    atoi(Info_ValueForKey(info, "g_alliedmaxlives")) > 0 ||
		    atoi(Info_ValueForKey(info, "g_axismaxlives")) > 0;
	}

	/* Original WM_TeamScoreboard switches to 33 compact rows when the
	 * normal row limit is exceeded. Count before drawing the header. */
	cg.teamPlayers[team] = 0;
	for(i = 0; i < orderedCount; ++i) {
		int client = cg.scores[order[i]].client;
		if(client >= 0 && client < MAX_CLIENTS && cgs.clientinfo[client].team == team)
			++cg.teamPlayers[team];
	}
	compact = cg.teamPlayers[team] > maxrows;
	if(compact) maxrows = 33;
	rowHeight = compact ? MINICHAR_HEIGHT : SMALLCHAR_HEIGHT;
	height = rowHeight * maxrows;
	width = INFO_PLAYER_WIDTH + INFO_CLASS_WIDTH + INFO_SCORE_WIDTH + INFO_LATENCY_WIDTH;
        if ( legacy ) {
                width = 305;
        }

	if ( team == TEAM_AXIS ) { Vector4Set( ncTeam, .753f, .314f, .29f, 1.f ); }
	else if ( team == TEAM_ALLIES ) { Vector4Set( ncTeam, .31f, .525f, .753f, 1.f ); }
	else { Vector4Set( ncTeam, .88f, .64f, .23f, 1.f ); }
	if ( legacy && ( team == TEAM_AXIS || team == TEAM_ALLIES ) ) {
		vec4_t bc;
		if ( team == TEAM_AXIS ) { Vector4Set( bc, .54f, .21f, .20f, 1.f ); } else { Vector4Set( bc, .18f, .37f, .58f, 1.f ); }
		CG_FillRect( x-5, y-2, width+5, 26, bc );
		Vector4Set( hcolor, 0, 0, 0, fade );
	} else {
		CG_FillRect( x-5, y-2, width+5, 21, clrUiBack );
		CG_FillRect( x-5, y-2, width+5, 21, clrUiBar );
		Vector4Set( hcolor, 0, 0, 0, fade );
		CG_DrawRect_FixedBorder( x-5, y-2, width+5, 21, 1, ncLine );
		CG_FillRect( x-5, y-2, 4, 21, ncTeam );
	}

	// draw header
	if ( legacy && cg_gameType.integer != GT_WOLF_LMS && ( team == TEAM_AXIS || team == TEAM_ALLIES ) ) {
                float mean = 0.f, sd = 0.f;
                int n = 0, k;
                const char *s2;
                for ( k = 0; k < cg.numScores && k < MAX_CLIENTS; k++ ) {
                        int c = cg.scores[k].client;
                        if ( c < 0 || c >= MAX_CLIENTS || cgs.clientinfo[c].team != team ) {
                                continue;
                        }
                        mean += cg.scores[k].ping;
                        n++;
                }
                if ( n ) {
                        mean /= n;
                        for ( k = 0; k < cg.numScores && k < MAX_CLIENTS; k++ ) {
                                int c = cg.scores[k].client;
                                float d;
                                if ( c < 0 || c >= MAX_CLIENTS || cgs.clientinfo[c].team != team ) {
                                        continue;
                                }
                                d = cg.scores[k].ping - mean;
                                sd += d * d;
                        }
                        sd = sqrtf( sd / n );
                }
                {
                    vec4_t wh = { .96f, .95f, .93f, 1.f }, sub = { .96f, .90f, .90f, .85f };
                    const char *sc = va( "%d", cg.teamScores[team == TEAM_AXIS ? 0 : 1] );
                    trap_R_SetColor( colorWhite );
                    CG_DrawPic( x, y + 1, 80, 20, trap_R_RegisterShaderNoMip( team == TEAM_AXIS ? "ui/assets/nc_tab_axis.tga" : "ui/assets/nc_tab_allies.tga" ) );
                    trap_R_SetColor( NULL );
                    CG_Text_Paint_Ext( x + 88, y + 14, 0.16f, 0.16f, sub, va( "%d %s  -  AVG PING %.0f ms", cg.teamPlayers[team], cg.teamPlayers[team] < 2 ? "PLAYER" : "PLAYERS", mean ), 0, 0, 0, &cgs.media.limboFont1 );
                    CG_Text_Paint_Ext( x + width - 8 - CG_Text_Width_Ext( sc, 0.30f, 0, &cgs.media.limboFont1 ), y + 17, 0.30f, 0.30f, wh, sc, 0, 0, 0, &cgs.media.limboFont1 );
                }
        } else if( cg_gameType.integer == GT_WOLF_LMS ) {
		char *s;
		if ( team == TEAM_AXIS ) {
			s = va( "%s [%d] (%d %s)", "^1AXIS", cg.teamScores[0], cg.teamPlayers[team], CG_TranslateString("PLAYERS") );
			s = va( "%s ^3%s", s, cg.teamFirstBlood == TEAM_AXIS ? CG_TranslateString("FIRST BLOOD") : "" );

			CG_Text_Paint_Ext( x, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		} else if ( team == TEAM_ALLIES ) {
			s = va( "%s [%d] (%d %s)", "^4ALLIES", cg.teamScores[1], cg.teamPlayers[team], CG_TranslateString("PLAYERS") );
			s = va( "%s ^3%s", s, cg.teamFirstBlood == TEAM_ALLIES ? CG_TranslateString("FIRST BLOOD") : "" );

			CG_Text_Paint_Ext( x, y + 13, 0.25f, 0.25f, tclr, s, 0, 0, 0, &cgs.media.limboFont1 );
		}
	} else {
		if ( team == TEAM_AXIS ) {
			CG_Text_Paint_Ext( x, y + 13, 0.25f, 0.25f, tclr, va( "%s [%d] (%d %s)", "^1AXIS", cg.teamScores[0], cg.teamPlayers[team], CG_TranslateString("PLAYERS") ), 0, 0, 0, &cgs.media.limboFont1 );
		} else if ( team == TEAM_ALLIES ) {
			CG_Text_Paint_Ext( x, y + 13, 0.25f, 0.25f, tclr, va( "%s [%d] (%d %s)", "^4ALLIES", cg.teamScores[1], cg.teamPlayers[team], CG_TranslateString("PLAYERS") ), 0, 0, 0, &cgs.media.limboFont1 );
		}
	}

	y += SMALLCHAR_HEIGHT + 3 + ( legacy ? 5 : 0 );

	// save off y val
	tempy = y;

	// draw color bands
	for ( i = 0; i <= maxrows; i++ ) {
		if ( i % 2 == 0 )
			VectorSet( hcolor, .075f, .09f, .12f );
		else
			VectorSet( hcolor, .047f, .056f, .078f );
		hcolor[3] = fade * 0.85f;

		CG_FillRect( x-5, y, width+5, rowHeight+1, hcolor );
		trap_R_SetColor( ncLine );
		CG_DrawTopBottom( x-5, y, width+5, rowHeight+1, 1 );
		trap_R_SetColor( NULL );

		y += rowHeight;
	}
		hcolor[3] = 1;

	y = tempy;

	tempx = x;

	CG_FillRect( x-5, y-1, width+5, 18, clrUiBack );
	//CG_FillRect( x-5, y-1, width+5, 18, clrUiBar );
	trap_R_SetColor( colorBlack );
	CG_DrawTopBottom( x-5, y-1, width+5, 18, 1 );
	trap_R_SetColor( NULL );

	if(original) {
		int base = x + 184 + (lives ? 0 : 22);
		int ping = base + (cg_gameType.integer == GT_WOLF_LMS ? 56 : 36) + (lives ? 8 : 0);
		CG_DrawSmallString(x, y, "Name", fade);
		CG_DrawSmallString(x + (compact ? 140 : 146), y, "K/D", fade);
		CG_DrawSmallString(base + (cg_gameType.integer == GT_WOLF_LMS ? -6 : 8), y,
		    cg_gameType.integer == GT_WOLF_LMS ? "Score" : "XP", fade);
		CG_DrawSmallString(ping, y, "Ping", fade);
		if(lives && cg_gameType.integer != GT_WOLF_LMS)
			CG_DrawPicST(ping + 34, y, 16, 16, 0, 0, .5f, 1,
			    team == TEAM_ALLIES ? cgs.media.hudAlliedHelmet : cgs.media.hudAxisHelmet);
	} else if(legacy) {
                CG_NitmodLegacyHeader( x, y, lives, team, fade );
        } else {
	// draw player info headings
	CG_DrawSmallString( tempx, y, CG_TranslateString( "Name" ), fade );
	tempx += INFO_PLAYER_WIDTH;

	CG_DrawSmallString( tempx, y, NITMOD_UsesNitmodHud() ? "K/D" : CG_TranslateString( "Class" ), fade );
	tempx += INFO_CLASS_WIDTH;

	if( cgs.gametype == GT_WOLF_LMS ) {
		CG_DrawSmallString( tempx, y, CG_TranslateString( "Score" ), fade );
		tempx += INFO_SCORE_WIDTH;
	} else {
		CG_DrawSmallString( tempx + 1 * SMALLCHAR_WIDTH, y, CG_TranslateString( "XP" ), fade );
		tempx += INFO_XP_WIDTH;
	}

	CG_DrawSmallString( tempx, y, CG_TranslateString( "Ping" ), fade );
	tempx += INFO_LATENCY_WIDTH;

	if( cgs.gametype != GT_WOLF_LMS ) {
		CG_DrawPicST( tempx + 2, y, INFO_LIVES_WIDTH - 4, 16, 0.f, 0.f, 0.5f, 1.f, team == TEAM_ALLIES ? cgs.media.hudAlliedHelmet : cgs.media.hudAxisHelmet );
		tempx += INFO_LIVES_WIDTH;
	}
	

	}
	y += original ? 18 : SMALLCHAR_HEIGHT;
	// draw player info
	VectorSet( hcolor, 1, 1, 1 );
	hcolor[3] = fade;

	count = 0;
	for( i = 0; i < orderedCount && count < maxrows; i++ ) {
		score_t *score = &cg.scores[order[i]];
		if( team != cgs.clientinfo[ score->client ].team ) {
			continue;
		}

		if(original) {
			CG_NitmodDrawScoreRow(x, y, score, fade, compact, lives);
			y += rowHeight;
		} else if(legacy) {
                        CG_NitmodLegacyRow( x, y, score, fade, compact, lives );
                        y += rowHeight;
                } else if( compact ) {
			WM_DrawClientScore_Small( x, y, score, hcolor, fade );
			y += MINICHAR_HEIGHT;
		} else {
			WM_DrawClientScore( x, y, score, hcolor, fade );
			y += SMALLCHAR_HEIGHT;
		}

		count++;
	}

	// draw spectators
	y += SMALLCHAR_HEIGHT;

	for ( i = 0; i < cg.numScores && i < MAX_CLIENTS; i++ ) {
		if (cg.scores[i].client < 0 || cg.scores[i].client >= MAX_CLIENTS) continue;
		if ( cgs.clientinfo[ cg.scores[i].client ].team != TEAM_SPECTATOR )
			continue;
		if ( team == TEAM_AXIS && ( i % 2 ) )
			continue;
		if ( team == TEAM_ALLIES && ( ( i + 1 ) % 2 ) )
			continue;

		if(original) CG_NitmodDrawScoreRow(x, y, &cg.scores[i], fade, compact, qfalse);
		else if(legacy) CG_NitmodLegacyRow(x, y, &cg.scores[i], fade, compact, qfalse);
		else if (compact) WM_DrawClientScore_Small( x, y, &cg.scores[i], hcolor, fade );
		else WM_DrawClientScore( x, y, &cg.scores[i], hcolor, fade );
		y += rowHeight;
	}

	return y;
}

/* Original gametype 8 uses one full-width FFA board (cgame_nitrox.c), not
 * the two ET team panels. Its score rows already receive K/D through kd0/kd1. */
int CG_NitmodDMScoreboard(int x, int y, float fade, int maxrows, qboolean intermission) {
	vec4_t textColor = { .6f, .6f, .6f, 1.f };
	vec4_t rowColor;
	const char *host = Info_ValueForKey(CG_ConfigString(CS_SERVERINFO), "sv_hostname");
	int i, row = 0;
	if(intermission) {
		int winner = NITMOD_GameState()->dmWinnerClient;
		if(winner >= 0 && winner < MAX_CLIENTS && cgs.clientinfo[winner].infoValid) {
			const char *winnerText = va("%s^7 wins!", cgs.clientinfo[winner].name);
			CG_Text_Paint_Ext(320 - CG_Text_Width_Ext(winnerText, .35f, 0, &cgs.media.limboFont1) * .5f,
				y - 5, .35f, .35f, colorWhite, winnerText, 0, 0, 0, &cgs.media.limboFont1);
		}
	}
	CG_FillRect(x - 5, y - 2, 610, 21, clrUiBack);
	CG_FillRect(x - 5, y - 2, 610, 21, clrUiBar);
	CG_DrawRect_FixedBorder(x - 5, y - 2, 610, 21, 1, colorBlack);
	CG_Text_Paint_Ext(x, y + 13, .25f, .25f, textColor,
		"^1Death Match ^f- ^1Free For All^7", 0, 0, 0, &cgs.media.limboFont1);
	CG_Text_Paint_Ext(615 - CG_DrawStrlen(host) * 8,
		y + 13, .25f, .25f, textColor, host, 0, 0, 0, &cgs.media.limboFont1);
	y += 19;
	CG_FillRect(x - 5, y, 610, 18, clrUiBack);
	CG_FillRect(x - 5, y + 17, 610, 1, colorBlack);
	CG_DrawSmallString(x, y, "Name", fade);
	CG_DrawSmallString(x + 210, y, "K/D", fade);
	CG_DrawSmallString(x + 318, y, "XP", fade);
	CG_DrawSmallString(x + 570, y, "Ping", fade);
	y += 18;
	/* The original row limit sizes the background, not the score iteration. */
	if(maxrows < 0) maxrows = 0;
	if(maxrows > MAX_CLIENTS) maxrows = MAX_CLIENTS;
	for(row = 0; row < maxrows; ++row) {
		int bandY = y + row * 16;
		Vector4Set(rowColor, row & 1 ? 0.f : 80.f / 255.f,
			row & 1 ? 0.f : 80.f / 255.f, row & 1 ? 0.f : 80.f / 255.f, fade * .3f);
		CG_FillRect(x - 5, bandY, 610, 16, rowColor);
		CG_FillRect(x - 5, bandY + 15, 610, 1, colorBlack);
	}
	for(i = 0; i < cg.numScores && i < MAX_CLIENTS && y <= 453; ++i) {
		const score_t *score = &cg.scores[i];
		if(score->client < 0 || score->client >= MAX_CLIENTS) continue;
		CG_NitmodDrawDMScoreRow(x, y, score, fade);
		y += 16;
	}
	return y;
}
// -NERVE - SMF

/*
=================
CG_DrawScoreboard

Draw the normal in-game scoreboard
=================
*/
static qboolean CG_DrawScoreboardContent(void);
qboolean CG_DrawScoreboard(void) {
	nitmodHudAnchor_t previous = CG_NitmodHudAnchor(NITMOD_HUD_CENTER);
	qboolean result = CG_DrawScoreboardContent();
	CG_NitmodHudAnchor(previous);
	return result;
}

static qboolean CG_DrawScoreboardContent(void) {
	int		x = 0, y = 0, x_right;
	float	fade;
	float	*fadeColor;

	x = 20;
	y = 10;

	x_right = 640 - x - (INFO_TOTAL_WIDTH - 5);

	// don't draw anything if the menu or console is up
	if ( cg_paused.integer ) {
		return qfalse;
	}

	// don't draw scoreboard during death while warmup up
	// OSP - also for pesky scoreboards in demos
	if((cg.warmup || (cg.demoPlayback && cg.snap->ps.pm_type != PM_INTERMISSION)) && !cg.showScores) {
		return qfalse;
	}

	// don't draw if in cameramode
	if( cg.cameraMode ) {
		return qtrue;
	}

	if( cg.showScores || cg.predictedPlayerState.pm_type == PM_INTERMISSION ) {
		fade = 1.0;
		fadeColor = colorWhite;
	} else {
		fadeColor = CG_FadeColor( cg.scoreFadeTime, FADE_TIME );
		
		if( !fadeColor ) {
			// next time scoreboard comes up, don't print killer
			*cg.killerName = 0;
			return qfalse;
		}
 		fade = fadeColor[3];
	}

	{
                nitmodScoreboardPlan_t lp = CG_NitmodScoreboardPlan(cgs.gametype,
                        cg.snap->ps.pm_type == PM_INTERMISSION);
                if ( NITMOD_UsesNitmodHud() && cg_legacyScoreboard.integer && !lp.deathmatch ) {
                        x = 10;
                        x_right = 330;
                }
        }
        y = WM_DrawObjectives( x, y, 640 - 2*x + 5, fade );
	{
		nitmodScoreboardPlan_t plan = CG_NitmodScoreboardPlan(cgs.gametype,
			cg.snap->ps.pm_type == PM_INTERMISSION);
		if(NITMOD_UsesNitmodHud() && plan.deathmatch) {
			CG_NitmodDMScoreboard(x, y, fade, plan.axisRows,
				cg.snap->ps.pm_type == PM_INTERMISSION);
			return qtrue;
		}

	if ( cgs.gametype == GT_WOLF_STOPWATCH && ( cg.snap->ps.pm_type == PM_INTERMISSION ) ) {
		y = WM_DrawInfoLine( x, 155, fade );

		WM_TeamScoreboard( x, 90, TEAM_AXIS, fade, plan.axisRows );
		x = x_right;
		WM_TeamScoreboard( x, 90, TEAM_ALLIES, fade, plan.alliedRows );
	} else {
		if(cg.snap->ps.pm_type == PM_INTERMISSION) {
			WM_TeamScoreboard( x, y, TEAM_AXIS, fade, plan.axisRows );
			x = x_right;
			WM_TeamScoreboard( x, y, TEAM_ALLIES, fade, plan.alliedRows );
		} else {
			WM_TeamScoreboard( x, y, TEAM_AXIS, fade, plan.axisRows );
			x = x_right;
			WM_TeamScoreboard( x, y, TEAM_ALLIES, fade, plan.alliedRows );
		}
	}
	}

/*	if(!CG_IsSinglePlayer()) {
		qtime_t ct;

		G_showWindowMessages();
		trap_RealTime(&ct);
		s = va("^3%02d:%02d:%02d - %02d %s %d",
							ct.tm_hour, ct.tm_min, ct.tm_sec,
							ct.tm_mday, aMonths[ct.tm_mon], 1900 + ct.tm_year);
		CG_DrawStringExt(444, 12, s, colorWhite, qfalse, qtrue, 8, 8, 0);
	}
*/
	return qtrue;
}
