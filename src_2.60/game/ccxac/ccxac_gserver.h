#ifndef CCXAC_GSERVER_H
#define CCXAC_GSERVER_H

/* Entrees C du serveur CCxAC (appelees depuis g_main.c, g_client.c, g_svcmds.c). */

#ifdef __cplusplus
extern "C" {
#endif

void CCxAC_ServerInit(void);
void CCxAC_ServerShutdown(void);
void CCxAC_ServerReset(void);
void CCxAC_ServerFrame(void);
void CCxAC_ServerClientConnect(int clientNum);
void CCxAC_ServerClientBegin(int clientNum);
void CCxAC_ServerClientDisconnect(int clientNum);
void CCxAC_ServerUsercmd(int clientNum, unsigned int flags);
void CCxAC_ServerMessage(int clientNum, const char *buf, int buflen);
int  CCxAC_ServerConsoleCommand(const char *line);

#ifdef __cplusplus
}
#endif

#endif /* CCXAC_GSERVER_H */
