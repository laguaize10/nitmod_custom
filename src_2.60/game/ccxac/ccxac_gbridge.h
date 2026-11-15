#ifndef CCXAC_GBRIDGE_H
#define CCXAC_GBRIDGE_H

/* Pont C <-> C++ du serveur CCxAC : les .cpp n'incluent jamais g_local.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* Temps et clients */
int  CCxAC_GMilliseconds(void);
int  CCxAC_GGameTime(void);
int  CCxAC_GMaxClients(void);
int  CCxAC_GClientConnected(int clientNum);
int  CCxAC_GClientIsBot(int clientNum);
int  CCxAC_GFindSpectator(int botNum);
void CCxAC_GClientName(int clientNum, char *buf, int size);
void CCxAC_GClientGuid(int clientNum, char *buf, int size);
void CCxAC_GClientIp(int clientNum, char *buf, int size);
void CCxAC_GClientMac(int clientNum, char *buf, int size);
void CCxAC_GClientInfoValue(int clientNum, const char *key, char *buf, int size);

/* Canal binaire (serveur -> client) */
void CCxAC_GSendMessage(int clientNum, const char *data, int len);
int  CCxAC_GMessageStatus(int clientNum);

/* Sanctions */
void CCxAC_GKick(int clientNum, const char *reason);
int  CCxAC_GBan(int clientNum, const char *guid, const char *reason); /* 1 = ban soumis (drop par callback), 0 = echec ; refuse si le compte du slot n'a plus ce guid */

/* Fichiers (chemins relatifs au dossier du mod) */
int  CCxAC_GFileRead(const char *path, char *buf, int size);
int  CCxAC_GFileWrite(const char *path, const char *data, int len);
int  CCxAC_GFileAppend(const char *path, const char *data, int len);

/* Cvars */
void CCxAC_GCvarGet(const char *name, char *buf, int size);
void CCxAC_GCvarSet(const char *name, const char *value);
int  CCxAC_GCreateDirectories(void);

/* Affichage, alertes, journal */
void CCxAC_GPrint(const char *msg);
void CCxAC_GPrintClient(int clientNum, const char *msg);
void CCxAC_GAlertAdmins(const char *msg);
int  CCxAC_GIsAdmin(int clientNum);
void CCxAC_GLog(const char *line);

#ifdef __cplusplus
}
#endif

#endif /* CCXAC_GBRIDGE_H */
