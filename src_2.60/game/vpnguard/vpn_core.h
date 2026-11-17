/*
 * vpnguard/vpn_core.h
 *
 * API interne du coeur VPN : etat administratif, re-evaluation d'un joueur,
 * rechargement de la politique et verification informative d'une adresse.
 *
 * C90 strict : commentaires uniquement, pas de bool, pas de stdint.h, pas de
 * snprintf. Les durees sont des unsigned long en millisecondes et doivent
 * etre comparees en arithmetique non signee via VpnUtil_MonotonicMs().
 *
 * Thread : les cinq fonctions de ce header sont appelees depuis le thread
 * moteur uniquement. Aucune n'attend une reponse HTTP. Certaines peuvent
 * bloquer brievement sur SQLite lors d'un changement de chemin de base, comme
 * l'ancien module. Le worker reseau ne voit que les copies transmises a
 * VpnNet_Submit() ; il ne lit jamais l'etat du coeur.
 *
 * Aucune cle API n'est exposee par ce header ni stockee dans VpnCoreStatus.
 * Les cles sont lues depuis les cvars par VpnCore_Configure(), puis copiees
 * par VpnNet_Submit(). Elles ne figurent dans aucun message public.
 *
 * Les types VpnVerdict et VpnDbCounts viennent respectivement de vpn_json.h
 * et vpn_db.h. Ce header ne les redefinit pas.
 */
#ifndef VPNGUARD_CORE_H
#define VPNGUARD_CORE_H

#include "vpn_db.h"
#include "vpn_json.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------
 * Limites et delais historiques
 * ---------------------------------------------------------------------- */

/* Borne historique des tables par slot. VPN_GMaxClients() est plafonnee a
 * cette valeur pour les boucles du coeur. */
#define VPN_CORE_MAX_SLOTS 64

/* Taille des tampons de lecture des cvars, identique a l'ancien module. */
#define VPN_CORE_CVAR_MAX 512

/* Taille minimale garantissant une copie complete d'un message d'erreur.
 * Tous les messages publics du coeur font moins de 128 octets. */
#define VPN_CORE_ERROR_MAX 128

/* Delai de grace avant qu'un joueur confirme puisse etre deconnecte pour un
 * verdict positif. */
#define VPN_CORE_AUTH_GRACE_MS 15000UL

/* Delai d'expiration d'une verification informative !vpn-check. */
#define VPN_CORE_INSPECTION_TIMEOUT_MS 30000UL

/* Intervalle de relecture des cvars par VPN_Frame(). */
#define VPN_CORE_CONFIGURE_INTERVAL_MS 250UL

/* Delai avant de retenter une soumission refusee par la file du worker. */
#define VPN_CORE_RETRY_MS 1000UL

/* Une inspection par joueur, plus une pour la console serveur. */
#define VPN_CORE_INSPECTION_SLOTS (VPN_CORE_MAX_SLOTS + 1)

/* ------------------------------------------------------------------------
 * Etat administratif
 * ---------------------------------------------------------------------- */

