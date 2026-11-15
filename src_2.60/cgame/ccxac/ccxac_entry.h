#ifndef CCXAC_ENTRY_H
#define CCXAC_ENTRY_H
/* Points d entree C du client CCxAC, appeles par cgame. */
#ifdef __cplusplus
extern "C" {
#endif
void CCxAC_ClientInit(void);
void CCxAC_ClientShutdown(void);
void CCxAC_ClientFrame(void);
void CCxAC_ClientMessage(const char *buf, int buflen);
#ifdef __cplusplus
}
#endif
#endif
