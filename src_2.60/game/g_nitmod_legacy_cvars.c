#include "g_local.h"
#include "g_nitmod_legacy_cvars.h"
#include "g_nitmod_config.h"
#include "nitmod_build.h"
typedef struct {
	vmCvar_t value;
	const char *name, *defaultValue;
	int flags;
	int modificationCount;
} nitmodLegacyCvar_t;
/* Original qagame gameCvarTable 0x2a7e20: gameplay/progression batch. */
static nitmodLegacyCvar_t legacyGameplayCvars[] = {
	{{0},"n_globalStatsBridge","",0},
	{{0},"g_playDead","1",0}, {{0},"g_classChange","0",0},
	{{0},"g_privateMessages","1",0}, {{0},"g_fieldOps","0",0},
	{{0},"g_teamChangeKills","1",0}, {{0},"g_defaultMute","3600",0},
	{{0},"g_voting","1",0}, {{0},"g_maxWarp","4",0}, {{0},"g_antiwarp","1",0},
	{{0},"g_fear","2000",0}, {{0},"g_shortcuts","1",0},
	{{0},"g_XPDecay","0",0}, {{0},"g_XPDecayRate","0.0",0},
	{{0},"g_XPDecayFloor","0",0}, {{0},"g_maxXP","-1",0}, {{0},"g_slashKill","0",0},
	{{0},"skill_soldier","20 50 90 140 200",0}, {{0},"skill_medic","20 50 90 140 200",0},
	{{0},"skill_engineer","20 50 90 140 200",0}, {{0},"skill_fieldops","20 50 90 140 200",0},
	{{0},"skill_covertops","20 50 90 140 200",0}, {{0},"skill_battlesense","20 50 90 140 200",0},
	{{0},"skill_lightweapons","20 50 90 140 200",0},
	{{0},"g_truePing","0",0}, {{0},"g_skipCorrection","1",0},
	{{0},"g_teamDamageRestriction","0",0}, {{0},"g_minHits","6",0},
	{{0},"g_autoTempBan","0",0}, {{0},"g_autoTempBanTime","1800",0},
	{{0},"g_drawAttackerHP","1",0}, {{0},"g_msgs","0",0}, {{0},"g_msgpos","0",0},
	{{0},"team_airstrikeTime","10",0}, {{0},"team_artyTime","10",0},
	{{0},"g_constructiblexpsharing","0",0}, {{0},"g_asblock","0",0},
	{{0},"gametime","16:23:19",64}, {{0},"g_reset","0",64},
	{{0},"g_countryflags","0",33}, {{0},"g_logCrash","crash.log",1},
	{{0},"campaign_maps","",64},
	{{0},"g_logAdmin","",0}, {{0},"g_customConfig","",0},
	{{0},"g_debugHitboxes","0",0}, {{0},"g_debugPlayerHitboxes","0",0},
	{{0},"g_mapScriptDirectory","",0}, {{0},"g_campaignFile","",0},
	{{0},"g_censor","",0}, {{0},"g_censorNames","",0},
	{{0},"g_censorPenalty","1",0}, {{0},"g_censorMuteTime","0",0},
	{{0},"mod_version","custom.1.0.0",68},
	{{0},"mod_build",NITMOD_BUILD_STRING,68},
	{{0},"g_maxLevelLightWeapons","6",0}, {{0},"g_maxLevelBattleSense","6",0},
	{{0},"g_maxLevelSoldier","6",0}, {{0},"g_maxLevelMedic","6",0},
	{{0},"g_maxLevelEngineer","6",0}, {{0},"g_maxLevelFieldOp","6",0},
	{{0},"g_maxLevelCovertOp","6",0}, {{0},"g_weaponItems","1",0},
	{{0},"g_rockets","0",0}, {{0},"g_skills","0",0}, {{0},"g_missileCams","0",0},
	{{0},"g_throwDistance","75",0}, {{0},"g_realHead","1",0},
	{{0},"g_missileSpeed","0",0}, {{0},"g_missileHealth","5",0},
	{{0},"g_mortarBBox","0",0},
	{{0},"g_TDMScore","500",0}, {{0},"g_flushItems","1",0},
	{{0},"g_multikillTime","2000",0}, {{0},"g_headshot","0",0},
	{{0},"g_announcer","127",0},
	{{0},"g_weaponScriptsDir","",0}, {{0},"g_missileGravity","0",0},
	{{0},"g_fixedphysics","0",5}, {{0},"g_fixedphysicsfps","125",5},
	{{0},"g_adrenaline","0",0},
	{{0},"g_adrenClasses","2",0},
	{{0},"omnibot_path","",1025}, {{0},"omnibot_enable","0",9217},
	{{0},"omnibot_playing","0",8256}, {{0},"ip_max_clients","3",0},
	{{0},"g_floodprotect","1",0}, {{0},"g_floodthreshold","6",0},
	{{0},"g_floodWait","1000",0}, {{0},"lua_modules","",0},
	{{0},"lua_allowedModules","",0}, {{0},"g_noCharge","0",0},
	{{0},"g_instantSpawn","0",0}, {{0},"g_revenge","0",0},
	{{0},"g_autoQuitDelay","0",0}, {{0},"g_realBody","0",0},
	{{0},"g_dropObj","0",0}, {{0},"g_secureShrubPassword","",0},
	{{0},"g_GUIDChecks","1",0}, {{0},"g_IPChecks","1",0},
	{{0},"shoutcastPassword","",0}, {{0},"g_ettv_flags","3",0},
	{{0},"g_DMFragLimit","25",0}, {{0},"g_TDMOptions","0",0},
	{{0},"g_TDMObjBonus","100",0}, {{0},"g_misc","0",0},
	{{0},"team_maxTripmines","5",0}, {{0},"g_teamChangeDelay","0",0},
	{{0},"n_SQLiteDBPath","",0}, {{0},"n_userMail","1",0},
	{{0},"n_proneDelay","0",0}, {{0},"n_mapRecords","1",0},
	{{0},"n_allowDropWeapon","0",0}, {{0},"n_UserDBSync","0",0},
	{{0},"n_sniperWarOptions","7",0}, {{0},"n_dynamiteTimer","30000",0},
	{{0},"g_hitboxes","0",0}, {{0},"n_tripmineTimeout","1",1},
	{{0},"sv_CCxAC","0",1100},
	{{0},"n_CCxAC","1",33}, {{0},"n_CCxAC_ModuleScan","1",1},
        {{0},"n_CCxAC_AntiTamper","1",1}, {{0},"n_CCxAC_AutoBan","0",1},
        {{0},"n_CCxAC_AutoKick","0",1}, {{0},"n_CCxAC_Require","0",1},
        {{0},"n_CCxAC_ScreenshotQuality","85",1}, {{0},"n_CCxAC_CvarScan","0",1},
        {{0},"n_CCxAC_CvarScanWait","10000",1}, {{0},"n_CCxAC_CvarScanDelay","750",1},
        {{0},"n_CCxAC_CvarScanInterval","300000",1}, {{0},"n_CCxAC_CvarScanMaxWarnings","1",1},
        {{0},"n_CCxAC_CheckClientBinary","0",1}, {{0},"n_CCxAC_HeartbeatTimeout","60000",1}, {{0},"n_CCxAC_HeartbeatAdminExempt","1",1},
        {{0},"n_CCxAC_LogFile","CCxAC/CCxAC_Violations.log",1},
        {{0},"n_CCxAC_CvarFile","CCxAC/ccxac_cvars.cfg",1}, {{0},"n_CCxAC_CheatFile","CCxAC/ccxac_cheats.cfg",1},
        {{0},"n_CCxAC_Md5File","CCxAC/ccxac_md5.cfg",1},
        {{0},"n_CCxAC_ForceCvarFile","CCxAC/ccxac_forcecvar.cfg",1},
        {{0},"n_crazyGravity","0",1}, {{0},"n_crazyGravityMin","50",1},
	{{0},"n_crazyGravityMax","1000",1}, {{0},"n_crazyGravityInterval","30000",1},
	{{0},"n_minNameLength","0",1}, {{0},"n_reviveSpreeOptions","1",1},
	{{0},"n_multiReviveTime","2000",1}, {{0},"n_LogCurrentTime","0",1},
	{{0},"n_crouchStandDelay","0",1}, {{0},"n_standCrouchDelay","0",1},
	{{0},"n_tankMountDelay","0",1}, {{0},"n_noSkillUpgrades","0",1},
	{{0},"n_killAssistances","1",1}, {{0},"n_greetingPos","0",1},
	{{0},"n_voteMaxTimelimit","0",1}, {{0},"g_artilleryHints","1",1},
		{{0},"g_vpnBlockerEnabled","0",1},
	{{0},"g_vpnBlockerApiKey1","",1},
	{{0},"g_vpnBlockerApiKey2","",1},
	{{0},"g_vpnBlockerMaxLevel","0",1},
	{{0},"g_vpnBlockerBanMessageVPN","VPN/proxy connections are not allowed on this server.",1},
	{{0},"g_vpnBlockerDBPath","vpnblocker.sqlite",1},
	{{0},"g_vpnBlockerBanMessageBlacklist","",1},
	{{0},"g_botFlagAxis","-1",1}, {{0},"g_botFlagAllies","-1",1},
	{{0},"humans","0",9280}
};