/*
 * Copie de l'etat affiche par !vpn status. Aucune cle API, aucun chemin
 * physique, aucun detail SQLite. databaseError contient uniquement un
 * message public, jamais un chemin ni un detail SQLite.
 *
 * databaseError est le dernier message public d'echec de la base.
 * Cycle de vie :
 *   - ecrit par VpnCore_Configure() quand la resolution du chemin echoue ou
 *     quand VpnDb_Open() echoue ;
 *   - ecrit par VpnCore_ReloadPolicy() quand VpnDb_Reload() echoue ;
 *   - efface lors d'une (re)configuration du chemin de base : changement de
 *     cvar, ou reconfiguration forcee par VpnCore_ReloadPolicy() quand la base
 *     est indisponible (avant la nouvelle ouverture) ;
 *   - efface apres un VpnDb_Reload() reussi et a la fermeture du module
 *     (VPN_Shutdown) ;
 *   - non efface par un simple VpnCore_Status() ; une (re)configuration
 *     detectee par VpnCore_Configure() peut toutefois le reinitialiser.
 * Le message "VPN policy database is disabled." n'y est pas copie : il n'est
 * renvoye par VpnCore_ReloadPolicy() que si databaseError est vide.
 *
 * Les champs provider1/provider2 valent 1 si la cvar correspondante contient
 * une cle exploitable : longueur 1 a VPNNET_KEY_MAX octets (vpn_net.h). Une
 * cle NULL, vide ou plus longue est traitee comme absente, exactement comme
 * VpnNet_Submit(). Une cle trop longue n'est donc jamais comptee comme
 * "fournisseur configure".
 *
 * available vaut 1 si le worker a demarre (VpnNet_Start), pas si le
 * transport HTTPS est pret. Un transport indisponible reste signale par les
 * diagnostics des requetes, comme dans l'ancien module.
 *
 * maxLevel est le niveau d'exemption : un joueur est exempt si son niveau
 * admin est strictement superieur a maxLevel, ou si son NGUID est dans la
 * liste native. maxLevel est borne a 0 minimum.
 *
 * Les compteurs sont recalcules a chaque appel sur les slots
 * 0..min(VPN_GMaxClients(), VPN_CORE_MAX_SLOTS)-1 :
 *   - skipped : bot, slot sans adresse (y compris en connexion), adresse
 *     non publique ;
 *   - exempt : niveau admin ou NGUID whitelist, meme si le blocage est off ;
 *   - queued : requete encore en attente du worker ;
 *   - blocked : verdict Blocked, y compris une regle blacklist locale ;
 *   - allowed : verdict Allowed, y compris une regle whitelist locale ;
 *   - unavailable : verdict Unknown ou aucune reponse exploitable.
 * Un joueur exempt est compte dans exempt, pas dans allowed. Une decision
 * locale est deja "done" : elle n'incremente pas queued. Quand enabled=0,
 * les joueurs non exempts avec une adresse ne sont comptes dans aucun des
 * quatre compteurs queued/allowed/blocked/unavailable.
 */
typedef struct {
    int enabled;        /* g_vpnGuardEnabled > 0 */
    int available;      /* worker demarre */
    int provider1;      /* cle vpnapi.io exploitable */
    int provider2;      /* cle ipapi.is exploitable */
    int maxLevel;       /* g_vpnGuardMaxLevel, borne a >= 0 */
    int queued;         /* requetes en attente */
    int allowed;        /* verdict Allowed */
    int blocked;        /* verdict Blocked */
    int unavailable;    /* verdict Unknown / aucune reponse */
    int exempt;         /* niveau admin ou NGUID whitelist */
    int skipped;        /* bot, connexion, adresse absente/non publique */
    VpnDbCounts db;     /* available, whitelist, blacklist, guids, legacy */
    char databaseError[VPN_CORE_ERROR_MAX]; /* dernier echec public; vide si aucun */
} VpnCoreStatus;

/*
 * Resultat de VpnCore_Recheck(). La couche commande traduit chaque valeur en
 * message admin ; le coeur ne produit aucun texte pour ce resultat.
 */
typedef enum {
    VPN_CORE_RECHECK_QUEUED = 0,       /* accepte : regle locale ou file */
    VPN_CORE_RECHECK_DISABLED = 1,     /* blocage desactive */
    VPN_CORE_RECHECK_UNAVAILABLE = 2,  /* aucun worker, sans regle locale */
    VPN_CORE_RECHECK_NO_PROVIDER = 3,  /* aucune cle exploitable */
    VPN_CORE_RECHECK_DISCONNECTED = 4, /* slot libre ou en connexion */
    VPN_CORE_RECHECK_SKIPPED = 5,      /* bot ou adresse non publique */
    VPN_CORE_RECHECK_EXEMPT = 6        /* niveau admin ou NGUID whitelist */
} VpnCoreRecheck;

/* ------------------------------------------------------------------------
 * Contrat des tampons d'erreur
 * ----------------------------------------------------------------------
 *
 * Si error != NULL et errorSize > 0, error[0] = 0 a l'entree. En cas
 * d'echec, un seul message public est copie et termine par zero. Tous les
 * messages font moins de VPN_CORE_ERROR_MAX octets : errorSize >=
 * VPN_CORE_ERROR_MAX garantit une copie complete ; une taille plus petite
 * tronque a errorSize-1. Si error est NULL ou errorSize <= 0, aucun message
 * n'est ecrit. En cas de succes, error reste vide.
 *
 * Aucun message ne contient de cle API, de chemin physique ou de detail
 * SQLite interne. databaseError suit le meme contrat : tampon de
 * VPN_CORE_ERROR_MAX octets, termine par zero, vide si aucune erreur.
 */

