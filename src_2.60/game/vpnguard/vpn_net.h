/*
 * vpnguard/vpn_net.h
 *
 * Transport HTTPS et service de verification en arriere-plan.
 *
 * Couches :
 *   - transport : vpn_http.c (WinHTTP sur Windows, libcurl charge par
 *     dlopen sur Linux), bloquant, appele uniquement par le worker ;
 *   - service : vpn_net.c (thread unique, file de 64 requetes, cache LRU
 *     de 256 entrees, TTL 300 s / 15 s, annulation, construction des URL,
 *     ordre des fournisseurs et echec ouvert) ;
 *   - parseur : vpn_json.c, appele par le worker apres chaque reponse.
 *
 * Threads :
 *   - thread moteur : VpnNet_Start, VpnNet_Stop, VpnNet_Submit,
 *     VpnNet_Cancel, VpnNet_Poll, VpnHttp_Init, VpnHttp_Shutdown,
 *     VpnHttp_Ready, VpnNet_CancelInit, VpnNet_CancelRequest ;
 *   - thread worker : VpnHttp_Get, VpnJson_Parse et tout le code reseau.
 *   La file, le cache et les resultats sont proteges par un seul mutex,
 *   detenu brievement par les deux threads. Le seul etat partage hors
 *   mutex est le drapeau d'annulation (VpnNetCancel), lu en boucle par le
 *   transport et ecrit par le moteur.
 *
 * Aucune cle API n'est exposee : ni dans VpnNetResult, ni dans les
 * diagnostics, ni dans les journaux. VpnNet_Submit copie l'adresse et les
 * cles dans l'etat du worker ; aucun pointeur recu n'est conserve apres
 * le retour. Les durees sont exprimees en unsigned long (millisecondes)
 * et doivent etre comparees en arithmetique non signee.
 */
#ifndef VPNGUARD_NET_H
#define VPNGUARD_NET_H

#include "vpn_json.h"
#include "vpn_util.h"

/* Corps maximal accepte : meme limite que le parseur et l'interface
 * historique (64 Kio). */
#define VPNNET_MAX_BODY VPNJSON_MAX_BODY

/* Tampon necessaire pour un corps complet, zero final inclus.
 * Il est loge dans l'etat du worker (statique ou alloue) et ne doit jamais
 * etre place sur la pile d'un thread. */
#define VPNNET_BODY_BUFFER (VPNNET_MAX_BODY + 1)

/* Delais historiques : connexion 2 s, requete complete 5 s. */
#define VPNNET_CONNECT_TIMEOUT_MS 2000UL
#define VPNNET_TOTAL_TIMEOUT_MS   5000UL

/* Valeur exacte de l'en-tete User-Agent envoye aux fournisseurs. */
#define VPNNET_USER_AGENT "Nitmod-custom VPN checker"

/* Bornes internes des URL. La limite est de 256 octets. Une cle qui la depasse est
 * traitee comme absente : jamais tronquee, jamais envoyee partiellement. */
#define VPNNET_KEY_MAX   256
#define VPNNET_PATH_MAX 2048

/* Limites du service. */
#define VPNNET_QUEUE_MAX          64
#define VPNNET_CACHE_MAX         256
#define VPNNET_CACHE_TTL_MS   300000UL   /* verdict fiable : 300 s */
#define VPNNET_CACHE_UNKNOWN_MS 15000UL  /* echec recent : 15 s */

/* Taille des diagnostics publics (hors cle API). */
#define VPNNET_DIAG_MAX 128

/* ------------------------------------------------------------------ */
/* Annulation cooperative                                             */
/* ------------------------------------------------------------------ */

/*
 * Drapeau partage entre le thread moteur (ecrivain) et le thread worker
 * (lecteur). Seul cet indicateur est partage hors mutex : aucune autre
 * donnee ne circule par ce biais. Le worker le remet a zero au debut de
 * chaque requete active, jamais pendant le transport.
 */
typedef struct {
    volatile int requested;
} VpnNetCancel;

/* Thread moteur. */
void VpnNet_CancelInit(VpnNetCancel *cancel);
void VpnNet_CancelRequest(VpnNetCancel *cancel);

/* Thread worker et transport. */
int  VpnNet_CancelRequested(const VpnNetCancel *cancel);

/* ------------------------------------------------------------------ */
/* Transport HTTPS (vpn_http.c)                                       */
/* ------------------------------------------------------------------ */

/* Thread moteur. Prepare le transport : session WinHTTP unique ou
 * chargement de libcurl. Idempotent. Retourne 1 si le transport est
 * disponible, 0 sinon (la cause exacte est fournie par VpnHttp_Get). */