static qboolean G_NITMOD_LegacyCvarPublishesSnapshot(const char *name) {
	static const char *published[] = {
		"g_missileCams", "g_misc", "n_proneDelay", "n_dynamiteTimer",
		"n_crouchStandDelay", "n_standCrouchDelay", "g_adrenaline",
		"g_skills", "g_TDMOptions"
	};
	unsigned int i;
	for(i = 0; i < sizeof(published) / sizeof(published[0]); ++i)
		if(!Q_stricmp(name, published[i])) return qtrue;
	return qfalse;
}

static qboolean luaConfigurationChanged;
qboolean G_NITMOD_ConsumeLuaConfigurationChange(void) {
    qboolean changed=luaConfigurationChanged;
    luaConfigurationChanged=qfalse;
    return changed;
}
extern vmCvar_t n_SQLiteDBPath, n_userMail, n_mapRecords, n_UserDBSync;
void G_NITMOD_RegisterLegacyGameplayCvars(void) {
	unsigned int i;
    luaConfigurationChanged=qfalse;
	for(i=0;i<sizeof(legacyGameplayCvars)/sizeof(*legacyGameplayCvars);++i) {
		trap_Cvar_Register(&legacyGameplayCvars[i].value,legacyGameplayCvars[i].name,legacyGameplayCvars[i].defaultValue,legacyGameplayCvars[i].flags);
		legacyGameplayCvars[i].modificationCount = legacyGameplayCvars[i].value.modificationCount;
		/* Part of the original single cvar table: counted with the rest. */
		if(G_NITMOD_CountCvar(legacyGameplayCvars[i].name)) nitmodCvarCount++;
	}
	trap_Cvar_Register(&n_SQLiteDBPath,"n_SQLiteDBPath","",0);
	trap_Cvar_Register(&n_userMail,"n_userMail","1",0);
	trap_Cvar_Register(&n_mapRecords,"n_mapRecords","1",0);
	trap_Cvar_Register(&n_UserDBSync,"n_UserDBSync","0",0);
}
qboolean G_NITMOD_UpdateLegacyGameplayCvars(void) {
	unsigned int i;
	qboolean changed = qfalse;
	for(i=0;i<sizeof(legacyGameplayCvars)/sizeof(*legacyGameplayCvars);++i) {
		trap_Cvar_Update(&legacyGameplayCvars[i].value);
		if(legacyGameplayCvars[i].modificationCount != legacyGameplayCvars[i].value.modificationCount) {
			legacyGameplayCvars[i].modificationCount = legacyGameplayCvars[i].value.modificationCount;
			if(!Q_stricmp(legacyGameplayCvars[i].name,"g_TDMScore")) nitmod_SendTDMScoreLimit(-1);
            if(!Q_stricmp(legacyGameplayCvars[i].name,"lua_modules") ||
               !Q_stricmp(legacyGameplayCvars[i].name,"lua_allowedModules")) luaConfigurationChanged=qtrue;
			if(G_NITMOD_LegacyCvarPublishesSnapshot(legacyGameplayCvars[i].name))
				changed = qtrue;
		}
	}
	trap_Cvar_Update(&n_SQLiteDBPath);
	trap_Cvar_Update(&n_userMail);
	trap_Cvar_Update(&n_mapRecords);
	trap_Cvar_Update(&n_UserDBSync);
	return changed;
}
int G_NITMOD_LegacyCvarInteger(const char *name,int fallback) {
	unsigned int i; if(!name||!*name)return fallback;
	for(i=0;i<sizeof(legacyGameplayCvars)/sizeof(*legacyGameplayCvars);++i) if(!Q_stricmp(name,legacyGameplayCvars[i].name))return legacyGameplayCvars[i].value.integer;
	return fallback;
}
float G_NITMOD_LegacyCvarValue(const char *name,float fallback) {
	unsigned int i; if(!name||!*name)return fallback;
	for(i=0;i<sizeof(legacyGameplayCvars)/sizeof(*legacyGameplayCvars);++i) if(!Q_stricmp(name,legacyGameplayCvars[i].name))return legacyGameplayCvars[i].value.value;
	return fallback;
}
void G_NITMOD_LegacyCvarString(const char *name,char *buffer,int bufferSize,const char *fallback) {
	unsigned int i;
	if(!buffer || bufferSize <= 0) return;
	for(i=0;i<sizeof(legacyGameplayCvars)/sizeof(*legacyGameplayCvars);++i) {
		if(name && !Q_stricmp(name,legacyGameplayCvars[i].name)) {
			Q_strncpyz(buffer,legacyGameplayCvars[i].value.string,bufferSize);
			return;
		}
	}
	Q_strncpyz(buffer,fallback ? fallback : "",bufferSize);
}