/* ------------------------------------------------------------------------
 * Correspondance exacte avec !vpn status
 * ----------------------------------------------------------------------
 *
 * Le titre et les sept lignes fixes sont :
 *
 *   ^xVPNGUARD
 *   ^9Enabled: ^7<yes/no>^9; platform available: ^7<yes/no>
 *   ^9Providers: vpnapi.io=^7<yes/no>^9, ipapi.is=^7<yes/no>
 *   ^9Exempt admin levels: above ^7<maxLevel>
 *   ^9Queued: ^7<queued>^9; allowed: ^7<allowed>^9; blocked: ^7<blocked>
 *   ^9Unavailable: ^7<unavailable>^9; exempt: ^7<exempt>^9; bots/local/private: ^7<skipped>
 *   ^9Database: ^7<loaded|unavailable/disabled>^9; IP whitelist: ^7<db.whitelist>^9; IP blacklist: ^7<db.blacklist>
 *   ^9NGUID exceptions: ^7<db.guids>^9; inactive legacy entries: ^7<db.legacyGuids>
 *
 * Si databaseError[0] != '\0', vpn_cmd.c ajoute une huitieme ligne :
 *
 *   ^1<databaseError>\n
 *
 * Cette ligne reprend le message public tel quel, prefixe par ^1, sans
 * prefixe ^9. Elle n'apparait jamais si databaseError est vide.
 *
 * Mapping champ -> ligne :
 *   ligne 1 : enabled, available
 *   ligne 2 : provider1, provider2
 *   ligne 3 : maxLevel
 *   ligne 4 : queued, allowed, blocked
 *   ligne 5 : unavailable, exempt, skipped
 *   ligne 6 : db.available (loaded si 1), db.whitelist, db.blacklist
 *   ligne 7 : db.guids (NGUID natifs 32), db.legacyGuids (40 hex inactifs)
 *   ligne 8 (conditionnelle) : databaseError
 *
 * La ligne 8 reproduit exactement l'ancien comportement. Le message est deja
 * un message public : aucun chemin physique ni detail SQLite n'y est ajoute.
 */

/* ------------------------------------------------------------------------
 * Fonctions
 * ---------------------------------------------------------------------- */

/*
 * Thread moteur uniquement. Retourne une copie de l'etat administratif.
 *
 * Effets : relit les cvars et peut ouvrir la base si le chemin a change (via
 * VpnCore_Configure). Ne consomme aucun resultat du worker et n'appelle
 * jamais VpnNet_Poll().
 *
 * Messages : aucun VPN_GReply. Via VpnCore_Configure, peut journaliser sur
 * VPN_GPrint :
 *   "[vpnGuard] " + <databaseError> + "\n"
 *   "[vpnGuard] Online lookups are unavailable on this server platform.\n"
 *   "[vpnGuard] No API key configured; only local policy rules are active.\n"
 * Le premier n'apparait que si une erreur de chemin/base existe. Les deux
 * suivants seulement si le blocage est actif et que l'etat vient de changer.
 *
 * Le champ databaseError de la copie retournee reflete le dernier echec de
 * base connu. Cette fonction ne l'efface pas directement et ne l'imprime pas
 * elle-meme ; une (re)configuration detectee par VpnCore_Configure() peut le
 * reinitialiser avant la nouvelle ouverture.
 */
VpnCoreStatus VpnCore_Status(void);

