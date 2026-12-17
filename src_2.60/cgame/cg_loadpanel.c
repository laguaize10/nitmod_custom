#include "cg_local.h"
#include "cg_nitmod_hud.h"
#include "cg_nitmod_config.h"
#include "../ui/ui_shared.h"

extern displayContextDef_t *DC;

qboolean	bg_loadscreeninited =	qfalse;
qboolean	bg_loadscreeninteractive;
fontInfo_t	bg_loadscreenfont1;
fontInfo_t	bg_loadscreenfont2;
qhandle_t	bg_axispin;
qhandle_t	bg_alliedpin;
qhandle_t	bg_neutralpin;
qhandle_t	bg_pin;

qhandle_t	bg_filter_pb;
qhandle_t	bg_filter_ff;
qhandle_t	bg_filter_hw;
qhandle_t	bg_filter_lv;
qhandle_t	bg_filter_al;
qhandle_t	bg_filter_bt;

qhandle_t	bg_mappic;

// panel_button_text_t FONTNAME = { SCALEX, SCALEY, COLOUR, STYLE, FONT };

panel_button_text_t missiondescriptionTxt = {
	0.2f, 0.2f,
	{ 0.0f, 0.0f, 0.0f, 1.f },
	0, 0,
	&bg_loadscreenfont2,
};

panel_button_text_t missiondescriptionHeaderTxt = {
	0.2f, 0.2f,
	{ 0.0f, 0.0f, 0.0f, 0.8f },
	 0,ITEM_ALIGN_CENTER,
	&bg_loadscreenfont2,
};

panel_button_text_t campaignpheaderTxt = {
	0.2f, 0.2f,
	{ 1.0f, 1.0f, 1.0f, 0.6f },
	0, 0,
	&bg_loadscreenfont2,
};

panel_button_text_t campaignpTxt = {
	0.30f, 0.30f,
	{ 1.0f, 1.0f, 1.0f, 0.6f },
	0, 0,
	&bg_loadscreenfont2,
};

panel_button_text_t loadScreenMeterBackTxt = {
	0.22f, 0.22f,
	{ 0.1f, 0.1f, 0.1f, 0.8f },
	 0, ITEM_ALIGN_CENTER,
	&bg_loadscreenfont2,
};

