/*
 * vpnguard/vpn_bridge.h
 *
 * Unique frontiere entre le moteur de jeu (C, g_local.h) et le module de
 * filtrage VPN (C90, sans dependance au jeu).
 *
 * Toutes les fonctions de ce fichier sont appelees depuis le thread moteur,
 * sauf mention contraire. Aucun appelant ne doit bloquer sur le reseau.
 */
#ifndef VPNGUARD_BRIDGE_H
#define VPNGUARD_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------
 * Fournies par le jeu : game/g_vpn_bridge.c
 * ---------------------------------------------------------------------- */

/* Horloge monotone du serveur, en millisecondes (bouclage autorise). */
int  VPN_GMilliseconds(void);

/* Nombre de slots clients du serveur (borne haute des tables internes). */
int  VPN_GMaxClients(void);

/* Etat du slot : 0 = libre/deconnecte, 1 = bot, 2 = en connexion,
 * 3 = entierement connecte. */
int  VPN_GClientState(int clientNum);

/* Adresse brute telle que publiee dans le userinfo ("ip", port eventuel).
 * Retourne 1 si une valeur non vide a ete copiee, 0 sinon. */
int  VPN_GClientIp(int clientNum, char *buf, int size);

/* Identite confirmee par la base de comptes : NGUID et niveau admin.
 * Retourne 1 si un NGUID non vide a ete copie, 0 sinon. */
int  VPN_GClientIdentity(int clientNum, char *guid, int size, int *level);

/* Rejet du client avec la raison affichee ; ne cree aucun ban. */
void VPN_GDrop(int clientNum, const char *reason);

/* Journal serveur (console + log de jeu). */
void VPN_GPrint(const char *msg);

/* Reponse a un demandeur ; clientNum < 0 = console serveur. */
void VPN_GReply(int clientNum, const char *msg);

/* Permission admin nommee (systeme admin du mod) pour ce client. */
int  VPN_GAdminAllowed(int clientNum, const char *command);

/* Lecture/ecriture d'une cvar par son nom. */
void VPN_GCvarString(const char *name, char *buf, int size);
void VPN_GCvarSet(const char *name, const char *value);

/* Cible unique (nom ou numero de slot), -1 si absente ou ambigue. */
int  VPN_GResolveTarget(const char *text);

/* Nom courant du joueur du slot. */
void VPN_GClientName(int clientNum, char *buf, int size);

/* ------------------------------------------------------------------------
 * Fournies par vpnguard : vpn_core.c (cycle de vie) et vpn_cmd.c (admin)
 * ---------------------------------------------------------------------- */

void VPN_Init(void);
void VPN_Shutdown(void);
void VPN_Frame(void);
void VPN_ClientConnect(int clientNum, const char *ip, int isBot);
void VPN_ClientDisconnect(int clientNum);

/* Commandes admin. Retourne 1 si la commande est connue et traitee,
 * 0 si le nom ne fait pas partie de ce module.
 * argv[0] = nom de la commande, argv[1..argc-1] = parametres. */
int  VPN_Command(int clientNum, const char *name, int argc, const char *const *argv);

#ifdef __cplusplus
}
#endif

#endif /* VPNGUARD_BRIDGE_H */