/*
 * Thread moteur uniquement. Ecrit g_vpnGuardEnabled a "1" ou "0", puis
 * appelle VpnCore_Configure(). Ne retourne aucune erreur et n'ecrit aucun
 * message de reponse : la couche commande relit VpnCore_Status() et produit
 * le texte admin.
 *
 * Messages : aucun VPN_GReply. Via VpnCore_Configure, memes journaux
 * VPN_GPrint que VpnCore_Status (databaseError, plateforme indisponible,
 * aucune cle) et mise a jour eventuelle de databaseError si le chemin de base
 * change. La couche commande produit ensuite :
 *   "^xvpn: ^9enabled.\n"
 *   "^xvpn: ^9disabled.\n"
 *   "^xvpn: ^9enabled. Online lookups are unavailable on this platform.\n"
 *   "^xvpn: ^9enabled. No API provider is configured; only local policy rules are active.\n"
 */
void VpnCore_SetEnabled(int enabled);

/*
 * Thread moteur uniquement. Re-evalue un slot et retourne la raison du
 * resultat. Ne bloque jamais sur le reseau ; VpnNet_Submit() ne fait que
 * copier la requete et prendre brievement son mutex.
 *
 * Ordre : configure, enabled, etat du slot, adresse canonique, exemption,
 * regle locale, worker/cles, remise a zero du pending, soumission.
 *
 * Un retour QUEUED signifie que la requete a ete acceptee : regle locale
 * appliquee immediatement, requete mise en file, ou nouvelle tentative
 * planifiee si la file du worker est pleine. Si une regle locale existe,
 * rien n'est envoye au worker ; le message admin reste le meme que pour une
 * requete reseau. Une cle trop longue est traitee comme absente et produit
 * NO_PROVIDER, jamais QUEUED.
 *
 * Messages : aucun VPN_GReply. Via VpnCore_Configure, memes journaux
 * VPN_GPrint que VpnCore_Status et mise a jour eventuelle de databaseError si
 * le chemin de base change. La couche commande traduit l'enum :
 *   QUEUED        -> "^xvpn: ^9fresh background check queued for ^7<name>^9.
 *                    A positive result disconnects this player under the
 *                    usual exemption rules.\n"
 *   DISABLED      -> "^1vpn: ^9vpnGuard is disabled. Use !vpn on.\n"
 *   EXEMPT        -> "^1vpn: ^9This player is exempt by admin level or NGUID
 *                    whitelist.\n"
 *   SKIPPED       -> "^1vpn: ^9Bots and local/private/reserved addresses are
 *                    not checked.\n"
 *   UNAVAILABLE   -> "^1vpn: ^9No matching local policy rule or online
 *   NO_PROVIDER      provider is available.\n"
 *   DISCONNECTED  -> "^1vpn: ^9The player cannot currently be checked.\n"
 * Les retours a la ligne des exemples ci-dessus sont uniquement editoriaux :
 * les messages reels sont sur une seule ligne, avec les memes espaces.
 *
 * Pour !vpn check all, la couche commande compte :
 *   QUEUED -> queued
 *   UNAVAILABLE/NO_PROVIDER -> unavailable
 *   tout le reste -> skipped
 * puis affiche :
 *   "<queued> checks queued; <skipped> exempt/bot/local skipped;
 *    <unavailable> without local rule or online provider."
 */
VpnCoreRecheck VpnCore_Recheck(int clientNum);

/*
 * Thread moteur uniquement. Recharge la politique depuis le dernier chemin
 * ouvert. Peut bloquer brievement sur SQLite ; ne touche pas au worker HTTP.
 *
 * Si la base n'est pas disponible, force une reconfiguration (fermeture,
 * relecture du chemin, ouverture) avant de reessayer. En cas d'echec,
 * l'ancienne connexion et l'ancien instantane sont conserves par vpn_db.c.
 *
 * En cas d'echec de VpnDb_Reload(), le message public renvoye par la base est
 * copie dans VpnCoreStatus.databaseError et, si le tampon est fourni, dans
 * error. Un echec d'ouverture ou de resolution de chemin pendant la
 * reconfiguration est copie de la meme facon. En cas de succes,
 * databaseError est efface.
 *
 * Si la base reste indisponible apres la reconfiguration, error recoit
 * databaseError s'il est non vide ; sinon seulement, error recoit
 * "VPN policy database is disabled.". Une erreur d'Open ou de resolution de
 * chemin memorisee est donc prioritaire sur le message "disabled".
 *
 * Retourne 1 et vide error en cas de succes. En cas d'echec, retourne 0 et
 * error recoit, par priorite :
 *   - databaseError s'il est non vide : dernier message public d'Open, de
 *     resolution de chemin ou de Reload ;
 *   - sinon "VPN policy database is disabled." lorsque la base reste
 *     indisponible.
 * Les valeurs possibles de databaseError sont :
 *   "Invalid or inaccessible VPN database path; use a path relative to the
 *    mod directory."
 *   + les messages publics de VpnDb_Open()/VpnDb_Reload() listes dans
 *     vpn_db.h, selon l'etat de la base.
 *
 * Messages : aucun VPN_GReply. Via VpnCore_Configure, memes journaux
 * VPN_GPrint que VpnCore_Status. En cas de succes, la couche commande
 * affiche :
 *   "^xvpn: ^9policy database reloaded; connected players will be
 *    re-evaluated.\n"
 * En cas d'echec, elle affiche :
 *   "^1vpn: ^9<error>\n"
 */