panel_button_t loadScreenMap = {
	"gfx/loading/camp_map",
	NULL,
	{ 0, 0, 440, 480 },	// shouldn't this be square?? // Gordon: no, the map is actually WIDER that tall, which makes it even worse...
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/	
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t loadScreenBack = {
	"gfx/loading/camp_side",
	NULL,
	{ 440, 0, 200, 480 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/	
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t loadScreenPins = {
	NULL,
	NULL,
	{ 0, 0, 640, 480 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/	
	CG_LoadPanel_RenderCampaignPins,
	NULL,
};

panel_button_t missiondescriptionPanelHeaderText = {
	NULL,
	"***TOP SECRET***",
	{ 440, 72, 200, 32 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&missiondescriptionHeaderTxt,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t missiondescriptionPanelText = {
	NULL,
	NULL,
	{ 460, 84, 160, 232 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&missiondescriptionTxt,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_LoadPanel_RenderMissionDescriptionText,
	NULL,
};

panel_button_t campaignheaderPanelText = {
	NULL,
	NULL,
	{ 456, 24, 152, 232 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&campaignpheaderTxt,	/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_LoadPanel_RenderCampaignTypeText,
	NULL,
};

panel_button_t campaignPanelText = {
	NULL,
	NULL,
	{ 464, 40, 152, 232 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&campaignpTxt,			/* font		*/
	NULL,					/* keyDown	*/
	NULL,					/* keyUp	*/
	CG_LoadPanel_RenderCampaignNameText,
	NULL,
};

panel_button_t loadScreenMeterBack = {
	"gfx/loading/progressbar_back",
	NULL,
	{ 440+26, 480-30+1, 200-56, 20 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/	
	BG_PanelButtonsRender_Img,
	NULL,
};

panel_button_t loadScreenMeterBack2 = {
	"gfx/loading/progressbar",
	NULL,
	{ 440+26, 480-30+1, 200-56, 20 },
	{ 1, 255, 0, 0, 255, 0, 0, 0 },
	NULL,	/* font		*/
	NULL,	/* keyDown	*/
	NULL,	/* keyUp	*/	
	CG_LoadPanel_RenderLoadingBar,
	NULL,
};

panel_button_t loadScreenMeterBackText = {
	NULL,
	"LOADING",
	{ 440+28, 480-28+12+1, 200-56-2, 16 },
	{ 0, 0, 0, 0, 0, 0, 0, 0 },
	&loadScreenMeterBackTxt,	/* font		*/
	NULL,						/* keyDown	*/
	NULL,						/* keyUp	*/	
	BG_PanelButtonsRender_Text,
	NULL,
};

panel_button_t* loadpanelButtons[] = {
	&loadScreenMap, &loadScreenBack,


	&missiondescriptionPanelText, &missiondescriptionPanelHeaderText,

	&campaignheaderPanelText, &campaignPanelText,

	&loadScreenMeterBack, &loadScreenMeterBack2, &loadScreenMeterBackText,

	&loadScreenPins,

	NULL,
};

/*
================
CG_DrawConnectScreen
================
*/

/* Original CG_LoadPanel_GameTypeName, ELF 0x7bb40: load-screen labels
 * differ from the shared menu labels for Co-op and both deathmatch modes. */
const char* CG_LoadPanel_GameTypeName( gametype_t gt ) {
	switch( (int)gt ) {
	case 0: return "Single Player";
	case 1: return "Co-op";
	case 2: return "Objective";
	case 3: return "Stopwatch";
	case 4: return "Campaign";
	case 5: return "Last Man Standing";
	case 6: return "Map Voting";
	case 7: return "Team Death Match";
	case 8: return "Death Match";
	default: return "Invalid";
	}
}

/* Original CG_DrawConnectScreen 0x7bc00 and loadpanelButtons 0x137800.
 * All assets remain in the original PK3; this is a code-only layout port. */
void CG_DrawConnectScreen( qboolean interactive, qboolean forcerefresh ) {
	static qboolean inside;
	static qhandle_t ccxac;
	char info[MAX_INFO_STRING];
	const char *text;
	int used, expected, i;
	float fraction, width = 0;
	vec4_t shade = { .15f, .15f, .15f, .35f };
	vec4_t tint = { 1, 1, 1, 1 };
	panel_button_t description = missiondescriptionPanelText;
	panel_button_t heading = campaignheaderPanelText;
	panel_button_text_t descriptionFont = missiondescriptionTxt;
	panel_button_text_t headingFont = campaignpheaderTxt;
	qhandle_t icons[6];
	int enabled[6];
	if(!DC || inside) return;
	inside = qtrue;
	bg_loadscreeninteractive = interactive;
	if(!bg_loadscreeninited) {
		trap_Cvar_Set("ui_connecting", "0");
		DC->registerFont("ariblk", 27, &bg_loadscreenfont1);
		DC->registerFont("courbd", 30, &bg_loadscreenfont2);
		ccxac = DC->registerShaderNoMip("ui/assets/filter_ccxac_loading.tga");
		bg_filter_ff = DC->registerShaderNoMip("ui/assets/filter_ff");
		bg_filter_hw = DC->registerShaderNoMip("ui/assets/filter_weap");
		bg_filter_lv = DC->registerShaderNoMip("ui/assets/filter_lives");
		bg_filter_al = DC->registerShaderNoMip("ui/assets/filter_antilag");
		bg_filter_bt = DC->registerShaderNoMip("ui/assets/filter_balance");
		bg_mappic = 0;
		bg_loadscreeninited = qtrue;
	}
	{
	/* Nitmod custom look: anthracite + brass, 4:3 area centred on wide screens. */
	vec4_t cBg = { .04f, .047f, .065f, 1 }, cPanel = { .055f, .066f, .09f, 1 }, cLine = { .15f, .18f, .23f, 1 };
	vec4_t cBrass = { .88f, .64f, .23f, 1 }, cTx = { .70f, .73f, .79f, 1 }, cHi = { .96f, .95f, .93f, 1 };
	vec4_t cDim = { .45f, .49f, .56f, 1 };
	nitmodHudAnchor_t prevAnchor;
	char title[128], sub[128];
	float px = 24, pw = 592;
	trap_R_SetColor(cBg);
	trap_R_DrawStretchPic(0, 0, cgs.glconfig.vidWidth, cgs.glconfig.vidHeight, 0, 0, 0, 1, cgs.media.whiteShader);
	trap_R_SetColor(NULL);
	prevAnchor = CG_NitmodHudAnchor(NITMOD_HUD_CENTER);
	/* header */
	title[0] = 0;
	Q_strncpyz(sub, CG_LoadPanel_GameTypeName(cgs.gametype), sizeof(sub));
	if(cgs.gametype == GT_WOLF_CAMPAIGN) {
		text = DC->nameForCampaign();
		if(text) {
			Q_strncpyz(title, text, sizeof(title));
			Q_strcat(sub, sizeof(sub), va("  -  MAP %i OF %i", cgs.currentCampaignMap + 1, cgs.campaignData.mapCount));
		}
	} else if(cgs.arenaInfoLoaded) {
		Q_strncpyz(title, cgs.arenaData.longname, sizeof(title));
	}
	Q_CleanStr(title);
	Q_strupr(title);
	Q_strupr(sub);
	CG_FillRect(px, 22, 3, 40, cBrass);
	CG_Text_Paint_Ext(px + 12, 36, .17f, .17f, cDim, sub, 0, 0, 0, &bg_loadscreenfont2);
	CG_Text_Paint_Ext(px + 12, 60, .40f, .40f, cHi, title[0] ? title : "LOADING", 0, 0, 0, &bg_loadscreenfont1);
	trap_R_SetColor(NULL);
	CG_DrawPic(436, -4, 184, 92, trap_R_RegisterShaderNoMip("ui/assets/logo_nitmod_big.tga"));
	CG_FillRect(px, 74, pw, 1, cLine);
	/* map picture + briefing */
	if(cgs.rawmapname[0]) {
		if(!bg_mappic) {
			bg_mappic = DC->registerShaderNoMip(va("levelshots/%s", cgs.rawmapname));
			if(!bg_mappic) bg_mappic = DC->registerShaderNoMip("levelshots/unknownmap");
		}
		CG_FillRect(px, 88, 232, 176, cLine);
		trap_R_SetColor(NULL);
		CG_DrawPic(px + 1, 89, 230, 174, bg_mappic);
	}
	CG_Text_Paint_Ext(280, 100, .16f, .16f, cBrass, "MISSION BRIEFING", 0, 0, 0, &bg_loadscreenfont2);
	description.rect.x = 276; description.rect.y = 100;
	description.rect.w = 340; description.rect.h = 170;
	descriptionFont.scalex = descriptionFont.scaley = .2f;
	Vector4Copy(cTx, descriptionFont.colour);
	description.font = &descriptionFont;
	CG_LoadPanel_RenderMissionDescriptionText(&description);
	/* progress bar */
	trap_GetHunkData(&used, &expected);
	fraction = 0;
	if(expected > 0) {
		fraction = (float)used / expected;
		if(fraction < 0) fraction = 0;
		if(fraction > 1) fraction = 1;
	}
	CG_FillRect(px, 450, pw, 4, cLine);
	CG_FillRect(px, 450, pw * fraction, 4, cBrass);
	CG_Text_Paint_Ext(px, 444, .16f, .16f, cDim, cg.infoScreenText, 0, 0, 0, &bg_loadscreenfont2);
	{
		const char *pc = va("%i%%", (int)(fraction * 100));
		CG_Text_Paint_Ext(px + pw - CG_Text_Width_Ext(pc, .16f, 0, &bg_loadscreenfont2), 444, .16f, .16f, cBrass, pc, 0, 0, 0, &bg_loadscreenfont2);
	}
	CG_Text_Paint_Ext(px + pw - CG_Text_Width_Ext("N!TMOD CUSTOM", .13f, 0, &bg_loadscreenfont2), 472, .13f, .13f, cDim, "N!TMOD CUSTOM", 0, 0, 0, &bg_loadscreenfont2);
	DC->getConfigString(CS_SERVERINFO, info, sizeof(info));
	if(info[0]) {
		int last = -1;
		int motdBase = NITMOD_UsesOriginalProtocol() ? 841 : CS_CUSTMOTD;
		float cardH;
		for(i = 0; i < 7; ++i) if(CG_ConfigString(motdBase + i)[0]) last = i;
		cardH = 40 + (last + 1) * 11 + (last >= 0 ? 6 : 0);
		CG_FillRect(px, 276, pw, cardH, cLine);
		CG_FillRect(px + 1, 277, pw - 2, cardH - 2, cPanel);
		CG_FillRect(px, 276, 3, cardH, cBrass);
		text = Info_ValueForKey(info, "sv_hostname");
		if(!text[0]) text = "ETHost";
		CG_Text_Paint_Ext(px + 14, 300, .27f, .27f, cHi, text, 0, 40, 0, &bg_loadscreenfont1);
		for(i = 0; i < 7; ++i) {
			const char *line = CG_ConfigString(motdBase + i);
			if(line[0]) CG_Text_Paint_Ext(px + 14, 320 + i * 11, .18f, .18f, cTx, line, 0, 70, 0, &bg_loadscreenfont2);
		}
		icons[0] = bg_filter_ff; icons[1] = bg_filter_bt; icons[2] = bg_filter_al;
		icons[3] = bg_filter_hw; icons[4] = bg_filter_lv; icons[5] = ccxac;
		enabled[0] = atoi(Info_ValueForKey(info, "g_friendlyfire")) & 1;
		enabled[1] = atoi(Info_ValueForKey(info, "g_balancedteams"));
		enabled[2] = atoi(Info_ValueForKey(info, "g_antilag"));
		enabled[3] = atoi(Info_ValueForKey(info, "g_heavyWeaponRestriction")) != 100;
		enabled[4] = atoi(Info_ValueForKey(info, "g_maxlives")) ||
			atoi(Info_ValueForKey(info, "g_axismaxlives")) || atoi(Info_ValueForKey(info, "g_alliedmaxlives"));
		enabled[5] = atoi(Info_ValueForKey(info, "sv_CCxAC"));
		for(i = 0; i < 6; ++i) {
			tint[3] = enabled[i] ? 1 : .2f;
			trap_R_SetColor(tint);
			CG_DrawPic(px + i * 26, 276 + cardH + 8, 16, 16, icons[i]);
		}
		trap_R_SetColor(NULL);
	}
	CG_NitmodHudAnchor(prevAnchor);
	}
	if(interactive) DC->drawHandlePic(DC->cursorx, DC->cursory, 32, 32, DC->Assets.cursor);
	if(forcerefresh) DC->updateScreen();
	inside = qfalse;
}

void CG_LoadPanel_RenderLoadingBar( panel_button_t* button ) {
	int hunkused, hunkexpected;
	float frac;

	trap_GetHunkData( &hunkused, &hunkexpected );

	if( hunkexpected <= 0 ) {
		return;
	}

	frac = hunkused/(float)hunkexpected;
	if( frac < 0.f ) {
		frac = 0.f;
	}
	if( frac > 1.f ) {
		frac = 1.f;
	}

	CG_DrawPicST( button->rect.x, button->rect.y, button->rect.w * frac, button->rect.h, 0, 0, frac, 1, button->hShaderNormal );
}

void CG_LoadPanel_RenderCampaignTypeText( panel_button_t* button ) {
/*	char buffer[1024];
	const char* str;
	DC->getConfigString( CS_SERVERINFO, buffer, sizeof( buffer ) );
	if( !*buffer ) {
		return;
	}

	str = Info_ValueForKey( buffer, "g_gametype" );
*/
	CG_Text_Paint_Ext( button->rect.x, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, va( "%s:", CG_LoadPanel_GameTypeName( cgs.gametype ) ), 0, 0, button->font->style, button->font->font );
}


void CG_LoadPanel_RenderCampaignNameText( panel_button_t* button ) {
	const char* cs;
	float w;
	//char buffer[1024];
	//int gametype;

	//DC->getConfigString( CS_SERVERINFO, buffer, sizeof( buffer ) );
	//cs = Info_ValueForKey( buffer, "g_gametype" );
	//gametype = atoi(cs);

	if( cgs.gametype == GT_WOLF_CAMPAIGN ) {

		cs = DC->nameForCampaign();
		if( !cs ) {
			return;
		}

		cs = va( "%s %iof%i", cs, cgs.currentCampaignMap+1, cgs.campaignData.mapCount );

		w = CG_Text_Width_Ext( cs, button->font->scalex, 0, button->font->font );
		CG_Text_Paint_Ext( button->rect.x + (button->rect.w - w)*0.5f, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, cs, 0, 0, 0, button->font->font );

	} else {

		if( !cgs.arenaInfoLoaded ) {
			return;
		}

		w = CG_Text_Width_Ext( cgs.arenaData.longname, button->font->scalex, 0, button->font->font );
		CG_Text_Paint_Ext( button->rect.x + (button->rect.w - w)*0.5f, button->rect.y, button->font->scalex, button->font->scaley, button->font->colour, cgs.arenaData.longname, 0, 0, 0, button->font->font );		
	}
}

void CG_LoadPanel_RenderMissionDescriptionText( panel_button_t* button ) {
	const char* cs;
	char *s, *p;
	char buffer[1024];
	float y;
	//int gametype;

	//DC->getConfigString( CS_SERVERINFO, buffer, sizeof( buffer ) );
	//cs = Info_ValueForKey( buffer, "g_gametype" );
	//gametype = atoi(cs);

//	DC->fillRect( button->rect.x, button->rect.y, button->rect.w, button->rect.h, colorRed );

	if( cgs.gametype == GT_WOLF_CAMPAIGN ) {

		cs = DC->descriptionForCampaign();
		if( !cs ) {
			return;
		}

	} else if( cgs.gametype == GT_WOLF_LMS ) {

		//cs = CG_ConfigString( CS_MULTI_MAPDESC3 );

		if( !cgs.arenaInfoLoaded ) {
			return;
		}

		cs = cgs.arenaData.lmsdescription;

	} else {

		if( !cgs.arenaInfoLoaded ) {
			return;
		}

		cs = cgs.arenaData.description;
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
			DC->drawTextExt( button->rect.x + 4, y, button->font->scalex, button->font->scaley, button->font->colour, s, 0, 0, 0, button->font->font );
			y += 8;
			s = p;
		} else {
			p++; 
		}
	}
}

void CG_LoadPanel_KeyHandling( int key, qboolean down ) {
	if( BG_PanelButtonsKeyEvent( key, down, loadpanelButtons ) ) {
		return;
	}
}

qboolean CG_LoadPanel_ContinueButtonKeyDown( panel_button_t* button, int key ) {
	if( key == K_MOUSE1 ) {
		CG_EventHandling( CGAME_EVENT_GAMEVIEW, qfalse );
		return qtrue;
	}

	return qfalse;
}


void CG_LoadPanel_DrawPin( const char* text, float px, float py, float sx, float sy, qhandle_t shader, float pinsize, float backheight ) {
	float x, y, w, h;
	vec4_t colourFadedBlack = { 0.f, 0.f, 0.f, 0.4f };

	w = DC->textWidthExt( text, sx, 0, &bg_loadscreenfont2 );
	if( px + 30 + w > 440 ) {
		DC->fillRect( px - w - 28 + 2, py - (backheight/2.f) + 2, 28 + w, backheight, colourFadedBlack );
		DC->fillRect( px - w - 28, py - (backheight/2.f), 28 + w, backheight, colorBlack );
	} else {
		DC->fillRect( px + 2, py - (backheight/2.f) + 2, 28 + w, backheight, colourFadedBlack );
		DC->fillRect( px, py - (backheight/2.f), 28 + w, backheight, colorBlack );
	}

	x = px - pinsize;
	y = py - pinsize;
	w = pinsize * 2.f;
	h = pinsize * 2.f;

	DC->drawHandlePic( x, y, w, h, shader );

	if( px + 30 + w > 440 ) {
		DC->drawTextExt( px - 12 - w - 28, py + 4, sx, sy, colorWhite, text, 0, 0, 0, &bg_loadscreenfont2 );
	} else {
		DC->drawTextExt( px + 16, py + 4, sx, sy, colorWhite, text, 0, 0, 0, &bg_loadscreenfont2 );
	}
}

void CG_LoadPanel_RenderCampaignPins( panel_button_t* button ) {
	int i;
	qhandle_t shader;
	/*char buffer[1024];
	char *s;
	int gametype;

	DC->getConfigString( CS_SERVERINFO, buffer, sizeof( buffer ) );
	s = Info_ValueForKey( buffer, "g_gametype" );
	gametype = atoi(s);*/

	if( cgs.gametype == GT_WOLF_STOPWATCH || cgs.gametype == GT_WOLF_LMS ||
		cgs.gametype == GT_WOLF || cgs.gametype == GT_WOLF_TDM ||
		cgs.gametype == GT_WOLF_DM ) {
		float px, py;

		if( !cgs.arenaInfoLoaded ) {
			return;
		}

		px = ( cgs.arenaData.mappos[0] / 1024.f ) * 440.f;
		py = ( cgs.arenaData.mappos[1] / 1024.f ) * 480.f;

		CG_LoadPanel_DrawPin( cgs.arenaData.longname, px, py, 0.22f, 0.25f, bg_neutralpin, 16.f, 16.f );
	} else {
		if( !cgs.campaignInfoLoaded ) {
			return;
		}

		for( i = 0; i < cgs.campaignData.mapCount; i++ ) {
			float px, py;

			cg.teamWonRounds[1] = atoi( CG_ConfigString( CS_ROUNDSCORES1 ) );
			cg.teamWonRounds[0] = atoi( CG_ConfigString( CS_ROUNDSCORES2 ) );

			if( cg.teamWonRounds[1] & (1 << i) ) {
				shader = bg_axispin;
			} else if( cg.teamWonRounds[0] & (1 << i) ) {
				shader = bg_alliedpin;
			} else {
				shader = bg_neutralpin;
			}

			px = ( cgs.campaignData.arenas[i].mappos[0] / 1024.f ) * 440.f;
			py = ( cgs.campaignData.arenas[i].mappos[1] / 1024.f ) * 480.f;

			CG_LoadPanel_DrawPin( cgs.campaignData.arenas[i].longname, px, py, 0.22f, 0.25f, shader, 16.f, 16.f );
		}
	}
}
