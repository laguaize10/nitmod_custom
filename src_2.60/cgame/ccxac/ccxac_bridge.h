#ifndef CCXAC_BRIDGE_H
#define CCXAC_BRIDGE_H

/* Pont C <-> C++ du client CCxAC : les .cpp n'incluent jamais cg_local.h. */

#ifdef __cplusplus
extern "C" {
#endif

int  CCxAC_Milliseconds(void);
int  CCxAC_GameTime(void);
int  CCxAC_ClientNum(void);
void CCxAC_Print(const char *text);
void CCxAC_SendMessage(char *buf, int length);
int  CCxAC_MessageStatus(void);
void CCxAC_CvarGet(const char *name, char *buffer, int size);
void CCxAC_CvarSet(const char *name, const char *value);
void CCxAC_ForceFbo0Register(void);
int  CCxAC_ForceFbo0Value(void);
void CCxAC_ConsoleCommand(const char *command);
void CCxAC_ScreenSize(int *width, int *height);
int  CCxAC_AntiTamperAllowed(void);

#ifdef __cplusplus
}
#endif

#endif /* CCXAC_BRIDGE_H */