int VpnCore_ReloadPolicy(char *error, int errorSize);

/*
 * Thread moteur uniquement. Verification informative d'une adresse, sans
 * ban et sans deconnexion. requesterSlot < 0 designe la console serveur ;
 * un joueur doit etre connecte (state 3), avoir un NGUID confirme et la
 * permission admin "vpn-check". La console n'a pas besoin de permission.
 *
 * Ne bloque jamais sur le reseau. Une regle locale repond immediatement ;
 * sinon la requete est copiee dans la file du worker. Une seule inspection
 * peut etre en attente par demandeur (la console utilise un slot separe).
 *
 * Ordre : autorisation, enabled, adresse canonique, regle locale,
 * fournisseur disponible, inspection deja en attente, soumission.
 *
 * Via VpnCore_Configure, peut journaliser sur VPN_GPrint les memes messages
 * que VpnCore_Status (databaseError, plateforme indisponible, aucune cle) et
 * mettre a jour databaseError si le chemin de base change.
 *
 * Retourne 1 si la commande est acceptee. Selon le cas, une reponse a deja
 * ete envoyee par VPN_GReply et/ou une inspection est en attente. Retourne 0
 * en cas d'echec, sans reponse de succes, et error recoit alors un des
 * messages suivants :
 *   "Confirmed NGUID and vpn-check permission are required."
 *   "vpnGuard is disabled."
 *   "Use a public numeric IP address; local/private/reserved addresses are
 *    skipped."
 *   "No online provider is available for this address."
 *   "An IP check is already pending for you."
 *   "VPN checker queue is busy; try again shortly."
 *
 * Reponses immediates envoyees par cette fonction (VPN_GReply) :
 *   "^gvpn-check: ^7<ip> ^9- ^7allowed by IP whitelist.\n"
 *   "^gvpn-check: ^7<ip> ^9- ^7blocked by IP blacklist.\n"
 *   "^gvpn-check: ^7<ip> ^9- ^7fresh background check queued; this command
 *    does not disconnect a player.\n"
 *
 * Reponses differees envoyees par VPN_Frame() (pas par cette fonction) :
 *   "^gvpn-check: ^7<ip> ^9- ^7online providers report allowed.\n"
 *   "^gvpn-check: ^7<ip> ^9- ^7online providers report VPN/proxy.\n"
 *   "^gvpn-check: ^7<ip> ^9- ^7provider unavailable; no decision was made.\n"
 *   "^gvpn-check: ^7<ip> ^9- ^7check timed out; no decision was made.\n"
 *
 * En cas d'echec, la couche commande affiche :
 *   "^1vpn-check: ^9<error>\n"
 * Les retours a la ligne des exemples ci-dessus sont editoriaux : les
 * messages reels sont sur une seule ligne.
 */
int VpnCore_RequestIpCheck(int requesterSlot, const char *rawIp,
                           char *error, int errorSize);

