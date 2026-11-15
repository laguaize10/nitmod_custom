#include "cg_local.h"
#include "cg_nitmod_config.h"
#include "cg_nitmod_debug.h"
#include "ccxac/ccxac_bridge.h"

/* Pont C du client CCxAC : seul fichier CCxAC qui voit cg_local.h. */

static vmCvar_t ccxacForceFbo0;

int CCxAC_Milliseconds(void) { return trap_Milliseconds(); }

int CCxAC_GameTime(void) { return cg.time; }
int CCxAC_ClientNum(void) { return cg.clientNum; }

void CCxAC_Print(const char *text) { CG_Printf("%s", text); }

void CCxAC_SendMessage(char *buf, int length) { trap_SendMessage(buf, length); }
int CCxAC_MessageStatus(void) { return (int)trap_MessageStatus(); }

void CCxAC_CvarGet(const char *name, char *buffer, int size) {
    trap_Cvar_VariableStringBuffer(name, buffer, size);
}

void CCxAC_CvarSet(const char *name, const char *value) {
    trap_Cvar_Set(name, value);
}

void CCxAC_ForceFbo0Register(void) {
    trap_Cvar_Register(&ccxacForceFbo0, "n_CCxAC_ForceFbo0", "1", CVAR_ARCHIVE);
}

int CCxAC_ForceFbo0Value(void) { return ccxacForceFbo0.integer; }

void CCxAC_ConsoleCommand(const char *command) {
    trap_SendConsoleCommand(command);
}

void CCxAC_ScreenSize(int *width, int *height) {
    glconfig_t config;
    trap_GetGlconfig(&config);
    *width = config.vidWidth;
    *height = config.vidHeight;
}

int CCxAC_AntiTamperAllowed(void) {
    return (!cgs.initing && cg.snap != NULL && !cg.demoPlayback && !demo_wallHack.integer) ? 1 : 0;
}
