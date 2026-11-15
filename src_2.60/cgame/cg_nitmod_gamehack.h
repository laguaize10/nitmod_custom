#ifndef CG_NITMOD_GAMEHACK_H
#define CG_NITMOD_GAMEHACK_H
void CG_NITMOD_GamehackReset(void);
void CG_NITMOD_GamehackAfterRender(const refEntity_t *entity,int before);
void CG_NITMOD_GamehackAfterPlayerRender(const refEntity_t *entity,int before);
int CG_NITMOD_GamehackUsercmdFlags(int menuFlags);
#endif