/* Original dictionaries use 50 entries of 20 bytes and strtok(" ,").
 * Normalize only the candidate: an unmatched message keeps its case/colors.
 * G_CensorText (qagame ELF 0x51560) walks text positions before dictionary
 * entries, advancing after a match; restarting every word changes overlaps. */
qboolean G_NITMOD_CensorText(const char *cvarName,char *text,int textSize) {
	char list[MAX_CVAR_VALUE_STRING], words[50][20];
	char normalized[MAX_STRING_CHARS];
	char *cursor, *start, *scan;
	int count = 0, length, i, capacity;
	qboolean matched = qfalse, matchedLast;

	if(!text || textSize <= 0) return qfalse;
	G_NITMOD_LegacyCvarString(cvarName,list,sizeof(list),"");
	cursor = list;
	while(*cursor && count < 50) {
		while(*cursor == ',' || *cursor == ' ') cursor++;
		start = cursor;
		while(*cursor && *cursor != ',' && *cursor != ' ') cursor++;
		length = cursor - start;
		if(length > 0) {
			if(length > 19) length = 19;
			memcpy(words[count],start,length);
			words[count++][length] = '\0';
		}
	}
	if(!count) return qfalse;
	capacity = textSize < (int)sizeof(normalized) ? textSize : sizeof(normalized);
	Q_strncpyz(normalized,text,capacity);
	SanitizeString(normalized,normalized,qtrue);
	for(scan = normalized; *scan; ) {
		matchedLast = qfalse;
		for(i = 0; i < count && *scan; i++) {
			length = strlen(words[i]);
			if(!Q_stricmpn(scan,words[i],length)) {
				memset(scan,'*',length);
				scan += length;
				matched = qtrue;
				if(i == count - 1) matchedLast = qtrue;
			}
		}
		/* Keep the original search order, but never walk beyond the NUL. */
		if(*scan && !matchedLast) scan++;
	}
	if(matched) Q_strncpyz(text,normalized,textSize);
	return matched;
}
