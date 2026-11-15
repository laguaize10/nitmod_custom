#include "cg_local.h"
#include "cg_nitmod_config.h"
#include "cg_nitmod_debug.h"
#include "cg_nitmod_gamehack.h"

/* Original cgs+0x204195c/60 and +0x2041984/88. These checks observe real
 * render submissions; they do not infer cheating from a cvar or checksum. */
static unsigned int gamehackFlags;
static int gamehackRenderCalls;
static int gamehackNextReport;
static qboolean gamehackDetected;
void CG_NITMOD_GamehackReset(void) {
    gamehackFlags=0; gamehackRenderCalls=0; gamehackNextReport=0; gamehackDetected=qfalse;
}
static void SetGamehack(void) { gamehackFlags|=0x20; gamehackDetected=qtrue; }
void CG_NITMOD_GamehackAfterRender(const refEntity_t *entity,int before) {
    if(!entity || gamehackDetected || !NITMOD_UsesNitmodHud()) return;
    /* trap_R_AddRefEntityToScene ELF0xb61d0: the first 501 submissions
     * advance the counter without checking mutations. */
    if(gamehackRenderCalls>500 && entity->renderfx!=before) SetGamehack();
    else if(gamehackRenderCalls<2147483647) ++gamehackRenderCalls;
}
void CG_NITMOD_GamehackAfterPlayerRender(const refEntity_t *entity,int before) {
    if(!entity || gamehackDetected || !NITMOD_UsesNitmodHud() || cg.demoPlayback || demo_wallHack.integer) return;
    /* CG_Player 0x96680..0x96738 / 0x97963: head renderfx before/after
     * CG_AddRefEntityWithPowerups, including an already-set DEPTHHACK. */
    if(entity->renderfx!=before || (before&RF_DEPTHHACK)) SetGamehack();
}
int CG_NITMOD_GamehackUsercmdFlags(int menuFlags) {
    if(NITMOD_UsesNitmodHud() && (gamehackNextReport==-1 || gamehackNextReport<cg.time)) {
        gamehackNextReport=(int)((unsigned int)cg.time+10000U);
        return menuFlags|(int)gamehackFlags;
    }
    return menuFlags;
}

