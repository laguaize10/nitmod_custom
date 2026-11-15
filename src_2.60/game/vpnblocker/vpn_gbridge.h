#ifndef VPN_GBRIDGE_H
#define VPN_GBRIDGE_H

/* Pont C <-> C++ du module vpnblocker : les .cpp n'incluent jamais g_local.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* Implemente dans g_nitmod_vpn.c (cote jeu) */
int  VPN_GMilliseconds(void);
int  VPN_GMaxClients(void);
/* 0 = libre ou deconnecte, 1 = bot, 2 = en connexion, 3 = connecte */
int  VPN_GClientState(int clientNum);
/* IP brute du userinfo (avec port eventuel). 1 = trouvee */
int  VPN_GClientIp(int clientNum, char *buf, int size);
/* NGUID confirme et niveau admin du compte. 1 = identite confirmee */
int  VPN_GClientIdentity(int clientNum, char *guid, int size, int *level);
void VPN_GDrop(int clientNum, const char *reason);
void VPN_GPrint(const char *msg);
/* clientNum < 0 : console serveur */
void VPN_GReply(int clientNum, const char *msg);
int  VPN_GAdminAllowed(int clientNum, const char *command);
void VPN_GCvarString(const char *name, char *buf, int size);
void VPN_GCvarSet(const char *name, const char *value);
/* Cible unique (nom ou numero) ou -1 */
int  VPN_GResolveTarget(const char *text);
void VPN_GClientName(int clientNum, char *buf, int size);

/* Implemente dans vpn_globals.cpp (appele par le jeu) */
void VPN_Init(void);
void VPN_Shutdown(void);
void VPN_Frame(void);
void VPN_ClientConnect(int clientNum, const char *ip, int isBot);
void VPN_ClientDisconnect(int clientNum);

/* Commandes admin : 1 = commande traitee, 0 = inconnue. argv[0] = commande, argv[1..] = parametres */
int  VPN_Command(int clientNum, const char *name, int argc, const char *const *argv);

#ifdef __cplusplus
}
#endif

#endif /* VPN_GBRIDGE_H */
