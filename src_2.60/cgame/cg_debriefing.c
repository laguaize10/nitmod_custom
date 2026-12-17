#include "cg_local.h"
#include "cg_nitmod_hud.h"
#include "cg_nitmod_config.h"
#include "cg_nitmod_mapvote.h"

static int CG_Debriefing_ClientLimit(void) {
	if(!NITMOD_UsesOriginalProtocol()) return MAX_CLIENTS;
	return cgs.maxclients > 0 && cgs.maxclients <= MAX_CLIENTS ? cgs.maxclients : 0;
}

static int CG_Debriefing_WeaponStatCount(void) {
	return NITMOD_WeaponStatCount();
}

team_t CG_Debriefing_FindWinningTeam( void );
team_t CG_Debriefing_FindOveralWinningTeam( void );
team_t CG_Debriefing_FindWinningTeamForPos( int pos );

int QDECL CG_SortPlayersByXP( const void *a, const void *b );

#define DB_MASTER_FONT &cgs.media.limboFont2

panel_button_text_t debriefTitleFont = {
	0.3f, 0.3f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, ITEM_ALIGN_CENTER,
	DB_MASTER_FONT,
};

panel_button_text_t debriefHeadingFont = {
	0.24f, 0.24f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_text_t debriefListFont = {
	0.20f, 0.22f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_text_t debriefPlayerHeadingSmallerFont = {
	0.2f, 0.2f,
	{ 0.6f, 0.6f, 0.6f, 1.f },
	0, 0,
	DB_MASTER_FONT,
};

#define DB_RANK_X	213 + 4
#define DB_NAME_X	DB_RANK_X	+ 28
/*#define DB_MEDALS_X DB_NAME_X	+ 180
#define DB_TIME_X	DB_MEDALS_X + 64*/
#define DB_TIME_X	DB_NAME_X + 180
#define DB_KILLS_X	DB_TIME_X	+ 48
#define DB_DEATHS_X	DB_KILLS_X	+ 48
#define DB_XP_X		DB_DEATHS_X	+ 56
#define DH_HEADING_Y 60

panel_button_t debriefTitleBack = {
	"white",
	NULL,
	{ 10, 4, 620, 20 },
	{ 1, 41, 51, 43, 204, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefTitleBackBorderLower = {
	NULL,
	NULL,
	{ 10, 24, 620, 200 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefTitleBackLower = {
	"white",
	NULL,
	{ 10, 24, 620, 200 },
	{ 1, 0, 0, 0, 153, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefTitleBackBorder = {
	NULL,
	NULL,
	{ 10, 4, 620, 20 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefTitle = {
	NULL,
	NULL,
	{ 10, 20, 620, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefTitleFont,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_DebriefingTitle_Draw,
	NULL,
};

panel_button_t debriefPlayerHeaderBackBorderLower = {
	NULL,
	NULL,
	{ 10, 260-14, 196, 110 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerHeaderBackLower = {
	"white",
	NULL,
	{ 10, 260-14, 196, 110 },
	{ 1, 0, 0, 0, 153, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerHeaderBack = {
	"white",
	NULL,
	{ 10, 240-14, 196, 20 },
	{ 1, 41, 51, 43, 204, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerHeaderBackBorder = {
	NULL,
	NULL,
	{ 10, 240-14, 196, 20 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};





panel_button_t debriefPlayerSkillsBackBorderLower = {
	NULL,
	NULL,
	{ 210, 260-14, 80, 110 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerSkillsBackLower = {
	"white",
	NULL,
	{ 210, 260-14, 80, 110 },
	{ 1, 0, 0, 0, 153, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerSkillsBack = {
	"white",
	NULL,
	{ 210, 240-14, 80, 20 },
	{ 1, 41, 51, 43, 204, 0, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t debriefPlayerSkillsBackBorder = {
	NULL,
	NULL,
	{ 210, 240-14, 80, 20 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,		/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};





panel_button_t debriefPlayerWeaponStatsHeader = {
	NULL,
	"Weapon Stats",
	{ 18, 248, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsNameHeader = {
	NULL,
	"Name",
	{ 18, 262, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsShotsHeader = {
	NULL,
	"Shots",
	{ 78, 262, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsHitsHeader = {
	NULL,
	"Hits",
	{ 118, 262, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsKillsHeader = {
	NULL,
	"Kills",
	{ 148, 262, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsList = {
	NULL,
	NULL,
	{ 18, 262, 164, 80 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerHeadingSmallerFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_DebriefingPlayerWeaponStats_Draw,
	NULL,
};

panel_button_t debriefPlayerWeaponStatsListScroll = {
	NULL,
	NULL,
	{ 18 + 164, 262, 16, 80 },
	{ 1, 0, 0, 0, 0, 0, 0, 0 },
	NULL,		/* font		*/
	CG_Debriefing_Scrollbar_KeyDown,	/* keyDown	*/
	CG_Debriefing_Scrollbar_KeyUp,		/* keyUp	*/
	CG_Debriefing_Scrollbar_Draw,
	NULL,
};




panel_button_t debriefTitleWindow = {
	NULL,
	NULL,
	{ 10, 4, 620, 22 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debreifing2_MissionTitle_Draw,
	NULL,	
};

panel_button_t debriefMissionTitleWindow = {
	NULL,
	NULL,
	{ 10, 30, 193, 240 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,	
};

panel_button_t debriefMissionImage = {
	NULL,
	NULL,
	{ 16, 46, 181, 161 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debreifing2_Mission_Draw,
	NULL,	
};

panel_button_t debriefMissionMaps = {
	NULL,
	NULL,
	{ 12, 210, 189, 60 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	CG_Debriefing2_Maps_KeyDown,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debreifing2_Maps_Draw,
	NULL,	
};

panel_button_t debriefMissionAwardsWindow = {
	NULL,
	"ROLL OF HONOR",
	{ 213, 30, 417, 240 },
	{ ITEM_ALIGN_CENTER, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,	
};

panel_button_t debriefMissionAwardsList = {
	NULL,
	NULL,
	{ 215, 44, 413, 220 },
	{ ITEM_ALIGN_CENTER, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debreifing2_Awards_Draw,
	NULL,	
};

panel_button_t debriefMissionStatsWindow = {
	NULL,
	"MISSION STATS",
	{ 10, 280-6, 620, 70+12 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,	
};

panel_button_t debriefMissionStatsHeaders = {
	NULL,
	NULL,
	{ 16, 298, 608, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debriefing2TeamSkillHeaders_Draw,
	NULL,	
};

panel_button_t debriefMissionStatsWinner = {
	NULL,
	NULL,
	{ 16, 314, 608, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debriefing2TeamSkillXP_Draw,
	NULL,	
};

panel_button_t debriefMissionStatsLoser = {
	NULL,
	NULL,
	{ 16, 330, 608, 16 },
	{ 1, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_Debriefing2TeamSkillXP_Draw,
	NULL,	
};




panel_button_t debriefPlayerListWindow = {
	NULL,
	"PLAYERS",
	{ 213, 30, 417, 326 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,	
};

panel_button_text_t debriefPlayerListFont = {
	0.2f, 0.2f,
	{ 0.6f, 0.6f, 0.6f, 1.f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_t debriefHeadingRank = {
	NULL,
	"Rank",
	{ DB_RANK_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefHeadingName = {
	NULL,
	"Name",
	{ DB_NAME_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

#if 0
panel_button_t debriefHeadingMedals = {
	NULL,
	"Medals",
	{ DB_MEDALS_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};
#endif // 0

panel_button_t debriefHeadingTime = {
	NULL,
	"Time",
	{ DB_TIME_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefHeadingXP = {
	NULL,
	"XP",
	{ DB_XP_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_DebriefingXPHeader_Draw,
	NULL,
};

panel_button_t debriefHeadingKills = {
	NULL,
	"Kills",
	{ DB_KILLS_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefHeadingDeaths = {
	NULL,
	"Deaths",
	{ DB_DEATHS_X, DH_HEADING_Y, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t debriefPlayerList = {
	NULL,
	NULL,
	{ DB_RANK_X, DH_HEADING_Y, 640 - 10 - 8 - 16 - DB_RANK_X - 16, 292 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerListFont,				/* font		*/
	CG_DebriefingPlayerList_KeyDown,	/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_DebriefingPlayerList_Draw,
	NULL,
};

panel_button_t debriefPlayerListScroll = {
	NULL,
	NULL,
	{ 640 - 10 - 8 - 16, DH_HEADING_Y, 16, 292 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,		/* font		*/
	CG_Debriefing_Scrollbar_KeyDown,	/* keyDown	*/
	CG_Debriefing_Scrollbar_KeyUp,		/* keyUp	*/
	CG_Debriefing_Scrollbar_Draw,
	NULL,
};




panel_button_text_t debriefPlayerInfoFont = {
	0.2f, 0.2f,
	{ 0.6f, 0.6f, 0.6f, 1.f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_t debriefPlayerInfoWindow = {
	NULL,
	"PLAYER STATS",
	{ 10, 30, 193, 326 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,	
};

panel_button_t debriefPlayerInfoName = {
	NULL,
	NULL,
	{ 14, 56, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_Debriefing_PlayerName_Draw,
	NULL,
};

panel_button_t debriefPlayerInfoRank = {
	NULL,
	NULL,
	{ 74, 70, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_Debriefing_PlayerRank_Draw,
	NULL,
};

panel_button_t debriefPlayerInfoMedals = {
	NULL,
	NULL,
	{ 74, 84, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_Debriefing_PlayerMedals_Draw,
	NULL,
};

panel_button_t debriefPlayerInfoTime = {
	NULL,
	NULL,
	{ 74, 98, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_Debriefing_PlayerTime_Draw,
	NULL,
};

panel_button_t debriefPlayerInfoXP = {
	NULL,
	NULL,
	{ 74, 112, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_Debriefing_PlayerXP_Draw,
	NULL,
};

panel_button_t debriefPlayerInfoACC = {
	NULL,
	NULL,
	{ 74, 126, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefPlayerInfoFont,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/
	CG_Debriefing_PlayerACC_Draw,
	NULL,
};

#define PLAYERHEADER_SKILLS( number )			\
	panel_button_t debriefPlayerInfoSkills##number = {		\
	NULL,										\
	NULL,										\
	{ 18 + (100 * (number%2)), 140 + (number/2 * 24), 12, 12 },		\
	{ number, 0, 0, 0, 0, 0, 0, 0 },			\
	&debriefPlayerInfoFont,	/* font		*/		\
	NULL,	/* keyDown	*/						\
	NULL,	/* keyUp	*/						\
	CG_Debriefing_PlayerSkills_Draw,			\
	NULL,										\
}

PLAYERHEADER_SKILLS( 0 );
PLAYERHEADER_SKILLS( 1 );
PLAYERHEADER_SKILLS( 2 );
PLAYERHEADER_SKILLS( 3 );
PLAYERHEADER_SKILLS( 4 );
PLAYERHEADER_SKILLS( 5 );
PLAYERHEADER_SKILLS( 6 );

/* Presentation adapted to the ET panel footprint. Wire order remains
 * HEAD, ARMS, BODY, LEGS; original labels display torso before arms. */
static void CG_Debriefing_PlayerHitReg_Draw( panel_button_t *button ) {
	static const int layers[5] = { HR_HEAD, HR_ARMS, HR_ARMS, HR_BODY, HR_LEGS };
	static const int rows[4] = { HR_HEAD, HR_BODY, HR_ARMS, HR_LEGS };
	static const char *labels[4] = { "Head", "Torso", "Arms", "Legs" };
	vec4_t background = { 0.08f, 0.08f, 0.08f, 1.f };
	vec4_t base = { 0.6f, 0.6f, 0.6f, 0.5f };
	vec4_t tint = { 1.f, 0.f, 0.f, 0.f };
	int i, region;
	if( cgs.dbShowHitRegions ) {
		CG_FillRect( 14, 234, 185, 112, background );
		CG_Text_Paint_Ext( 18, 248, 0.2f, 0.2f, colorWhite, "Hit Regions", 0, 0, 0, button->font->font );
		if( cgs.dbHitRegionsRecieved ) {
			trap_R_SetColor( base );
			CG_DrawPic( 18, 270, 50, 50, cgs.media.nitmodHitRegionShaders[0] );
			for( i = 0; i < 5; i++ ) {
				tint[3] = cgs.dbHitRegionPercent[layers[i]] / 100.f;
				trap_R_SetColor( tint );
				CG_DrawPic( 18, 270, 50, 50, cgs.media.nitmodHitRegionShaders[i + 1] );
			}
			trap_R_SetColor( NULL );
			for( i = 0; i < 4; i++ ) {
				region = rows[i];
				CG_Text_Paint_Ext( 70, 278 + i * 13, 0.16f, 0.16f, colorWhite,
					va( "%s: %.1f%% (%i)", labels[i], cgs.dbHitRegionPercent[region],
						cgs.dbHitRegionHits[region] ), 0, 0, 0, button->font->font );
			}
		} else {
			CG_Text_Paint_Ext( 18, 280, 0.16f, 0.16f, colorWhite,
				"No hit-region data", 0, 0, 0, button->font->font );
		}
	}
	CG_Text_Paint_Ext( button->rect.x, 248, 0.16f, 0.16f, colorWhite,
		cgs.dbShowHitRegions ? "Weapons" : "Regions", 0, 0, 0, button->font->font );
}

static qboolean CG_Debriefing_HitReg_KeyDown( panel_button_t *button, int key ) {
	if( key != K_MOUSE1 ) return qfalse;
	cgs.dbShowHitRegions = !cgs.dbShowHitRegions;
	return qtrue;
}

static panel_button_t debriefHitRegionToggle = {
	NULL, NULL, { 155, 235, 44, 15 }, { 0 }, &debriefPlayerInfoFont,
	CG_Debriefing_HitReg_KeyDown, NULL, CG_Debriefing_PlayerHitReg_Draw, NULL
};

panel_button_t* debriefPanelButtons[] = {
	&debriefTitleWindow,

	&debriefPlayerListWindow, &debriefPlayerList, &debriefPlayerListScroll,

	&debriefHeadingRank, &debriefHeadingName, 
#if 0
	&debriefHeadingMedals,
#endif // 0
	&debriefHeadingTime, &debriefHeadingXP, &debriefHeadingKills, &debriefHeadingDeaths,

	&debriefPlayerInfoWindow, &debriefPlayerInfoName, &debriefPlayerInfoRank, &debriefPlayerInfoMedals, &debriefPlayerInfoTime, &debriefPlayerInfoXP, &debriefPlayerInfoACC,

	&debriefPlayerInfoSkills0,
	&debriefPlayerInfoSkills1,
	&debriefPlayerInfoSkills2,
	&debriefPlayerInfoSkills3,
	&debriefPlayerInfoSkills4,
	&debriefPlayerInfoSkills5,
	&debriefPlayerInfoSkills6,

	&debriefPlayerWeaponStatsHeader, &debriefPlayerWeaponStatsNameHeader, &debriefPlayerWeaponStatsShotsHeader, &debriefPlayerWeaponStatsHitsHeader, &debriefPlayerWeaponStatsKillsHeader,
	&debriefPlayerWeaponStatsList, &debriefPlayerWeaponStatsListScroll,
	&debriefHitRegionToggle,

	NULL
};


panel_button_t teamDebriefOutcome = {
	"white",
	NULL,
	{ 14, 26, 432, 224 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	CG_TeamDebriefingOutcome_Draw,
	NULL,
};




panel_button_t teamDebriefMapListBackBorderLower = {
	NULL,
	NULL,
	{ 460, 22, 170, 232 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapListBackLower = {
	"white",
	NULL,
	{ 460, 22, 170, 232 },
	{ 1, 0, 0, 0, 153, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapListBackBorder = {
	NULL,
	NULL,
	{ 460, 4, 170, 20 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapListBack = {
	"white",
	NULL,
	{ 460, 4, 170, 20 },
	{ 1, 41, 51, 43, 204, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapList = {
	NULL,
	NULL,
	{ 470, 196, 130, 50 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&debriefListFont,					/* font		*/
	CG_TeamDebriefingMapList_KeyDown,	/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_TeamDebriefingMapList_Draw,
	NULL,
};

panel_button_t teamDebriefMapListScroll = {
	NULL,
	NULL,
	{ 604, 198, 16, 50 },
	{ 2, 0, 0, 0, 0, 0, 0, 0 },
	NULL,					/* font		*/
	CG_Debriefing_Scrollbar_KeyDown,	/* keyDown	*/
	CG_Debriefing_Scrollbar_KeyUp,		/* keyUp	*/
	CG_Debriefing_Scrollbar_Draw,
	NULL,
};

panel_button_t teamDebriefMapShot = {
	NULL,
	NULL,
	{ 464, 28, 170-8, 170-8 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	CG_TeamDebriefingMapShot_Draw,
	NULL,
};

panel_button_text_t teamDebriefBigTitle = {
	0.32f, 0.32f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_text_t teamDebriefTitleSmall = {
	0.24f, 0.24f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, ITEM_ALIGN_CENTER,
	DB_MASTER_FONT,
};

panel_button_text_t teamDebriefTitle = {
	0.28f, 0.28f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, 0,
	DB_MASTER_FONT,
};

panel_button_t teamDebriefMapWinnerText = {
	NULL,
	NULL,
	{ 10, 273, 620, 20 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&teamDebriefBigTitle,			/* font		*/
	NULL,								/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_TeamDebriefingMapWinner_Draw,
	NULL,
};



panel_button_t teamDebriefMapWinnerBackBorderLower = {
	NULL,
	NULL,
	{ 10, 277, 620, 77 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapWinnerBackLower = {
	"white",
	NULL,
	{ 10, 277, 620, 77 },
	{ 1, 0, 0, 0, 153, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapWinnerTextBackBorder = {
	NULL,
	NULL,
	{ 10, 258, 620, 20 },
	{ 1, 127, 127, 127, 255, 1, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefMapWinnerTextBack = {
	"white",
	NULL,
	{ 10, 258, 620, 20 },
	{ 1, 41, 51, 43, 204, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t teamDebriefAxisXPText = {
	NULL,
	"Axis",
	{ 24, 320, 470, 200 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&teamDebriefBigTitle,			/* font		*/
	NULL,							/* keyDown	*/
	NULL,							/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t teamDebriefAlliesXPText = {
	NULL,
	"Allies",
	{ 24, 340, 470, 200 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&teamDebriefBigTitle,			/* font		*/
	NULL,							/* keyDown	*/
	NULL,							/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

#define TDB_SKILL_TITLES_XP( number, title, x )				\
panel_button_t teamDebriefSkillXPText_##number = {			\
	NULL,													\
	title,													\
	{ 100 + (number * 65 ), 304 - (x * 12), 20, 200 },		\
	{ 0, 0, 0, 0, 0, 0, 0, 0 },								\
	&teamDebriefTitleSmall,		/* font		*/				\
	NULL,					/* keyDown	*/					\
	NULL,					/* keyUp	*/					\
	BG_PanelButtonsRender_Text,								\
	NULL,													\
}

TDB_SKILL_TITLES_XP( 0, "Battle Sense", 0 );
TDB_SKILL_TITLES_XP( 1, "Engineer",		1 );
TDB_SKILL_TITLES_XP( 2, "Medic",		0 );
TDB_SKILL_TITLES_XP( 3, "Field Ops",	1 );
TDB_SKILL_TITLES_XP( 4, "Light Weapons",0 );
TDB_SKILL_TITLES_XP( 5, "Soldier",		1 );
TDB_SKILL_TITLES_XP( 6, "Covert Ops",	0 );
TDB_SKILL_TITLES_XP( 7, "Total",		1 );

#define TDB_SKILL_AXIS_XP( number )							\
panel_button_t teamDebriefSkillXPText0_##number = {			\
	NULL,													\
	NULL,													\
	{ 110 + (number * 65 ), 320, 470, 200 },				\
	{ 0, number, 0, 0, 0, 0, 0, 0 },						\
	&teamDebriefTitle,		/* font		*/					\
	NULL,					/* keyDown	*/					\
	NULL,					/* keyUp	*/					\
	CG_TeamDebriefingTeamSkillXP_Draw,						\
	NULL,													\
}

#define TDB_SKILL_ALLIES_XP( number )						\
panel_button_t teamDebriefSkillXPText1_##number = {			\
	NULL,													\
	NULL,													\
	{ 110 + (number * 65 ), 340, 470, 200 },				\
	{ 1, number, 0, 0, 0, 0, 0, 0 },						\
	&teamDebriefTitle,		/* font		*/					\
	NULL,					/* keyDown	*/					\
	NULL,					/* keyUp	*/					\
	CG_TeamDebriefingTeamSkillXP_Draw,						\
	NULL,													\
}

TDB_SKILL_AXIS_XP( 0 );
TDB_SKILL_AXIS_XP( 1 );
TDB_SKILL_AXIS_XP( 2 );
TDB_SKILL_AXIS_XP( 3 );
TDB_SKILL_AXIS_XP( 4 );
TDB_SKILL_AXIS_XP( 5 );
TDB_SKILL_AXIS_XP( 6 );
TDB_SKILL_AXIS_XP( 7 );

TDB_SKILL_ALLIES_XP( 0 );
TDB_SKILL_ALLIES_XP( 1 );
TDB_SKILL_ALLIES_XP( 2 );
TDB_SKILL_ALLIES_XP( 3 );
TDB_SKILL_ALLIES_XP( 4 );
TDB_SKILL_ALLIES_XP( 5 );
TDB_SKILL_ALLIES_XP( 6 );
TDB_SKILL_ALLIES_XP( 7 );

panel_button_t* teamDebriefPanelButtons[] = {
	&debriefTitleWindow, &debriefMissionTitleWindow, &debriefMissionAwardsWindow, &debriefMissionImage, &debriefMissionMaps, &debriefMissionAwardsList,

	&debriefMissionStatsWindow, &debriefMissionStatsWinner, &debriefMissionStatsLoser, &debriefMissionStatsHeaders,

	NULL
};









panel_button_text_t chatPanelButtonFont = {
	0.20f, 0.20f,
	{ 1.f, 1.f, 1.f, 0.8f },
	0, ITEM_ALIGN_CENTER,
	DB_MASTER_FONT,
};

panel_button_text_t chatPanelButtonFontRed = {
	0.20f, 0.20f,
	{ 1.f, 0.f, 0.f, 0.8f },
	0, ITEM_ALIGN_CENTER,
	DB_MASTER_FONT,
};


panel_button_t chatPanelWindow = {
	NULL,
	"CHAT",
	{ 10, 480-120, 620, 110 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,			/* font		*/
	NULL,			/* keyDown	*/
	NULL,			/* keyUp	*/
	CG_PanelButtonsRender_Window,
	NULL,
};

panel_button_t chatPanelText = {
	NULL,
	NULL,
	{ 18, 480-34, 640 - 36, TEAMCHAT_HEIGHT },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,					/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_Debriefing_ChatBox_Draw,
	NULL,
};

panel_button_t chatPanelNextButton = {
	NULL,
	"MORE",
	{ 640-10-60-4, 480-30, 60, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,								/* font		*/
	CG_Debriefing_NextButton_KeyDown,	/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_Debriefing_NextButton_Draw,
	NULL,
};

panel_button_t chatPanelHTMLButton = {
	NULL,
	"^1REPORT",
	{ 640-10-60-4-60-4, 480-30, 60, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,		/* font	*/
	NULL,		/* keyDown	*/
	NULL,		/* keyUp	*/
	CG_Debriefing_HTMLButton_Draw,
	NULL,
};

panel_button_t chatPanelQCButton = {
	NULL,
	"QUICK CHAT",
	{ 640-10-60-4-60-4-80-4, 480-30, 80, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,								/* font		*/
	CG_Debriefing_QCButton_KeyDown,		/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_PanelButtonsRender_Button,
	NULL,
};

panel_button_t chatPanelReadyButton = {
	NULL,
	"READY",
	{ 640-10-60-4-60-4-80-4-60-4, 480-30, 60, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,		/* font		*/
	CG_Debriefing_ReadyButton_KeyDown,		/* keyDown	*/
	NULL,		/* keyUp	*/
	CG_Debriefing_ReadyButton_Draw,
	NULL,
};

panel_button_t chatTypeButton = {
	NULL,
	NULL,
	{ 10+4, 480-30, 80, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,		/* font		*/
	CG_Debriefing_ChatButton_KeyDown,		/* keyDown	*/
	NULL,		/* keyUp	*/
	CG_Debriefing_ChatButton_Draw,
	NULL,
};

panel_button_t charPanelEditSurround = {
	NULL,
	NULL,
	{ 10+4+80+4, 480-30, 252, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,				/* font		*/
	NULL,				/* keyDown	*/
	NULL,				/* keyUp	*/
	CG_PanelButtonsRender_Button,
	NULL,
};

panel_button_t charPanelEdit = {
	NULL,
	"chattext",
	{ 10+4+80+4+8, 480-34, 236, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&chatPanelButtonFont,				/* font		*/
	NULL, /*BG_PanelButton_EditClick,*/			/* keyDown	*/
	NULL,								/* keyUp	*/
	CG_Debriefing_ChatEdit_Draw,
	CG_Debriefing_ChatEditFinish,
};

void CG_Debriefing_ChatEdit_Draw( panel_button_t* button ) {
//	qboolean useCvar = button->data[0] ? qfalse : qtrue;
	int offset = -1;
	char buffer[256 + 1];
	const char* cs;

	trap_Cvar_VariableStringBuffer( button->text, buffer, sizeof(buffer) );

	if( (cg.time / 1000) % 2 ) {
		if( trap_Key_GetOverstrikeMode() ) {
			Q_strcat( buffer, sizeof(buffer), "^7|" );
		} else {
			Q_strcat( buffer, sizeof(buffer), "^7_" );
		}
	} else {
		Q_strcat( buffer, sizeof(buffer), " " );
	}

	do {
		offset++;
		if( buffer[offset] == '\0' ) {
			break;
		}
	} while( CG_Text_Width_Ext( buffer + offset, button->font->scalex, 0, button->font->font ) > button->rect.w );

	switch( cgs.dbChatMode ) {
		case 0:
			cs = va( "^7%s", buffer + offset );
			break;
		case 1:
			cs = va( "^5%s", buffer + offset );
			break;
		case 2:
			cs = va( "^3%s", buffer + offset );
			break;
		default:
			cs = "";
			break;
	}
	

	CG_Text_Paint_Ext( button->rect.x, button->rect.y + button->rect.h, button->font->scalex, button->font->scaley, button->font->colour, cs, 0, 0, button->font->style, button->font->font );
}

void CG_Debriefing_ChatBox_Draw( panel_button_t* button ) {
	int w, h;
	int i, len;
	vec4_t		hcolor;
	float	lineHeight = 9.f;

	int chatWidth = button->rect.w; 
	int chatHeight = button->rect.h;

	if( cgs.teamLastChatPos != cgs.teamChatPos ) {
		h = (cgs.teamChatPos - cgs.teamLastChatPos) * TINYCHAR_HEIGHT;

		w = 0;

		for( i = cgs.teamLastChatPos; i < cgs.teamChatPos; i++ ) {
			len = CG_Text_Width_Ext( cgs.teamChatMsgs[i % chatHeight], 0.2f, 0, &cgs.media.limboFont2 );
			if( len > w ) {
				w = len;
			}
		}
		w *= TINYCHAR_WIDTH;
		w += TINYCHAR_WIDTH * 2;

		for( i = cgs.teamChatPos - 1; i >= cgs.teamLastChatPos; i-- ) {
			if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_AXIS ) {
				hcolor[0] = 1;
				hcolor[1] = 0;
				hcolor[2] = 0;
			} else if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_ALLIES ) {
				hcolor[0] = 0;
				hcolor[1] = 0;
				hcolor[2] = 1;
			} else {
				hcolor[0] = 0;
				hcolor[1] = 1;
				hcolor[2] = 0;
			}

			hcolor[3] = 0.33f;

			trap_R_SetColor( hcolor );
			CG_DrawPic( button->rect.x, button->rect.y - (cgs.teamChatPos - i)*lineHeight, chatWidth, lineHeight, cgs.media.teamStatusBar );

			trap_R_SetColor( NULL );

			if( cgs.teamChatMsgTeams[i % chatHeight] == TEAM_AXIS ) {
				CG_DrawPic( button->rect.x, button->rect.y - (cgs.teamChatPos - i - 1)*lineHeight - 8, 12, 10, cgs.media.axisFlag );
			} else if( cgs.teamChatMsgTeams[i % chatHeight] == TEAM_ALLIES ) {
				CG_DrawPic( button->rect.x, button->rect.y - (cgs.teamChatPos - i - 1)*lineHeight - 8, 12, 10, cgs.media.alliedFlag );					
			}

			CG_Text_Paint_Ext( button->rect.x + 12, button->rect.y - (cgs.teamChatPos - i - 1)*lineHeight, 0.2f, 0.2f, colorWhite, cgs.teamChatMsgs[i % chatHeight], 0, 0, 0, &cgs.media.limboFont2 );
		}
	}
}


panel_button_t* chatPanelButtons[] = {
	&chatPanelWindow, &chatPanelText,

	&chatPanelNextButton, &chatPanelQCButton, &chatTypeButton, &chatPanelReadyButton,

	&charPanelEditSurround, &charPanelEdit,

	NULL
};

void CG_ChatPanel_Setup( void ) {
	BG_PanelButtonsSetup( chatPanelButtons );
	BG_PanelButtonsSetup( teamDebriefPanelButtons );
	BG_PanelButtonsSetup( debriefPanelButtons );
}

void CG_Debriefing_Startup( void ) {
	const char *s, *buf;

	cgs.dbShowing = qtrue;
	cgs.dbAccuraciesRecieved = qfalse;
	cgs.dbWeaponStatsRecieved = qfalse;
	cgs.dbPlayerKillsDeathsRecieved = qfalse;
	cgs.dbHitRegionsRecieved = qfalse;
	cgs.dbShowHitRegions = qfalse;

	cgs.dbLastRequestTime = 0;
	cgs.dbSelectedClient = cg.clientNum;

	cgs.dbAwardsParsed = qfalse;
	CG_NitmodMapVoteReset();

	s = CG_ConfigString( CS_MULTI_MAPWINNER );
	buf = Info_ValueForKey( s, "winner" );

	trap_Cvar_Set( "chattext", "" );

	if ( atoi( buf ) == -1 ) {
	} else if ( atoi( buf ) ) {
		trap_S_StartLocalSound( trap_S_RegisterSound( "sound/music/allies_win.wav", qtrue ), CHAN_LOCAL_SOUND );
	} else {
		trap_S_StartLocalSound( trap_S_RegisterSound( "sound/music/axis_win.wav", qtrue ), CHAN_LOCAL_SOUND );
	}

	/* Original Nitmod opens map voting only when that protocol page is
	 * enabled.  Every other intermission starts on the scoreboard. */
	cgs.dbMode = CG_NitmodMapVoteEnabled() ? 0 : 1;
}

void CG_Debriefing_Shutdown( void ) {
	cgs.dbShowing = qfalse;
}

void CG_Debriefing_InfoRequests( void ) {
	if( cgs.dbLastRequestTime && cg.time >= cgs.dbLastRequestTime &&
		(double)cg.time - cgs.dbLastRequestTime < 1000 ) {
		return;
	}
	cgs.dbLastRequestTime = cg.time;
	if(CG_NitmodMapVoteEnabled() && !cgs.nitmodMapVoteListReceived) {
		CG_NitmodMapVoteRequest();
		return;
	}

	if( !cgs.dbPlayerKillsDeathsRecieved ) {
		trap_SendClientCommand( "impkd" );
		return;
	}

	if( !cgs.dbAccuraciesRecieved ) {
		trap_SendClientCommand( "imwa" );
		return;
	}

	if( !cgs.dbWeaponStatsRecieved ) {
		if(cgs.dbSelectedClient < 0 || cgs.dbSelectedClient >= MAX_CLIENTS) return;
		trap_SendClientCommand( va( "imws %i", cgs.dbSelectedClient ) );
		/* Original servers omit imhr when the player has no region hits.
		 * Request alongside imws, never make scores depend on its reply. */
		if( !cgs.dbHitRegionsRecieved && NITMOD_UsesOriginalProtocol() ) {
			trap_SendClientCommand( va( "imhr %i", cgs.dbSelectedClient ) );
		}
		return;
	}

	// if nothing else is pending, ask for scores
	if( !cgs.dbLastScoreRequest || cg.time < cgs.dbLastScoreRequest ||
		(double)cg.time - cgs.dbLastScoreRequest > 1000 ) {
		cgs.dbLastScoreRequest = cg.time;
		trap_SendClientCommand( "score" );
	}
}

static qboolean CG_Debriefing_DrawContent(void);
qboolean CG_Debriefing_Draw(void) {
	nitmodHudAnchor_t previous = CG_NitmodHudAnchor(NITMOD_HUD_CENTER);
	qboolean result;
	/* Debriefing owns logical panel coordinates, unlike the limbo's full-width
	 * cursor. Draw, hover tests and click tests must share that same position. */
	cgDC.cursorx = cgs.cursorX;
	cgDC.cursory = cgs.cursorY;
	result = CG_Debriefing_DrawContent();
	CG_NitmodHudAnchor(previous);
	return result;
}

static qboolean CG_Debriefing_DrawContent(void) {
	int i;

	if( !cgs.dbShowing ) {
		CG_Debriefing_Startup();
	}

	CG_Debriefing_InfoRequests();

//	CG_FillRect( 0, 0, 640, 480, colorBlack );

	if( trap_Key_GetCatcher() & KEYCATCH_UI ) {
		return qtrue;
	}

	if( !trap_Key_GetCatcher() ) {
		trap_Key_SetCatcher( KEYCATCH_CGAME );
	}
	if(cgs.dbMode == 0 && CG_NitmodMapVoteEnabled())
		CG_NitmodMapVoteRequestTally();

	switch( cgs.dbMode ) {
		case 2:
			BG_PanelButtonsRender( teamDebriefPanelButtons );
			BG_PanelButtonsRender( chatPanelButtons );

			CG_DrawPic( cgDC.cursorx, cgDC.cursory, 32, 32, cgs.media.cursorIcon );

			break;
		case 0:
			if( CG_NitmodMapVoteEnabled() ) {
				CG_NitmodMapVoteDraw();
			} else {
				CG_DrawScoreboard();
			}

			BG_PanelButtonsRender( chatPanelButtons );

			CG_DrawPic( cgDC.cursorx, cgDC.cursory, 32, 32, cgs.media.cursorIcon );
			break;
		case 1:
			CG_DrawScoreboard();
			BG_PanelButtonsRender( chatPanelButtons );
			CG_DrawPic( cgDC.cursorx, cgDC.cursory, 32, 32, cgs.media.cursorIcon );
			break;
		case 3:
			for( i = 0 ; i < MAX_CLIENTS; i++ ) {
				cgs.dbSortedClients[i] = i;
			}

			qsort( cgs.dbSortedClients, CG_Debriefing_ClientLimit(), sizeof(int), CG_SortPlayersByXP );

			BG_PanelButtonsRender( debriefPanelButtons );

			BG_PanelButtonsRender( chatPanelButtons );

			CG_DrawPic( cgDC.cursorx, cgDC.cursory, 32, 32, cgs.media.cursorIcon );
			break;
	}

	return qtrue;
}

qboolean CG_DebriefingPlayerList_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		int limit = CG_Debriefing_ClientLimit();
		double row = ((double)cgs.cursorY - DH_HEADING_Y) / 12;
		int pos;
		if(limit < 1 || limit > MAX_CLIENTS || row < 0 || row >= 24 ||
			cgs.dbPlayerListOffset < 0 || cgs.dbPlayerListOffset >= limit) return qfalse;
		pos = (int)row + cgs.dbPlayerListOffset;
		if( pos < 0 || pos >= limit ) {
			return qfalse;
		}

		pos = cgs.dbSortedClients[pos];

		if( pos < 0 || pos >= limit || !cgs.clientinfo[pos].infoValid ) {
			return qfalse;
		}


		CG_Debrieing_SetSelectedClient( pos );

		return qtrue;
	}

	return qfalse;
}

int CG_Debriefing_GetNextWeaponStat( int pos ) {
	int i;
	if(pos < -1 || pos >= CG_Debriefing_WeaponStatCount() - 1) return -1;

	for( i = pos+1; i < CG_Debriefing_WeaponStatCount(); i++ ) {
		if( cgs.dbWeaponStats[i].numShots ) {
			return i;
		}
	}

	return -1;
}

void CG_DebriefingPlayerWeaponStats_Draw( panel_button_t* button ) {
	int i;
	float y;
	int pos = 0;
	if(!button || !button->font || cgs.dbWeaponListOffset < 0 ||
		cgs.dbWeaponListOffset >= CG_Debriefing_WeaponStatCount()) return;
	y = button->rect.y + 12;
//	float x;

	if( !cgs.dbWeaponStatsRecieved ) {
		return;
	}
	
	pos = CG_Debriefing_GetNextWeaponStat( -1 );
	for( i = cgs.dbWeaponListOffset; i > 0 && pos != -1; i-- ) {
		pos = CG_Debriefing_GetNextWeaponStat( pos );
	}

	for( i = 0; i < 7 && pos != -1; i++, pos = CG_Debriefing_GetNextWeaponStat( pos ) ) {		
		CG_Text_Paint_Ext( 18, y, button->font->scalex, button->font->scaley, button->font->colour,
			NITMOD_WeaponStatName(pos), 0, 0, 0, button->font->font );

		CG_Text_Paint_Ext( 78, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", cgs.dbWeaponStats[pos].numShots ), 0, 0, 0, button->font->font );

		CG_Text_Paint_Ext( 118, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", cgs.dbWeaponStats[pos].numHits ), 0, 0, 0, button->font->font );

		CG_Text_Paint_Ext( 148, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", cgs.dbWeaponStats[pos].numKills ), 0, 0, 0, button->font->font );

		y += 12;
	}
}


const char* CG_Debriefing_TimeToString( float msec ) {
	int mins, seconds, tens;

	seconds = msec / 1000;
	mins = seconds / 60;
	seconds -= mins * 60;
	tens = seconds / 10;
	seconds -= tens * 10;

	return va( "%i:%i%i", mins, tens, seconds );
}

void CG_DebriefingTitle_Draw( panel_button_t* button ) {
	const char *s, *buf;
	float x, w;

	if( cg_gameType.integer == GT_WOLF_STOPWATCH ) {
		int defender, winner;

		s = CG_ConfigString( CS_MULTI_INFO );
		defender = atoi( Info_ValueForKey( s, "defender" ) );

		s = CG_ConfigString( CS_MULTI_MAPWINNER );
		winner = atoi( Info_ValueForKey( s, "winner" ) );

		if( cgs.currentRound ) {
			// first round
			s = va( CG_TranslateString( "Clock is now set to %s!" ), CG_Debriefing_TimeToString( cgs.nextTimeLimit * 60.f * 1000.f ) );
		} else {
			// second round
			if( !defender ) {
				if( winner != defender ) {
					s = "ALLIES SUCCESSFULLY BEAT THE CLOCK!";
				} else {
					s = "ALLIES COULDN'T BEAT THE CLOCK!";
				}
			} else {
				if ( winner != defender ) {
					s = "AXIS SUCCESSFULLY BEAT THE CLOCK!";
				} else {
					s = "AXIS COULDN'T BEAT THE CLOCK!";
				}
			}
		}
	} else {

		s = CG_ConfigString( CS_MULTI_MAPWINNER );
		buf = Info_ValueForKey( s, "winner" );

		if ( atoi( buf ) == -1 ) {
			// neutral
			s = "It's a TIE!";
		} else if ( atoi( buf ) ) {
			// allies
			s = "Allies Win!";
		} else {
			// axis
			s = "Axis Win!";
		}
	}

	w = CG_Text_Width_Ext( s, button->font->scalex, 0, button->font->font );
	x = button->rect.x + 4; // + ((button->rect.w - w) * 0.5f);

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, s, 0, 0, 0, button->font->font );

	s = va( "%i seconds to next map", max( 60 - (cg.time - cgs.intermissionStartTime) / 1000, 0 ) );
	w = CG_Text_Width_Ext( s, button->font->scalex, 0, button->font->font );
	x = button->rect.x + button->rect.w - w - 4;

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, s, 0, 0, 0, button->font->font );
}

void CG_DebriefingXPHeader_Draw( panel_button_t* button ) {
	if( cgs.gametype == GT_WOLF_LMS ) {
		BG_PanelButtonsRender_TextExt( button, "Score" );
	} else {
		BG_PanelButtonsRender_TextExt( button, "XP" );
	}
}

void CG_DebriefingPlayerList_Draw( panel_button_t* button ) {
	int i, j;
	int limit = CG_Debriefing_ClientLimit();
	float y;
//	float x;
	score_t* score = NULL;
	if(!button || !button->font || cgs.dbPlayerListOffset < 0 || cgs.dbPlayerListOffset >= limit) return;
	y = button->rect.y + 12;

//	CG_FillRect( button->rect.x, button->rect.y, button->rect.w, button->rect.h, colorRed );

	for( i = 0; i + cgs.dbPlayerListOffset < limit && i < 24; i++ ) {
		int client = cgs.dbSortedClients[i + cgs.dbPlayerListOffset];
		clientInfo_t* ci;
		if(client < 0 || client >= limit) break;
		ci = &cgs.clientinfo[client];
		if( !ci->infoValid ) {
			break;
		}

		score = NULL;
		for( j = 0; j < cg.numScores && j < MAX_CLIENTS; j++ ) {
			if( cg.scores[j].client == cgs.dbSortedClients[i + cgs.dbPlayerListOffset] ) {
				score = &cg.scores[j];
				break;
			}
		}
		if( !score ) {
			continue;
		}

		if( cgs.dbSelectedClient == cgs.dbSortedClients[i + cgs.dbPlayerListOffset] ) {
			vec4_t clr = { 1.f, 1.f, 1.f, 0.3f };
			CG_FillRect( button->rect.x, y - 10, 640 - 10 - 8 - 16 - button->rect.x, 12, clr );
		}

		CG_Text_Paint_Ext( DB_RANK_X, y, button->font->scalex, button->font->scaley, button->font->colour, CG_Debriefing_RankNameForClientInfo( ci ), 0, 0, 0, button->font->font );

		CG_Text_Paint_Ext( DB_NAME_X, y, button->font->scalex, button->font->scaley, button->font->colour, ci->name, 0, 28, 0, button->font->font );

/*		x = DB_MEDALS_X;
		for( j = 0; j < SK_NUM_SKILLS; j++ ) {
			if( ci->medals[j] ) {
				CG_DrawPic( x, y - 9, 10, 10, cgs.media.medals[j] );
			}
			x += 12;
		}*/

		CG_Text_Paint_Ext( DB_TIME_X, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", score->time ), 0, 0, 0, button->font->font );

		CG_Text_Paint_Ext( DB_XP_X, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", ci->score ), 0, 0, 0, button->font->font );

		if( cgs.dbPlayerKillsDeathsRecieved ) {
			CG_Text_Paint_Ext( DB_KILLS_X, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", ci->kills ), 0, 0, 0, button->font->font );
			CG_Text_Paint_Ext( DB_DEATHS_X, y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", ci->deaths ), 0, 0, 0, button->font->font );
		} else {
			CG_Text_Paint_Ext( DB_KILLS_X, y, button->font->scalex, button->font->scaley, button->font->colour, "-", 0, 0, 0, button->font->font );
			CG_Text_Paint_Ext( DB_DEATHS_X, y, button->font->scalex, button->font->scaley, button->font->colour, "-", 0, 0, 0, button->font->font );
		}

		y += 12;
	}
}



















int QDECL CG_SortPlayersByXP( const void *a, const void *b ) {
	int ca = *(int*)a;
	int cb = *(int*)b;
	qboolean validA = ca >= 0 && ca < MAX_CLIENTS && cgs.clientinfo[ca].infoValid;
	qboolean validB = cb >= 0 && cb < MAX_CLIENTS && cgs.clientinfo[cb].infoValid;
	int scoreA, scoreB;

	/* Both invalid entries must compare equal, including self-comparison. */
	if(!validA || !validB) return validA ? -1 : validB ? 1 : 0;
	/* Original gametype 8 uses the kills field populated by impkd. */
	if(NITMOD_UsesOriginalProtocol() && cgs.gametype == 8) {
		scoreA = cgs.clientinfo[ca].kills;
		scoreB = cgs.clientinfo[cb].kills;
	} else {
		scoreA = cgs.clientinfo[ca].score;
		scoreB = cgs.clientinfo[cb].score;
	}
	return scoreA > scoreB ? -1 : scoreA < scoreB ? 1 : 0;
}

const char* CG_Debriefing_FullRankNameForClientInfo( clientInfo_t* ci ) {
	if( ci->team != TEAM_AXIS && ci->team != TEAM_ALLIES ) {
		return "Spectator";
	}
	if( ci->rank < 0 || ci->rank >= NUM_EXPERIENCE_LEVELS ) return "Unknown";

	return ci->team == TEAM_AXIS ? rankNames_Axis[ci->rank] : rankNames_Allies[ci->rank];
}

const char* CG_Debriefing_RankNameForClientInfo( clientInfo_t* ci ) {
	if( ci->team != TEAM_AXIS && ci->team != TEAM_ALLIES ) {
		return "Spc";
	}
	if( ci->rank < 0 || ci->rank >= NUM_EXPERIENCE_LEVELS ) return "Unk";

	return ci->team == TEAM_AXIS ? miniRankNames_Axis[ci->rank] : miniRankNames_Allies[ci->rank];
}

static qboolean CG_Debriefing_ParseIntArg( int index, int *value ) {
	return index > 0 && index < trap_Argc() &&
		NITMOD_ParseProtocolSigned( CG_Argv( index ), value );
}

static qboolean CG_Debriefing_ParseFloatArg( int index, float *value ) {
	return index > 0 && index < trap_Argc() &&
		NITMOD_ParseProtocolFloat( CG_Argv( index ), value );
}

static qboolean CG_Debriefing_ParseWeaponAccuracies( void ) {
	int i, next[MAX_CLIENTS] = { 0 };
	int count = NITMOD_UsesOriginalProtocol() ? cgs.maxclients : MAX_CLIENTS;

	if( count < 1 || count > MAX_CLIENTS || trap_Argc() != count + 1 ) return qfalse;
	for( i = 0; i < count; i++ ) {
		if( !CG_Debriefing_ParseIntArg( i + 1, &next[i] ) || next[i] < 0 ) {
			return qfalse;
		}
	}
	for( i = 0; i < MAX_CLIENTS; i++ ) cgs.clientinfo[i].totalWeapAcc = next[i];
	cgs.dbAccuraciesRecieved = qtrue;
	return qtrue;
}

static qboolean CG_Debriefing_ParsePlayerKillsDeaths( void ) {
	int i, kills[MAX_CLIENTS] = { 0 }, deaths[MAX_CLIENTS] = { 0 };
	int count = NITMOD_UsesOriginalProtocol() ? cgs.maxclients : MAX_CLIENTS;

	if( count < 1 || count > MAX_CLIENTS || trap_Argc() != count * 2 + 1 ) return qfalse;
	for( i = 0; i < count; i++ ) {
		if( !CG_Debriefing_ParseIntArg( i * 2 + 1, &kills[i] ) ||
			!CG_Debriefing_ParseIntArg( i * 2 + 2, &deaths[i] ) ||
			kills[i] < 0 || deaths[i] < 0 ) return qfalse;
	}
	for( i = 0; i < MAX_CLIENTS; i++ ) {
		cgs.clientinfo[i].kills = kills[i];
		cgs.clientinfo[i].deaths = deaths[i];
	}
	cgs.dbPlayerKillsDeathsRecieved = qtrue;
	return qtrue;
}

static qboolean CG_Debriefing_ParseWeaponStats( void ) {
	int i;
	int count = CG_Debriefing_WeaponStatCount();
	cg_weaponstats_t next[WS_MAX > 26 ? WS_MAX : 26] = {0};

	if( trap_Argc() != count * 3 + 1 ) return qfalse;
	for( i = 0; i < count; i++ ) {
		if( !CG_Debriefing_ParseIntArg( i * 3 + 1, &next[i].numShots ) ||
			!CG_Debriefing_ParseIntArg( i * 3 + 2, &next[i].numHits ) ||
			!CG_Debriefing_ParseIntArg( i * 3 + 3, &next[i].numKills ) ||
			next[i].numShots < 0 || next[i].numHits < 0 || next[i].numKills < 0 ) return qfalse;
	}
	memcpy( cgs.dbWeaponStats, next, sizeof( next ) );
	cgs.dbWeaponStatsRecieved = qtrue;
	return qtrue;
}

static qboolean CG_Debriefing_ParseHitRegions( void ) {
	int i, hits[HR_NUM_HITREGIONS];
	float percent[HR_NUM_HITREGIONS];

	if( trap_Argc() != HR_NUM_HITREGIONS * 2 + 1 ) return qfalse;
	for( i = 0; i < HR_NUM_HITREGIONS; i++ ) {
		if( !CG_Debriefing_ParseIntArg( i * 2 + 1, &hits[i] ) ||
			!CG_Debriefing_ParseFloatArg( i * 2 + 2, &percent[i] ) ||
			hits[i] < 0 || percent[i] < 0.f || percent[i] > 100.f ) return qfalse;
	}
	memcpy( cgs.dbHitRegionHits, hits, sizeof( hits ) );
	memcpy( cgs.dbHitRegionPercent, percent, sizeof( percent ) );
	cgs.dbHitRegionsRecieved = qtrue;
	return qtrue;
}

qboolean CG_Debriefing_ServerCommand( const char* cmd ) {
	if( !Q_stricmp( cmd, "imwa" ) ) {
		CG_Debriefing_ParseWeaponAccuracies();
		return qtrue;
	}

	if( !Q_stricmp( cmd, "imws" ) ) {
		CG_Debriefing_ParseWeaponStats();
		return qtrue;
	}

	if( !Q_stricmp( cmd, "impkd" ) ) {
		CG_Debriefing_ParsePlayerKillsDeaths();
		return qtrue;
	}

	if( !Q_stricmp( cmd, "imhr" ) ) {
		CG_Debriefing_ParseHitRegions();
		return qtrue;
	}

	return qfalse;
}

int CG_Debriefing_ScrollGetMax( panel_button_t* button ) {
	switch( button->data[0] ) {
		case 3: return 19; // original Nitmod map-vote list
		case 0: // player list
			return 24;
		case 1:
			return 7;
		case 2:
			return 7;
	}
	return 0;
}

int CG_Debriefing_ScrollGetCount( panel_button_t* button ) {
	int i, cnt = 0;
	int limit = CG_Debriefing_ClientLimit();
	if(!button) return 0;

	switch( button->data[0] ) {
		case 3:
			return cgs.nitmodMapVoteCount < 0 ? 0 :
				cgs.nitmodMapVoteCount > NITMOD_MAX_MAPVOTE_MAPS ? NITMOD_MAX_MAPVOTE_MAPS : cgs.nitmodMapVoteCount;
		case 0: // player list
			for( i = 0; i < limit; i++ ) {
				int client = cgs.dbSortedClients[i];
				if( client < 0 || client >= limit || !cgs.clientinfo[client].infoValid ) {
					return i;
				}
			}
			return limit;
		case 1:
			if( !cgs.dbWeaponStatsRecieved ) {
				return 0;
			}
			for( i = 0; i < CG_Debriefing_WeaponStatCount(); i++ ) {
				if( cgs.dbWeaponStats[i].numShots ) {
					cnt++;
				}
			}
			return cnt;
		case 2:
			if( cgs.campaignInfoLoaded ) {
				return cgs.campaignData.mapCount;
			}
			return 0;
				
	}
	return 0;
}

int CG_Debriefing_ScrollGetOffset( panel_button_t* button ) {
	switch( button->data[0] ) {
		case 3: return cgs.nitmodMapVoteOffset;
		case 0: // player list
			return cgs.dbPlayerListOffset;
		case 1:
			return cgs.dbWeaponListOffset;
		case 2:
			return cgs.tdbMapListOffset;
	}
	return 0;
}

void CG_Debriefing_ScrollSetOffset( panel_button_t* button, int ofs ) {
	switch( button->data[0] ) {
		case 3: cgs.nitmodMapVoteOffset = ofs; return;
		case 0:
			cgs.dbPlayerListOffset = ofs;
			return;
		case 1:
			cgs.dbWeaponListOffset = ofs;
			return;
		case 2:
			cgs.tdbMapListOffset = ofs;
			return;
	}
}

void CG_Debriefing_ScrollGetBarRect( panel_button_t* button, rectDef_t* r ) {
	int max =		CG_Debriefing_ScrollGetMax		( button );
	int cnt =		CG_Debriefing_ScrollGetCount	( button );
	int offset =	CG_Debriefing_ScrollGetOffset	( button );

	if(cnt > max) {
		float h = button->rect.h;
		r->h = h * (max / (float)cnt);
		r->y = button->rect.y + (offset / (float)(cnt - max)) * (h-r->h);
	} else {
		r->h = button->rect.h;
		r->y = button->rect.y;
	}

	r->x = button->rect.x;
	r->w = button->rect.w;
}

void CG_Debriefing_ScrollCheckOffset( panel_button_t* button ) {
	int max =		CG_Debriefing_ScrollGetMax		( button );
	int cnt =		CG_Debriefing_ScrollGetCount	( button );
	int offset =	CG_Debriefing_ScrollGetOffset	( button );

	int maxofs = max( 0, cnt - max );

	if(offset > maxofs) {
		CG_Debriefing_ScrollSetOffset( button, maxofs );
	} else if(offset < 0) {
		CG_Debriefing_ScrollSetOffset( button, 0 );
	}
}

static void CG_Debriefing_MouseEventContent(int x, int y);
void CG_Debriefing_MouseEvent(int x, int y) {
	CG_Debriefing_MouseEventContent(x, y);
	cgDC.cursorx = cgs.cursorX;
	cgDC.cursory = cgs.cursorY;
}

static void CG_Debriefing_MouseEventContent(int x, int y) {
	panel_button_t* button;
	button = BG_PanelButtons_GetFocusButton();
	if(button && button->data[0] == 3 && button->onDraw == CG_Debriefing_Scrollbar_Draw &&
		!(cgs.dbMode == 0 && CG_NitmodMapVoteEnabled()))
		BG_PanelButtons_SetFocusButton(NULL);

	switch( cgs.dbMode ) {
		case 0:
			if(!CG_NitmodMapVoteEnabled()) break;
			// Map voting uses the same original scrollbar capture/drag mechanism.
		case 3:
			button = BG_PanelButtons_GetFocusButton();
			if( button && button->onDraw == CG_Debriefing_Scrollbar_Draw ) {
				rectDef_t r;
				int count, cnt;
				double accumulated, steps;

				cnt = CG_Debriefing_ScrollGetCount( button );
				CG_Debriefing_ScrollCheckOffset( button );
				CG_Debriefing_ScrollGetBarRect( button, &r );
				if(cnt <= 0 || !(r.h > 0)) { BG_PanelButtons_SetFocusButton(NULL); return; }
				
				accumulated = (double)button->data[1] + y;
				if(accumulated > 2147483647.0) accumulated = 2147483647.0;
				if(accumulated < -2147483647.0) accumulated = -2147483647.0;
				button->data[1] = (int)accumulated;
				steps = cnt * accumulated * .5 / r.h;
				count = steps > cnt ? cnt : steps < -cnt ? -cnt : (int)steps;
				if( count ) {
					int ofs = CG_Debriefing_ScrollGetOffset( button );
					CG_Debriefing_ScrollSetOffset( button, ofs + count );
					CG_Debriefing_ScrollCheckOffset( button );
					ofs = CG_Debriefing_ScrollGetOffset( button ) - ofs;

					if(ofs == count) {
						button->data[1] -= ofs * (r.h / (float)cnt);
					}
				}

				CG_Debriefing_ScrollGetBarRect( button, &r );
				cgs.cursorY = r.y + button->data[2];

				return;
			}
			break;
		default:
			break;
	}
	

	cgs.cursorX += x;
	if( cgs.cursorX < 0 ) {
		cgs.cursorX = 0;
	} else if( cgs.cursorX > 640 ) {
		cgs.cursorX = 640;
	}

	cgs.cursorY += y;
	if( cgs.cursorY < 0 ) {
		cgs.cursorY = 0;
	} else if( cgs.cursorY > 480 ) {
		cgs.cursorY = 480;
	}
}

void CG_Debriefing_Scrollbar_Draw( panel_button_t* button ) {
	rectDef_t r;
	vec4_t clr1 = { 0.878f,	0.639f,	0.227f,	0.55f };
	vec4_t clr2 = { 0.04f,	0.047f,	0.065f,	0.9f };
	vec4_t clrB = { 0.14f,	0.17f,	0.22f,	1.f };


	CG_Debriefing_ScrollCheckOffset( button );

	CG_FillRect(				button->rect.x,	button->rect.y,	button->rect.w,	button->rect.h,	clr2);
	CG_DrawRect_FixedBorder(	button->rect.x,	button->rect.y,	button->rect.w,	button->rect.h,	1, clrB);

	CG_Debriefing_ScrollGetBarRect( button, &r );

	CG_FillRect(				r.x, r.y, r.w, r.h, clr1);
	CG_DrawRect_FixedBorder(	r.x, r.y, r.w, r.h, 1, clrB);
}

qboolean CG_Debriefing_Scrollbar_KeyDown( panel_button_t* button, int key ) {
	if(key == K_MWHEELUP || key == K_MWHEELDOWN) {
		int offset;
		CG_Debriefing_ScrollCheckOffset(button);
		if(CG_Debriefing_ScrollGetCount(button) <= 0) return qfalse;
		offset = CG_Debriefing_ScrollGetOffset(button);
		CG_Debriefing_ScrollSetOffset(button, offset + (key == K_MWHEELDOWN ? 1 : -1));
		CG_Debriefing_ScrollCheckOffset(button);
		return qfalse;
	}
	if( key == K_MOUSE1 ) {
		rectDef_t r;
		CG_Debriefing_ScrollGetBarRect( button, &r );
		if( BG_CursorInRect( &r ) ) {
			BG_PanelButtons_SetFocusButton( button );
			button->data[1] = 0;
			button->data[2] = cgs.cursorY - r.y;
		}
	}

	return qfalse;
}

qboolean CG_Debriefing_Scrollbar_KeyUp( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		if( BG_PanelButtons_GetFocusButton() == button ) {
			BG_PanelButtons_SetFocusButton( NULL );
		}
	}
	return qfalse;
}

void CG_Debriefing_KeyEvent( int key, qboolean down ) {
	panel_button_t *focus = BG_PanelButtons_GetFocusButton();
	cgDC.cursorx = cgs.cursorX;
	cgDC.cursory = cgs.cursorY;
	if(!down && key == K_MOUSE1 && focus && focus->data[0] == 3 &&
		focus->onDraw == CG_Debriefing_Scrollbar_Draw) {
		CG_Debriefing_Scrollbar_KeyUp(focus, key);
		return;
	}
	if( cgs.dbMode == 0 && CG_NitmodMapVoteEnabled() &&
		CG_NitmodMapVoteKeyEvent( key, down ) ) {
		return;
	}
	switch( cgs.dbMode ) {
		case 2:
			if( BG_PanelButtonsKeyEvent( key, down, teamDebriefPanelButtons ) ) {
				return;
			}
			break;
		case 0:
			break;
		case 3:
			if( BG_PanelButtonsKeyEvent( key, down, debriefPanelButtons ) ) {
				return;
			}			
			break;
	}

	if( BG_PanelButtonsKeyEvent( key, down, chatPanelButtons ) ) {
		return;
	}

	if( !BG_PanelButtons_GetFocusButton() && down && key != K_MOUSE1 ) {
		BG_PanelButtons_SetFocusButton( &charPanelEdit );
		BG_PanelButton_EditClick( &charPanelEdit, key );
		BG_PanelButtons_SetFocusButton( NULL );
	}
}

void CG_Debriefing_PlayerSkills_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	int i;
	float x;
	if(!button || !button->font || !ci || button->data[0] < 0 || button->data[0] >= SK_NUM_SKILLS) return;

	CG_Text_Paint_Ext( button->rect.x, button->rect.y - 2, button->font->scalex, button->font->scaley, button->font->colour, skillNames[button->data[0]], 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	x = button->rect.x;
	CG_DrawPic( x, button->rect.y, button->rect.w, button->rect.h, cgs.media.skillPics[ button->data[0] ] );
	if(NITMOD_UsesOriginalProtocol()) {
		int level = ci->nitmodSkillLevels[button->data[0]];
		vec4_t dim = {1, 1, 1, .2f};
		if(level < 0) level = 0;
		if(level > 5) level = 5;
		x += button->rect.w - 4;
		for(i = 0; i < 5; ++i) {
			trap_R_SetColor(i < level ? NULL : dim);
			CG_DrawPicST(x + 4, button->rect.y + 1, button->rect.w * .8f, button->rect.h * .8f,
				0, 0, 1.f, .5f, cgs.media.limboStar_roll);
			x += button->rect.w - 4;
		}
		trap_R_SetColor(NULL);
		return;
	}

	x += button->rect.w + 2;
	for( i = ci->skill[button->data[0]]; i > 0; i-- ) {

		CG_DrawPicST( x, button->rect.y, button->rect.w, button->rect.h, 0, 0, 1.f, 0.5f, cgs.media.limboStar_roll );

		x += button->rect.w + 2;
	}

	{
		vec4_t clr = { 1.f, 1.f, 1.f, 0.2f };
		trap_R_SetColor( clr );
		for( i = ci->skill[button->data[0]]; i < 4; i++ ) {

			CG_DrawPicST( x, button->rect.y, button->rect.w, button->rect.h, 0, 0, 1.f, 0.5f, cgs.media.limboStar_roll );

			x += button->rect.w + 2;
		}
		trap_R_SetColor( NULL );
	}
}


void CG_Debriefing_PlayerACC_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	float w;
	float x;
	if(!button || !button->font || !ci) return;

	w = CG_Text_Width_Ext( "ACC: ", button->font->scalex, 0, button->font->font );
	x = button->rect.x + (NITMOD_UsesOriginalProtocol() ? w : 0);
	CG_Text_Paint_Ext( x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, "ACC:", 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i%%", ci->totalWeapAcc ), 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );
}

void CG_Debriefing_PlayerXP_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	float w;
	float x;
	if(!button || !button->font || !ci) return;

	w = CG_Text_Width_Ext( "XP: ", button->font->scalex, 0, button->font->font );
	x = button->rect.x + (NITMOD_UsesOriginalProtocol() ? w : 0);
	CG_Text_Paint_Ext( x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, "XP:", 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", ci->score ), 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );
}


void CG_Debriefing_PlayerTime_Draw( panel_button_t* button ) {
	score_t* score = NULL;
	int i;
	float w;
	float x;
	if(!button || !button->font || cgs.dbSelectedClient < 0 || cgs.dbSelectedClient >= MAX_CLIENTS) return;

	for( i = 0; i < cg.numScores && i < MAX_CLIENTS; i++ ) {
		if( cg.scores[i].client == cgs.dbSelectedClient ) {
			score = &cg.scores[i];
			break;
		}
	}
	if( !score ) {
		return;
	}

	w = CG_Text_Width_Ext( "Time: ", button->font->scalex, 0, button->font->font );
	x = button->rect.x + (NITMOD_UsesOriginalProtocol() ? w : 0);
	CG_Text_Paint_Ext( x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, "Time:", 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", score->time ), 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );
}

void CG_Debriefing_PlayerMedals_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	float w, x;
	int i;
	if(!button || !button->font || !ci) return;

	w = CG_Text_Width_Ext( "Medals: ", button->font->scalex, 0, button->font->font );
	x = button->rect.x + (NITMOD_UsesOriginalProtocol() ? w : 0);
	CG_Text_Paint_Ext( x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, "Medals:", 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	for( i = 0; i < SK_NUM_SKILLS; i++ ) {
		if( ci->medals[i] ) {
			CG_DrawPic( x, button->rect.y - 10, 16, 16, cgs.media.medals[i] );

			x += 16 + 2;
		}
	}
}

void CG_Debriefing_PlayerRank_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	float w, x;
	if(!button || !button->font || !ci) return;

	w = CG_Text_Width_Ext( "Rank: ", button->font->scalex, 0, button->font->font );
	x = button->rect.x + (NITMOD_UsesOriginalProtocol() ? w : 0);
	CG_Text_Paint_Ext( x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, "Rank:", 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );

	CG_Text_Paint_Ext( x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, CG_Debriefing_FullRankNameForClientInfo( ci ), 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );
}

void CG_Debriefing_PlayerName_Draw( panel_button_t* button ) {
	clientInfo_t* ci = CG_Debriefing_GetSelectedClientInfo();
	if(!button || !button->font || !ci) return;

	CG_Text_Paint_Ext( button->rect.x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, ci->name, 0, 0, ITEM_TEXTSTYLE_SHADOWED, button->font->font );
}

clientInfo_t* CG_Debriefing_GetSelectedClientInfo( void ) {
	if(cgs.dbSelectedClient >= 0 && cgs.dbSelectedClient < MAX_CLIENTS &&
		cgs.clientinfo[cgs.dbSelectedClient].infoValid) return &cgs.clientinfo[cgs.dbSelectedClient];
	if(cg.clientNum < 0 || cg.clientNum >= MAX_CLIENTS || !cgs.clientinfo[cg.clientNum].infoValid) return NULL;
	CG_Debrieing_SetSelectedClient(cg.clientNum);
	return &cgs.clientinfo[cg.clientNum];
}

void CG_Debrieing_SetSelectedClient( int clientNum ) {
	if( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		return;
	}

	if( clientNum != cgs.dbSelectedClient ) {
		cgs.dbSelectedClient = clientNum;
		cgs.dbWeaponStatsRecieved = qfalse;
		cgs.dbHitRegionsRecieved = qfalse;
	}
}

void CG_Debriefing_HTMLButton_Draw( panel_button_t* button ) {
	if( cgs.dbMode != 0 ) {
		return;
	}

	CG_PanelButtonsRender_Button( button );
}

qboolean CG_Debriefing_ChatButton_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		cgs.dbChatMode = (cgs.dbChatMode+1)%3;

		if( cgs.dbChatMode > 0 ) {
			if( cgs.clientinfo[ cg.clientNum ].team == TEAM_SPECTATOR ) {
				cgs.dbChatMode = 0;
			}
			
			if( cgs.dbChatMode > 1 ) {
				if( !CG_IsOnFireteam( cg.clientNum ) ) {
					cgs.dbChatMode = 0;
				}
			}
		}

		return qtrue;
	}

	return qfalse;
}

void CG_Debriefing_ReadyButton_Draw( panel_button_t* button ) {
	if( !cg.snap ) {
		return;
	}

	if( cg.snap->ps.eFlags & EF_READY ) {
		return;
	}

	CG_PanelButtonsRender_Button( button );
}

void CG_Debriefing_ChatButton_Draw( panel_button_t* button ) {
	const char* str;

	switch( cgs.dbChatMode ) {
		case 1:
			str = "^5TO TEAM";
			break;
		case 2:
			str = "^3TO FIRETEAM";
			break;
		default:
			str = "^2TO GLOBAL";
			break;
	}	

	CG_PanelButtonsRender_Button_Ext( &button->rect, str );
}


void CG_QuickMessage_f( void );

qboolean CG_Debriefing_ReadyButton_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		if( !cg.snap ) {
			return qfalse;
		}

		if( cg.snap->ps.eFlags & EF_READY ) {
			return qfalse;
		}

		trap_SendClientCommand( "imready" );

		return qtrue;
	}

	return qfalse;
}

qboolean CG_Debriefing_QCButton_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		CG_QuickMessage_f();
		return qtrue;
	}
	return qfalse;
}

qboolean CG_Debriefing_NextButton_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		cgs.dbMode = CG_NitmodNextDebriefPage(cgs.dbMode);
		/* Do not carry an invisible list's mouse capture into another tab. */
		BG_PanelButtons_SetFocusButton(NULL);
		return qtrue;
	}

	return qfalse;
}

void CG_Debriefing_NextButton_Draw( panel_button_t* button ) {
	CG_PanelButtonsRender_Button( button );
}

void CG_Debriefing_ChatEditFinish( panel_button_t* button ) {
	char buffer[256];
	trap_Cvar_VariableStringBuffer( button->text, buffer, 256 );
	if (NITMOD_UsesOriginalProtocol()) {
		if (cgs.dbChatMode >= 0 && cgs.dbChatMode <= 2)
			CG_NitmodSendChat(cgs.dbChatMode == 1 ? "say_team" : cgs.dbChatMode == 2 ? "say_buddy" : "say", buffer);
		trap_Cvar_Set(button->text, "");
		return;
	}

	switch( cgs.dbChatMode ) {
		case 0:
			trap_SendClientCommand( va( "say %s\n", buffer ) );
			break;
		case 1:
			trap_SendClientCommand( va( "say_team %s\n", buffer ) );
			break;
		case 2:
			trap_SendClientCommand( va( "say_buddy %s\n", buffer ) );
			break;
	}

	trap_Cvar_Set( button->text, "" );
}

float CG_Debriefing_CalcCampaignProgress( void ) {
	int i;

	if( !cgs.campaignInfoLoaded ) {
		return 0;
	}

	for( i = 0; i < cgs.campaignData.mapCount; i++ ) {
		if( !Q_stricmp( cgs.campaignData.mapnames[i], cgs.rawmapname ) ) {
			return (i+1) / (float)cgs.campaignData.mapCount;
		}
	}

	return 0;
}

qboolean CG_TeamDebriefingMapList_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		int pos	= (( cgs.cursorY - button->rect.y ) / 12) + cgs.tdbMapListOffset;
		if( pos < 0 || pos > cgs.campaignData.mapCount ) {
			return qfalse;
		}

		cgs.tdbSelectedMap = pos;

		return qtrue;
	}

	return qfalse;
}

void CG_TeamDebriefingOutcome_Draw( panel_button_t* button ) {
	const char* cs;
	char *s, *p;
	char buffer[1024];
	float y;

//	DC->fillRect( button->rect.x, button->rect.y, button->rect.w, button->rect.h, colorRed );

	if( cgs.tdbSelectedMap == 0 ) {
		return;
	} else {
		if( cg.teamWonRounds[1] & (1 << (cgs.tdbSelectedMap-1)) ) {
			cs = cgs.campaignData.arenas[ cgs.tdbMapListOffset - 1].axiswintext;
		} else if( cg.teamWonRounds[0]  & (1 << (cgs.tdbSelectedMap-1)) ) {
			cs = cgs.campaignData.arenas[ cgs.tdbMapListOffset - 1].alliedwintext;
		} else {
			return;
		}
	}

	Q_strncpyz( buffer, cs, sizeof(buffer) );
	while ((s = strchr(buffer, '*'))) {
		*s = '\n';
	}

	BG_FitTextToWidth_Ext( buffer, button->font->scalex, button->rect.w - 16, sizeof(buffer), button->font->font );

	y = button->rect.y + 12;

	s = p = buffer;
	while(*p) {
		if(*p == '\n') {
			*p++ = '\0';
			CG_Text_Paint_Ext( button->rect.x + 4, y, button->font->scalex, button->font->scaley, button->font->colour, s, 0, 0, 0, button->font->font );
			y += 8;
			s = p;
		} else {
			p++; 
		}
	}
}


void CG_TeamDebriefingMapList_Draw( panel_button_t* button ) {
	int i;
	float y = button->rect.y + 12;

//	CG_FillRect( button->rect.x, button->rect.y, button->rect.w, button->rect.h, colorRed );

	for( i = 0; i + cgs.tdbMapListOffset <= MAX_MAPS_PER_CAMPAIGN && i < 4; i++ ) {
		if( cgs.tdbSelectedMap == i + cgs.tdbMapListOffset ) {
			vec4_t clr = { 1.f, 1.f, 1.f, 0.3f };
			CG_FillRect( button->rect.x, y -10, button->rect.w, 12, clr );
		}

		if( i + cgs.tdbMapListOffset == 0 ) {
			CG_Text_Paint_Ext( button->rect.x, y, button->font->scalex, button->font->scaley, button->font->colour, "Campaign Overview", 0, 0, 0, button->font->font );
		} else {
			CG_Text_Paint_Ext( button->rect.x, y, button->font->scalex, button->font->scaley, button->font->colour, cgs.campaignData.arenas[ i + cgs.tdbMapListOffset - 1].longname, 0, 0, 0, button->font->font );
		}

		y += 12;
	}
}

int CG_TeamDebriefing_CalcXP( team_t team, int mapindex, int skillindex ) {
	int i, j, cnt = 0;

	if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
		for( i = 0; i < cgs.campaignData.mapCount; i++ ) {
			if( mapindex != -1 && i != mapindex ) {
				continue;
			}

			for( j = 0; j < SK_NUM_SKILLS; j++ ) {
				if( skillindex != -1 && j != skillindex ) {
					continue;
				}

				cnt += team == TEAM_AXIS ? cgs.tdbAxisMapsXP[ j ][ i ] : cgs.tdbAlliedMapsXP[ j ][ i ];
			}
		}
	} else if( cg_gameType.integer == GT_WOLF || cg_gameType.integer == GT_WOLF_STOPWATCH ) {
		for( j = 0; j < SK_NUM_SKILLS; j++ ) {
			if( skillindex != -1 && j != skillindex ) {
				continue;
			}

			cnt += team == TEAM_AXIS ? cgs.tdbAxisMapsXP[ j ][ 0 ] : cgs.tdbAlliedMapsXP[ j ][ 0 ];
		}
	}

	return cnt;
}

void CG_TeamDebriefingTeamXP_Draw( panel_button_t* button ) {
	team_t team = button->data[0] == 0 ? TEAM_AXIS : TEAM_ALLIES;

	int xp = CG_TeamDebriefing_CalcXP( team, cgs.tdbSelectedMap - 1, -1 );

	CG_Text_Paint_Ext( button->rect.x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%s XP: %i", team == TEAM_AXIS ? "Axis" : "Allies", xp ), 0, 0, 0, button->font->font );
}

void CG_TeamDebriefingTeamSkillXP_Draw( panel_button_t* button ) {
	team_t team = button->data[0] == 0 ? TEAM_AXIS : TEAM_ALLIES;

	int xp;
	
	if( button->data[1] == SK_NUM_SKILLS ) {
		xp = CG_TeamDebriefing_CalcXP( team, cgs.tdbSelectedMap - 1, -1 );
	} else {
		xp = CG_TeamDebriefing_CalcXP( team, cgs.tdbSelectedMap - 1, button->data[1] );
	}

//	const char* text = va( "%s: ", skillNames[ button->data[1] ] );

//	float w = CG_Text_Width_Ext( text, button->font->scalex, 0, button->font->font );

//	CG_Text_Paint_Ext( button->rect.x - w, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, text, 0, 0, 0, button->font->font );

	CG_Text_Paint_Ext( button->rect.x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%i", xp ), 0, 0, 0, button->font->font );
}

void CG_TeamDebriefingMapShot_Draw( panel_button_t* button ) {
	if( cgs.tdbSelectedMap == 0 ) {
		CG_DrawPicST( button->rect.x, button->rect.y, button->rect.w, button->rect.h, 0, 0, 0.6875, 1, trap_R_RegisterShaderNoMip( "gfx/loading/map_back" ) );	
	} else {
		CG_DrawPic( button->rect.x, button->rect.y, button->rect.w, button->rect.h, trap_R_RegisterShaderNoMip( va( "levelshots/%s_cc.tga", cgs.campaignData.mapnames[cgs.tdbSelectedMap-1] ) ) );	
	}
}

void CG_TeamDebriefingMapWinner_Draw( panel_button_t* button ) {
}

void CG_PanelButtonsRender_Button_Ext( rectDef_t* r, const char* text ) {
	vec4_t clrBdr =	{ 0.14f,	0.17f,	0.22f,	1.0f	};
	vec4_t clrBdr_hi = { 0.878f,	0.639f,	0.227f,	1.0f	};
	vec4_t clrBck =	{ 0.09f,	0.11f,	0.15f,	0.95f	};
	vec4_t clrTxt =	{ 0.70f,	0.73f,	0.79f,	1.0f	};

	vec4_t clrBck_hi = { 0.16f,	0.19f,	0.25f,	0.98f	};
	vec4_t clrTxt_hi = { 0.96f,	0.95f,	0.93f,	1.f		};

	qboolean hilight = BG_CursorInRect( r );

	CG_FillRect( r->x, r->y, r->w, r->h, hilight ? clrBck_hi : clrBck );
	CG_DrawRect_FixedBorder( r->x, r->y, r->w, r->h, 1, hilight ? clrBdr_hi : clrBdr );

	if( text ) {
		float w = CG_Text_Width_Ext( text, 0.2f, 0, &cgs.media.limboFont2 );
		CG_Text_Paint_Ext( r->x + ((r->w+2) - w) * 0.5f, r->y + 11, 0.19f, 0.19f, hilight ? clrTxt_hi : clrTxt, text, 0, 0, 0, &cgs.media.limboFont2 );
	}
}

void CG_PanelButtonsRender_Button( panel_button_t* button ) {
	CG_PanelButtonsRender_Button_Ext( &button->rect, button->text );
}

void CG_PanelButtonsRender_Window_Ext( rectDef_t* r, const char* text, int align, int innerheight, float fontscale, int yofs ) {
	vec4_t clrBdr =			{ 0.14f,	0.17f,	0.22f,	1.0f	};
	vec4_t clrTitleBck =	{ 0.04f,	0.047f,	0.065f,	1.0f	};
	vec4_t clrBck =			{ 0.055f,	0.066f,	0.09f,	0.95f	};
	vec4_t clrTxtBck =		{ 0.96f,	0.95f,	0.93f,	1.0f	};
	vec4_t clrBrass =		{ 0.878f,	0.639f,	0.227f,	1.0f	};

	CG_FillRect( r->x, r->y, r->w, r->h, clrBck );
	CG_DrawRect_FixedBorder( r->x, r->y, r->w, r->h, 1, clrBdr );

	CG_FillRect( r->x + 1, r->y + 1, r->w - 2, innerheight + 2, clrTitleBck );
	CG_FillRect( r->x + 1, r->y + 1, 3, innerheight + 2, clrBrass );

	if( text ) {
		float x;

		if( align == ITEM_ALIGN_CENTER ) {
			float w = CG_Text_Width_Ext( text, fontscale, 0, &cgs.media.limboFont1 );
			x = r->x + (r->w - w) * 0.5f;
		} else if( align == ITEM_ALIGN_RIGHT ) {
			float w = CG_Text_Width_Ext( text, fontscale, 0, &cgs.media.limboFont1 );
			x = r->x + r->w - w;
		} else {
			x = r->x + 5;
		}

		CG_Text_Paint_Ext( x, r->y + yofs, fontscale, fontscale, clrTxtBck, text, 0, 0, 0, &cgs.media.limboFont1 );
	}
}


void CG_PanelButtonsRender_Window( panel_button_t* button ) {
	CG_PanelButtonsRender_Window_Ext( &button->rect, button->text, button->data[0], 12, 0.19f, 11 );
}

const char* CG_Debreifing2_WinStringForTeam( team_t team ) {
	switch( team ) {
		case TEAM_ALLIES:
			return "ALLIES WIN!";
		case TEAM_AXIS:
			return "AXIS WIN!";
		default:
			return "IT'S A TIE!";
	}
}

void CG_Debreifing2_MissionTitle_Draw( panel_button_t* button ) {
	const char* s;
	float x, w;
	vec4_t clrTxtBck =		{ 0.6f,		0.6f,	0.6f,	1.0f	};

	if( cg_gameType.integer == GT_WOLF_STOPWATCH ) {
		int defender, winner;

		s = CG_ConfigString( CS_MULTI_INFO );
		defender = atoi( Info_ValueForKey( s, "defender" ) );

		s = CG_ConfigString( CS_MULTI_MAPWINNER );
		winner = atoi( Info_ValueForKey( s, "winner" ) );

		if ( cgs.currentRound ) {
			// first round
			s = va( CG_TranslateString( "Clock is now set to %s!" ), CG_Debriefing_TimeToString( cgs.nextTimeLimit * 60.f * 1000.f ) );
		} else {
			// second round
			if( !defender ) {
				if( winner != defender ) {
					s = "ALLIES SUCCESSFULLY BEAT THE CLOCK!";
				} else {
					s = "ALLIES COULDN'T BEAT THE CLOCK!";
				}
			} else {
				if ( winner != defender ) {
					s = "AXIS SUCCESSFULLY BEAT THE CLOCK!";
				} else {
					s = "AXIS COULDN'T BEAT THE CLOCK!";
				}
			}
		}
		CG_PanelButtonsRender_Window_Ext( &button->rect, s, 0, 18, 0.25f, 16 );
	} else if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {		
		CG_PanelButtonsRender_Window_Ext( &button->rect, CG_Debreifing2_WinStringForTeam(CG_Debriefing_FindWinningTeamForMap()), 0, 18, 0.25f, 16 );
		
		s = va( "CAMPAIGN STATUS: %s", CG_Debreifing2_WinStringForTeam(CG_Debriefing_FindOveralWinningTeam()) );
		w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );
		CG_Text_Paint_Ext( button->rect.x + (button->rect.w-w)*0.5f, button->rect.y + 16, 0.25f, 0.25f, clrTxtBck, s, 0, 0, 0, &cgs.media.limboFont1 );
	} else {
		CG_PanelButtonsRender_Window_Ext( &button->rect, CG_Debreifing2_WinStringForTeam(CG_Debriefing_FindOveralWinningTeam()), 0, 18, 0.25f, 16 );
	}

	s = va( "%i SECS TO NEXT MAP", max( 60 - (cg.time - cgs.intermissionStartTime) / 1000, 0 ) );

	w = CG_Text_Width_Ext( s, 0.25f, 0, &cgs.media.limboFont1 );
	x = button->rect.x + button->rect.w - w - 4;

	CG_Text_Paint_Ext( x, button->rect.y + 16, 0.25f, 0.25f, clrTxtBck, s, 0, 0, 0, &cgs.media.limboFont1 );
}

const char* awardNames[NUM_ENDGAME_AWARDS] = {
	"Highest Fragger",				//
	"Highest Experience Points",	//
	"Highest Ranking Officer",		//
	"Most Highly Decorated",		//
	"Highest Battle Sense",			// min lvl 1
	"Best Engineer",				// "
	"Best Medic",					// "
	"Best Field Ops",				// "
	"Highest Light Weapons",		// "
	"Best Soldier",					// "
	"Best Covert Ops",				// "
	"Highest Accuracy",				//
	"I Ain't Got No Friends Award",	// min 5 tks
	"Welcome Newbie! Award",		// dont get this if any other award given or > 100 xp (this map)
};

static const char *nitmodRoundAwardTitles[16] = {
	"Highest Fragger", "Highest XP", "Fat ass (most goombas)", "Best Spree",
	"Most Headshots", "Highest damage", "I Believe I Can Fly...", "Highest Accuracy",
	"Jack the Ripper Award", "Most Revives", "Most Heals", "Best Revive Spree",
	"Panzer Lover", "Best Engineer", "Best CovertOps", "Best FieldOps"
};
static struct { char names[1024]; int offsets[16], teams[16]; } nitmodRoundAwards;
static qhandle_t nitmodRoundAwardIcons[16];

static qboolean CG_NitmodUsesRoundAwards(void) {
	/* Older native Nitmod servers publish ET's fourteen awards only. */
	return NITMOD_UsesNitmodHud() && (NITMOD_UsesOriginalProtocol() || *CG_ConfigString(CS_NITMOD_ROUND_AWARDS));
}

qboolean CG_NitmodParseRoundAwards(const char *text) {
	char buffer[1024], names[1024], *cursor, *p;
	int offsets[16], teams[16], i, used = 0;
	memset(&nitmodRoundAwards, 0, sizeof(nitmodRoundAwards));
	memset(nitmodRoundAwardIcons, 0, sizeof(nitmodRoundAwardIcons));
	if(!text || strlen(text) >= sizeof(buffer)) return qfalse;
	Q_strncpyz(buffer, text, sizeof(buffer));
	for(p = buffer; *p; ++p) if(*p == ';') *p = '"';
	cursor = buffer;
	for(i = 0; i < 16; ++i) {
		const char *token = COM_Parse(&cursor);
		int len = strlen(token);
		if(!cursor || len + 1 > (int)sizeof(names) - used) return qfalse;
		offsets[i] = used; memcpy(names + used, token, len + 1); used += len + 1;
		token = COM_Parse(&cursor);
		if(!NITMOD_ParseProtocolInteger(token, &teams[i]) || teams[i] > TEAM_ALLIES) return qfalse;
	}
	/* jP_BuildEndgameStats appends one empty name/team-zero sentinel after
	 * the sixteen awards. Original cgame stops reading at award sixteen. */
	if(*COM_Parse(&cursor)) return qfalse;
	if(cursor) {
		int sentinelTeam;
		if(!NITMOD_ParseProtocolInteger(COM_Parse(&cursor), &sentinelTeam) || sentinelTeam) return qfalse;
		if(*COM_Parse(&cursor) || cursor) return qfalse;
	}
	memcpy(nitmodRoundAwards.names, names, used);
	memcpy(nitmodRoundAwards.offsets, offsets, sizeof(offsets));
	memcpy(nitmodRoundAwards.teams, teams, sizeof(teams));
	return qtrue;
}

const char *CG_NitmodRoundAward(int index, const char **winner, int *team) {
	if(index < 0 || index >= 16) return NULL;
	if(winner) *winner = nitmodRoundAwards.names + nitmodRoundAwards.offsets[index];
	if(team) *team = nitmodRoundAwards.teams[index];
	return nitmodRoundAwardTitles[index];
}

void CG_Debreifing2_Awards_Parse( void ) {
	int i = 0, used = 0;
	char* cs = (char*)CG_ConfigString(CG_NitmodUsesRoundAwards() && !NITMOD_UsesOriginalProtocol()
		? CS_NITMOD_ROUND_AWARDS : CS_ENDGAME_STATS);
	const char* token;
	char* s;
	int len, offsets[NUM_ENDGAME_AWARDS], teams[NUM_ENDGAME_AWARDS];
	char buffer[sizeof( cgs.dbAwardNamesBuffer )];
	char names[sizeof( cgs.dbAwardNamesBuffer )];
	if(CG_NitmodUsesRoundAwards()) {
		CG_NitmodParseRoundAwards(cs);
		cgs.dbAwardsParsed = qtrue;
		return;
	}

	/* Publish only a complete table; malformed packets clear stale awards. */
	cgs.dbAwardsParsed = qtrue;
	cgs.dbAwardNamesBuffer[0] = 0;
	for(i = 0; i < NUM_ENDGAME_AWARDS; ++i) {
		cgs.dbAwardNames[i] = cgs.dbAwardNamesBuffer;
		cgs.dbAwardTeams[i] = -1;
	}
	if(strlen(cs) >= sizeof(buffer)) return;
	Q_strncpyz( buffer, cs, sizeof(buffer) );
	cs = buffer;

	while ((s = strchr( cs, ';' ))) {
		*s = '"';
	}

	for( i = 0; i < NUM_ENDGAME_AWARDS; i++ ) {
		token = COM_Parse( &cs );
		len = strlen( token );
		if(!cs || len + 1 > (int)sizeof(names) - used) return;
		offsets[i] = used;
		memcpy(names + used, token, len + 1);
		used += len + 1;
		token = COM_Parse( &cs );
		if(!NITMOD_ParseProtocolSigned(token, &teams[i]) ||
			(teams[i] != -1 && teams[i] != TEAM_AXIS && teams[i] != TEAM_ALLIES)) return;
	}
	if(*COM_Parse(&cs)) return;
	memcpy(cgs.dbAwardNamesBuffer, names, used);
	for(i = 0; i < NUM_ENDGAME_AWARDS; ++i) {
		cgs.dbAwardNames[i] = cgs.dbAwardNamesBuffer + offsets[i];
		cgs.dbAwardTeams[i] = teams[i];
	}
}

void CG_Debreifing2_Awards_Draw( panel_button_t* button ) {
	int i;
	float y = button->rect.y + 1;
	vec4_t clrTxtBck =		{ 0.6f,		0.6f,	0.6f,	1.0f	};

	if( !cgs.dbAwardsParsed ) {
		CG_Debreifing2_Awards_Parse();
	}
	if(CG_NitmodUsesRoundAwards()) {
		for(i = 0; i < 16; ++i) {
			const char *winner, *title;
			int team;
			title = CG_NitmodRoundAward(i, &winner, &team);
			if(!team) continue;
			if(!nitmodRoundAwardIcons[i]) nitmodRoundAwardIcons[i] = trap_R_RegisterShaderNoMip(va("gfx/awards/%d", i));
			CG_DrawPic(button->rect.x + 4, y + 2, 12, 12,
				nitmodRoundAwardIcons[i]);
			CG_Text_Paint_Ext(button->rect.x + 20, y + 12, .18f, .18f, clrTxtBck, title, 0, 0, 0, &cgs.media.limboFont2);
			CG_DrawPic(button->rect.x + 208, y + 4, 13, 9, team == TEAM_AXIS ? cgs.media.axisFlag : cgs.media.alliedFlag);
			CG_Text_Paint_Ext(button->rect.x + 226, y + 12, .18f, .18f, clrTxtBck, winner, 0, 0, 0, &cgs.media.limboFont2);
			y += 12;
		}
		return;
	}

	for( i = 0; i < NUM_ENDGAME_AWARDS; i++ ) {
		if( cgs.dbAwardTeams[ i ] == -1 ) {
			continue;
		}

		CG_DrawPic( button->rect.x + 6, y + 2, 18, 12, cgs.dbAwardTeams[ i ] == TEAM_AXIS ? cgs.media.axisFlag : cgs.media.alliedFlag );
		
		CG_Text_Paint_Ext( button->rect.x + 28, y + 11, 0.19f, 0.19f, clrTxtBck, awardNames[ i ], 0, 0, 0, &cgs.media.limboFont2 );

		CG_Text_Paint_Ext( button->rect.x + 28 + 180, y + 11, 0.19f, 0.19f, clrTxtBck, cgs.dbAwardNames[ i ], 0, 0, 0, &cgs.media.limboFont2 );
		y += 16;
	}
}

void CG_Debreifing2_Maps_Draw( panel_button_t* button ) {
	vec4_t clrTxtBck =		{ 0.6f,		0.6f,	0.6f,	1.0f	};
	vec4_t clrBck =			{ 0.3f,		0.3f,	0.3f,	0.4f	};

	if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
		float y, w;
		int i;

		if( !cgs.campaignInfoLoaded ) {
			return;
		}

		if( cgs.tdbSelectedMap == 0 ) {
			CG_FillRect( button->rect.x + 2, button->rect.y + 2, button->rect.w - 4, 12, clrBck );
		}
		CG_Text_Paint_Ext( button->rect.x + 4, button->rect.y + 11, 0.19f, 0.19f, clrTxtBck, va( "Campaign: %s", cgs.campaignData.campaignName ), 0, 0, 0, &cgs.media.limboFont2 );

		y = button->rect.y + 14;
		for( i = 0; i < cgs.campaignData.mapCount; i++ ) {
			const char* str;

			if( cgs.tdbSelectedMap == i+1 ) {
				CG_FillRect( button->rect.x + 2, y + 2, button->rect.w - 4, 12, clrBck );
			}

			CG_Text_Paint_Ext( button->rect.x + 8, y + 11, 0.19f, 0.19f, clrTxtBck, va( "%i. %s", i+1, cgs.campaignData.arenas[i].longname ), 0, 0, 0, &cgs.media.limboFont2 );
			
			if( i <= cgs.currentCampaignMap ) {
				str = CG_Debreifing2_WinStringForTeam( CG_Debriefing_FindWinningTeamForPos( i + 1 ) );
				
				w = CG_Text_Width_Ext( str, 0.2f, 0, &cgs.media.limboFont2 );
				CG_Text_Paint_Ext( button->rect.x + button->rect.w - w - 8, y + 11, 0.19f, 0.19f, clrTxtBck, str, 0, 0, 0, &cgs.media.limboFont2 );
			}

			y += 14;
		}
	} else if( cg_gameType.integer == GT_WOLF_STOPWATCH ) {
	}
}

void CG_Debreifing2_Mission_Draw( panel_button_t* button ) {
	if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
		if( !cgs.campaignInfoLoaded ) {
			return;
		}

		if( cgs.campaignData.mapTC[0][0] && cgs.campaignData.mapTC[1][0] ) {
			int i;

			CG_DrawPicST( button->rect.x, button->rect.y, button->rect.w, button->rect.h, cgs.campaignData.mapTC[0][0] / 1024.f, cgs.campaignData.mapTC[0][1] / 1024.f, cgs.campaignData.mapTC[1][0] / 1024.f, cgs.campaignData.mapTC[1][1] / 1024.f, trap_R_RegisterShaderNoMip( "gfx/loading/camp_map" ) );
			
			for( i = cgs.campaignData.mapCount-1; i >= 0; i-- ) {
				float x, y, w;

				vec4_t colourFadedBlack = { 0.f, 0.f, 0.f, 0.4f };

				x = button->rect.x + ( ( cgs.campaignData.arenas[i].mappos[0] - cgs.campaignData.mapTC[0][0] ) / 650.f * button->rect.w );
				y = button->rect.y + ( ( cgs.campaignData.arenas[i].mappos[1] - cgs.campaignData.mapTC[0][1] ) / 650.f * button->rect.h );

				w = CG_Text_Width_Ext( cgs.campaignData.arenas[i].longname, 0.2f, 0, &cgs.media.limboFont2 );

				if( x + 10 + w > button->rect.x + button->rect.w ) {
					CG_FillRect( x - w - 12 + 1, y - 6 + 1, 12 + w, 12, colourFadedBlack );
					CG_FillRect( x - w - 12, y - 6, 12 + w, 12, colorBlack );
				} else {
					CG_FillRect( x + 1, y - 6 + 1, 12 + w, 12, colourFadedBlack );
					CG_FillRect( x, y - 6, 12 + w, 12, colorBlack );
				}

				switch( CG_Debriefing_FindWinningTeamForPos( i + 1 ) ) {
					case TEAM_AXIS:
						CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_axis" ) );
						break;
					case TEAM_ALLIES:
						CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_allied" ) );					
						break;
					default:
						CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_neutral" ) );
						break;
				}

				if( x + 10 + w > button->rect.x + button->rect.w ) {
					CG_Text_Paint_Ext( x - w - 10, y + 3, 0.2f, 0.2f, colorWhite, cgs.campaignData.arenas[i].longname, 0, 0, 0, &cgs.media.limboFont2 );
				} else {
					CG_Text_Paint_Ext( x + 10, y + 3, 0.2f, 0.2f, colorWhite, cgs.campaignData.arenas[i].longname, 0, 0, 0, &cgs.media.limboFont2 );
				}
			}

			if( cgs.tdbSelectedMap ) {
				float x, y;

				x = button->rect.x + ( ( cgs.campaignData.arenas[cgs.tdbSelectedMap-1].mappos[0] - cgs.campaignData.mapTC[0][0] ) / 650.f * button->rect.w );
				y = button->rect.y + ( ( cgs.campaignData.arenas[cgs.tdbSelectedMap-1].mappos[1] - cgs.campaignData.mapTC[0][1] ) / 650.f * button->rect.h );

				switch( CG_Debriefing_FindWinningTeamForPos( cgs.tdbSelectedMap ) ) {
					case TEAM_AXIS:
						CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_axis" ) );
						break;
					case TEAM_ALLIES:
						CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_allied" ) );					
						break;
					default:
						break;
				}
			}

		} else {
			CG_DrawPic( button->rect.x, button->rect.y, button->rect.w, button->rect.h, trap_R_RegisterShaderNoMip("menu/art/unknownmap"));
		}
		return;
	}

	if( !cgs.arenaInfoLoaded ) {
		return;
	}

	if( cgs.arenaData.mappos[0] && cgs.arenaData.mappos[1] ) {
		float x, y, w;
		vec2_t tl, br;
		vec4_t colourFadedBlack = { 0.f, 0.f, 0.f, 0.4f };

		tl[0] = cgs.arenaData.mappos[0] - .5*650.f;
		if( tl[0] < 0 )
			tl[0] = 0;
		br[0] = tl[0] + 650.f;
		if( br[0] > 1024.f ) {
			br[0] = 1024.f;
			tl[0] = br[0] - 650.f;
		}

		tl[1] = cgs.arenaData.mappos[1] - .5*650.f;
		if( tl[1] < 0 )
			tl[1] = 0;
		br[1] = tl[1] + 650.f;
		if( br[1] > 1024.f ) {
			br[1] = 1024.f;
			tl[1] = br[1] - 650.f;
		}

		CG_DrawPicST( button->rect.x, button->rect.y, button->rect.w, button->rect.h, tl[0] / 1024.f, tl[1] / 1024.f, br[0] / 1024.f, br[1] / 1024.f, trap_R_RegisterShaderNoMip( "gfx/loading/camp_map" ) );

		x = button->rect.x + ( ( cgs.arenaData.mappos[0] - tl[0] ) / 650.f * button->rect.w );
		y = button->rect.y + ( ( cgs.arenaData.mappos[1] - tl[1] ) / 650.f * button->rect.h );

		w = CG_Text_Width_Ext( cgs.arenaData.longname, 0.2f, 0, &cgs.media.limboFont2 );

		if( x + 10 + w > button->rect.x + button->rect.w ) {
			CG_FillRect( x - w - 12 + 1, y - 6 + 1, 12 + w, 12, colourFadedBlack );
			CG_FillRect( x - w - 12, y - 6, 12 + w, 12, colorBlack );
		} else {
			CG_FillRect( x + 1, y - 6 + 1, 12 + w, 12, colourFadedBlack );
			CG_FillRect( x, y - 6, 12 + w, 12, colorBlack );
		}

		switch( CG_Debriefing_FindWinningTeam() ) {
			case TEAM_AXIS:
				CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_axis" ) );
				break;
			case TEAM_ALLIES:
				CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_allied" ) );
				break;
			default:
				CG_DrawPic( x - 12, y - 12, 24, 24, trap_R_RegisterShaderNoMip( "gfx/loading/pin_neutral" ) );
				break;
		}

		if( x + 10 + w > button->rect.x + button->rect.w ) {
			CG_Text_Paint_Ext( x - w - 10, y + 3, 0.2f, 0.2f, colorWhite, cgs.arenaData.longname, 0, 0, 0, &cgs.media.limboFont2 );
		} else {
			CG_Text_Paint_Ext( x + 10, y + 3, 0.2f, 0.2f, colorWhite, cgs.arenaData.longname, 0, 0, 0, &cgs.media.limboFont2 );
		}
	} else {
		CG_DrawPic( button->rect.x, button->rect.y, button->rect.w, button->rect.h, trap_R_RegisterShaderNoMip( "menu/art/unknownmap" ) );
	}
}

team_t CG_Debriefing_FindWinningTeamForMap( void ) {
	const char* s = CG_ConfigString( CS_MULTI_MAPWINNER );
	const char* buf = Info_ValueForKey( s, "winner" );

	if( atoi( buf ) == -1 ) {
	} else if( atoi( buf ) ) {
		return TEAM_ALLIES;
	} else {
		return TEAM_AXIS;
	}

	return TEAM_FREE;
}

team_t CG_Debriefing_FindWinningTeamForPos( int pos ) {
	if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
		if( pos == 0 ) {
//			if( cgs.campaignData.mapCount == cgs.currentCampaignMap ) {
				int i;
				int axiswins = 0, alliedwins = 0;

				for( i = 0; i < cgs.campaignData.mapCount; i++ ) {
					if( cg.teamWonRounds[1] & (1 << i) ) {
						axiswins++;
					} else if( cg.teamWonRounds[0]  & (1 << i) ) {
						alliedwins++;
					}
				}

				if( axiswins > alliedwins ) {
					return TEAM_AXIS;
				} else if( alliedwins > axiswins ) {
					return TEAM_ALLIES;
				}
/*			} else {
				const char* s = CG_ConfigString( CS_MULTI_MAPWINNER );
				const char* buf = Info_ValueForKey( s, "winner" );

				if( atoi( buf ) == -1 ) {
				} else if( atoi( buf ) ) {
					return TEAM_ALLIES;
				} else {
					return TEAM_AXIS;
				}
			}*/
		} else {
			if( cg.teamWonRounds[1] & (1 << (pos-1)) ) {
				return TEAM_AXIS;
			} else if( cg.teamWonRounds[0]  & (1 << (pos-1)) ) {
				return TEAM_ALLIES;
			}
		}
	} else if( cg_gameType.integer == GT_WOLF || cg_gameType.integer == GT_WOLF_LMS ) {
		const char* s = CG_ConfigString( CS_MULTI_MAPWINNER );
		const char* buf = Info_ValueForKey( s, "winner" );

		if( atoi( buf ) == -1 ) {
		} else if( atoi( buf ) ) {
			return TEAM_ALLIES;
		} else {
			return TEAM_AXIS;
		}
	} else if( cg_gameType.integer == GT_WOLF_STOPWATCH ) {
		int defender, winner;
		const char* s;

		s = CG_ConfigString( CS_MULTI_INFO );
		defender = atoi( Info_ValueForKey( s, "defender" ) );

		s = CG_ConfigString( CS_MULTI_MAPWINNER );
		winner = atoi( Info_ValueForKey( s, "winner" ) );

		if( !cgs.currentRound ) {
			// second round
			if( !defender ) {
				if( winner != defender ) {
					return TEAM_ALLIES;
				} else {
					return TEAM_AXIS;
				}
			} else {
				if ( winner != defender ) {
					return TEAM_AXIS;
				} else {
					return TEAM_ALLIES;
				}
			}
		}
	}

	return TEAM_FREE;
}

team_t CG_Debriefing_FindOveralWinningTeam( void ) {
	return CG_Debriefing_FindWinningTeamForPos( 0 );
}

team_t CG_Debriefing_FindWinningTeam( void ) {
	if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
		return CG_Debriefing_FindWinningTeamForPos( cgs.tdbSelectedMap );
	}

	return CG_Debriefing_FindOveralWinningTeam();
}

qboolean CG_Debriefing2_Maps_KeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		if( cg_gameType.integer == GT_WOLF_CAMPAIGN ) {
			int pos	= (( cgs.cursorY - button->rect.y ) / 14) + cgs.tdbMapListOffset;
			if( pos < 0 || pos > cgs.currentCampaignMap + 1 ) {
				return qfalse;
			}

			cgs.tdbSelectedMap = pos;
		}

		return qtrue;
	}

	return qfalse;
}

int skillPositions[ SK_NUM_SKILLS + 1 ] = {
	0,
	70,
	140,
	210,
	280,
	350,
	420,
	490,
};

void CG_Debriefing2TeamSkillHeaders_Draw( panel_button_t* button ) {
	int i, j;
	vec4_t clrTxtBck =		{ 0.6f,		0.6f,	0.6f,	1.0f	};

	if( cg_gameType.integer == GT_WOLF_LMS ) {
		return;
	}

	for( j = 0; j < 2; j++ ) {
		for( i = 0; i <= SK_NUM_SKILLS; i++ ) {
			float w;
			const char* str;

			if( j == 0 ) {
				if( i == SK_NUM_SKILLS ) {
					str = "Total";
				} else {
					str = skillNamesLine1[ i ];
				}
			} else {
				if( i == SK_NUM_SKILLS ) {
					str = "";
				} else {
					str = skillNamesLine2[ i ];
				}
			}

			if( *str ) {
				w = CG_Text_Width_Ext( str, 0.2f, 0, &cgs.media.limboFont2 );

				CG_Text_Paint_Ext( button->rect.x + 100 + skillPositions[ i ] - (w*0.5f), button->rect.y + (j*11), 0.2f, 0.2f, clrTxtBck, str, 0, 0, 0, &cgs.media.limboFont2 );
			}
		}
	}
}

void CG_Debriefing2TeamSkillXP_Draw( panel_button_t* button ) {
	team_t winner = CG_Debriefing_FindOveralWinningTeam();
	team_t team;
	float scale;
	int xp, i;
	vec4_t clrTxtBck =		{ 0.6f,		0.6f,	0.6f,	1.0f	};

	if( cg_gameType.integer == GT_WOLF_LMS ) {
		return;
	}

	if( button->data[0] ) {
		team = winner == TEAM_AXIS ? TEAM_ALLIES : TEAM_AXIS;
	} else {
		team = winner == TEAM_AXIS ? TEAM_AXIS : TEAM_ALLIES;
	}

	if( team == winner ) {
		scale = 0.3f;
	} else {
		scale = 0.2f;
	}

	switch( team ) {
		case TEAM_AXIS:
			CG_Text_Paint_Ext( button->rect.x, button->rect.y + 11, scale, scale, clrTxtBck, "Axis", 0, 0, 0, &cgs.media.limboFont2 );
			break;
		default:
			CG_Text_Paint_Ext( button->rect.x, button->rect.y + 11, scale, scale, clrTxtBck, "Allies", 0, 0, 0, &cgs.media.limboFont2 );
			break;
	}
	
	for( i = 0; i <= SK_NUM_SKILLS; i++ ) {
		float w;
		const char* str;

		if( i == SK_NUM_SKILLS ) {
			xp = CG_TeamDebriefing_CalcXP( team, cgs.tdbSelectedMap - 1, -1 );
		} else {
			xp = CG_TeamDebriefing_CalcXP( team, cgs.tdbSelectedMap - 1, i );
		}

		str = va( "%i", xp );

		w = CG_Text_Width_Ext( str, scale, 0, &cgs.media.limboFont2 );

		CG_Text_Paint_Ext( button->rect.x + 100 + skillPositions[ i ] - (w*0.5f), button->rect.y + 11, scale, scale, clrTxtBck, str, 0, 0, 0, &cgs.media.limboFont2 );
	}
}