int  VpnHttp_Init(void);

/* Thread moteur. Libere le transport. Idempotent. Appelee par
 * VpnNet_Stop apres la jointure du worker, avant le dechargement de la
 * bibliotheque de jeu. */
void VpnHttp_Shutdown(void);

/* Thread moteur. Vrai si VpnHttp_Init a reussi. */
int  VpnHttp_Ready(void);

/*
 * Thread worker uniquement. GET https://host/path, sans redirection,
 * HTTP 200 exige.
 *
 * body recoit au plus bodySize-1 octets et est toujours termine par zero ;
 * *bodyLength recoit la longueur exacte (hors zero final). Un corps plus
 * grand que bodySize-1 ou que VPNNET_MAX_BODY est refuse, jamais tronque.
 *
 * Retourne 1 en cas de succes, 0 sinon. diagnostic (facultatif, taille > 0)
 * recoit alors un texte public et neutre, sans cle API :
 *   "HTTPS request failed or timed out"
 *   "provider returned a non-success HTTP status"
 *   "provider response exceeds the size limit"
 *   "libcurl is not installed"
 *   "libcurl requires an asynchronous DNS resolver"
 *   "request cancelled"
 *
 * La fonction ne depasse jamais VPNNET_TOTAL_TIMEOUT_MS et consulte
 * cancel au moins toutes les 25 ms.
 */
int  VpnHttp_Get(const char *host, const char *path,
                 char *body, int bodySize, int *bodyLength,
                 const VpnNetCancel *cancel,
                 char *diagnostic, int diagnosticSize);

/* ------------------------------------------------------------------ */
/* Service de verification (vpn_net.c)                                */
/* ------------------------------------------------------------------ */

/* Vrai si un transport HTTPS est implemente sur cette plateforme. */
int VpnNet_Supported(void);

/* Resultat public d'une verification : aucune cle API. */
typedef struct {
    unsigned long id;                      /* identifiant fourni a Submit */
    char ip[VPNUTIL_ADDRESS_TEXT_MAX];     /* adresse canonique */
    VpnVerdict verdict;
    char diagnostic[VPNNET_DIAG_MAX];      /* texte public, vide si fiable */
} VpnNetResult;

/*
 * Diagnostics produits par le service (tous publics, jamais de cle) :
 *   "provider 1: <cause>", "provider 2: <cause>",
 *   "no API key configured", "request cancelled",
 *   "VPN checks are unavailable on this platform",
 *   "recent provider failure",
 *   "worker signal mask could not be initialized",
 *   "provider request failed".
 */

/* Thread moteur. Demarre le worker (et initialise le transport).
 * Idempotent. Retourne 1 si le worker tourne, 0 si la plateforme n'est
 * pas supportee ou si le thread n'a pas pu etre cree. Un transport
 * indisponible (libcurl absent) ne fait pas echouer Start : chaque
 * requete le signale. */
int  VpnNet_Start(void);

/* Thread moteur. Marque l'arret, annule la requete active, reveille le
 * worker, JOINT le thread, puis appelle VpnHttp_Shutdown. Vide la file,
 * le cache et les resultats. Idempotent ; sans effet si Start n'a jamais
 * ete appele. A appeler avant le dechargement de la bibliotheque. */
void VpnNet_Stop(void);

/*
 * Thread moteur. Ne bloque jamais sur le reseau et ne conserve aucun
 * pointeur apres le retour : rawIp et les deux cles sont copies dans
 * l'etat du worker.
 *
 * Retourne 1 si la requete est acceptee (mise en file, ou servie
 * immediatement depuis le cache si refresh est nul), 0 si elle est
 * refusee : worker non demarre, adresse non publique ou invalide, aucune
 * cle exploitable, file pleine (file + resultats + requete active >=
 * VPNNET_QUEUE_MAX), ou id deja present.
 *
 * Une cle NULL, vide ou de plus de VPNNET_KEY_MAX octets est traitee
 * comme absente (jamais tronquee, jamais envoyee partiellement).
 */
int  VpnNet_Submit(unsigned long id, const char *rawIp,
                   const char *keyVpnApi, const char *keyIpApi, int refresh);

/* Thread moteur. Annule la requete active de cet id (le transport la voit
 * au plus tard sous 25 ms) et retire cet id de la file et des resultats. */
void VpnNet_Cancel(unsigned long id);

/* Thread moteur. Retire jusqu'a max resultats et les copie dans out.
 * Retourne le nombre copie (0 si aucun). */
int  VpnNet_Poll(VpnNetResult *out, int max);

#endif /* VPNGUARD_NET_H */