/* ------------------------------------------------------------------------
 * Appels au pont de jeu
 * ----------------------------------------------------------------------
 *
 * Pour le pont de jeu, les cinq fonctions ci-dessus n'appellent que les
 * fonctions VPN_G* declarees dans vpn_bridge.h. g_vpn_bridge.c implemente
 * ces VPN_G* et n'appelle aucune fonction VpnCore_* : il ne fait que fournir
 * les donnees du jeu au coeur. Les appels internes VpnDb_*, VpnNet_* et
 * VpnUtil_* ne passent pas par vpn_bridge.h.
 *
 * VpnCore_Status :
 *   VPN_GMaxClients, VPN_GCvarString, VPN_GPrint, VPN_GClientState,
 *   VPN_GClientIp, VPN_GClientIdentity.
 *   (via VpnCore_Configure : VPN_GCvarString, VPN_GPrint, VPN_GMaxClients,
 *    VPN_GClientState, VPN_GClientIp ; VpnDb_Close/Open si le chemin change)
 *
 * VpnCore_SetEnabled :
 *   VPN_GCvarSet, puis les memes appels que VpnCore_Configure.
 *
 * VpnCore_Recheck :
 *   VPN_GMaxClients, VPN_GCvarString, VPN_GPrint, VPN_GClientState,
 *   VPN_GClientIp, VPN_GClientIdentity.
 *   (pas de VPN_GReply, pas de VPN_GDrop)
 *
 * VpnCore_ReloadPolicy :
 *   VPN_GMaxClients, VPN_GCvarString, VPN_GPrint, VPN_GClientState,
 *   VPN_GClientIp.
 *   (pas de VPN_GClientIdentity, pas de VPN_GReply, pas de VPN_GDrop)
 *
 * VpnCore_RequestIpCheck :
 *   VPN_GMaxClients, VPN_GCvarString, VPN_GPrint, VPN_GClientState,
 *   VPN_GClientIdentity, VPN_GAdminAllowed, VPN_GReply.
 *   (pas de VPN_GClientIp, pas de VPN_GClientName, pas de VPN_GDrop)
 *
 * Autres appels internes, hors vpn_bridge.h :
 *   VpnCore_Status        : VpnDb_Counts, VpnDb_Close/Open via configure.
 *   VpnCore_SetEnabled    : VpnDb_Close/Open via configure.
 *   VpnCore_Recheck       : VpnUtil_NormalizeAddress, VpnDb_LookupIp,
 *                           VpnDb_ContainsGuid, VpnNet_Submit,
 *                           VpnNet_Cancel, VpnUtil_MonotonicMs.
 *   VpnCore_ReloadPolicy  : VpnDb_Counts, VpnDb_Reload, VpnDb_Close/Open
 *                           via configure.
 *   VpnCore_RequestIpCheck: VpnUtil_NormalizeAddress, VpnDb_LookupIp,
 *                           VpnNet_Submit, VpnUtil_MonotonicMs.
 *
 * Seul VPN_Frame() appelle VpnNet_Poll() et consomme les resultats du
 * worker. Aucune des cinq fonctions de ce header ne le fait.
 *
 * Toutes les durees utilisent VpnUtil_MonotonicMs(), pas
 * VPN_GMilliseconds(). VPN_GMilliseconds reste disponible dans le pont pour
 * les autres consommateurs eventuels, mais n'est pas appelee par ces cinq
 * fonctions.
 *
 * Fonctions VPN_G* effectivement appelees par les cinq fonctions du coeur :
 *   VPN_GMaxClients, VPN_GClientState, VPN_GClientIp, VPN_GClientIdentity,
 *   VPN_GPrint, VPN_GReply, VPN_GAdminAllowed, VPN_GCvarString, VPN_GCvarSet.
 *
 * VPN_GDrop, VPN_GResolveTarget, VPN_GClientName et VPN_GMilliseconds sont
 * implementees par g_vpn_bridge.c pour les autres couches, mais ne sont pas
 * appelees par les cinq fonctions de ce header.
 *
 * Les fonctions VPN_* de vpn_bridge.h sont appelees par les fichiers de jeu,
 * pas par g_vpn_bridge.c :
 *   VPN_Init, VPN_Shutdown, VPN_Frame, VPN_ClientConnect,
 *   VPN_ClientDisconnect (implementees dans vpn_core.c) ;
 *   VPN_Command (implementee dans vpn_cmd.c).
 */

#ifdef __cplusplus
}
#endif

#endif /* VPNGUARD_CORE_H */
