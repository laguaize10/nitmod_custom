/*
 * vpnguard/vpn_db.h
 *
 * Couche SQLite de la politique VPN : listes IP (whitelist/blacklist) et
 * NGUID. C90, sans dependance au jeu et sans sqlite3.h dans cette interface.
 *
 * Thread : toutes les fonctions sont appelees depuis le thread moteur
 * uniquement. Jamais depuis le worker reseau (vpn_net.c). Le handle sqlite3,
 * l'instantane en memoire et la revision sont un singleton prive a vpn_db.c.
 * Les lectures (counts, revision, lookupIp, containsGuid, listIps, listGuids)
 * ne font aucun I/O SQLite et ne bloquent pas sur le disque ; les ecritures
 * (open, close, reload, addIp, removeIp, addGuid, removeGuid) peuvent bloquer
 * brievement sur SQLite et sont interdites au worker.
 *
 * Limites : 4096 regles IP au total (whitelist + blacklist confondues) et
 * 4096 entrees NGUID, raison de 1 a 100 octets imprimables, page de 8
 * entrees. Les adresses IPv4 sont manipulees en unsigned int dans toute
 * cette interface ; la conversion vers/depuis l'INTEGER signe 32 bits de la
 * base est privee a vpn_db.c (voir ci-dessous).
 *
 * Aucun message d'erreur ne contient de chemin physique, de cle API ou de
 * detail SQLite interne.
 */
#ifndef VPNGUARD_DB_H
#define VPNGUARD_DB_H

#include "vpn_util.h"

/* Plafond historique : 4096 regles IP au total (whitelist + blacklist
 * confondues) et 4096 entrees NGUID. Ce n'est pas 4096 par liste. */
#define VPN_DB_MAX_ENTRIES 4096
#define VPN_DB_REASON_MAX  VPNUTIL_REASON_MAX
#define VPN_DB_GUID_MAX    VPNUTIL_LEGACY_GUID_LEN
#define VPN_DB_PAGE_SIZE   VPNUTIL_PAGE_SIZE

/* ------------------------------------------------------------------------
 * Conversion des adresses IPv4
 * ----------------------------------------------------------------------
 *
 * L'API publique utilise unsigned int (0..0xFFFFFFFF). La base stocke
 * ip_1/ip_2 comme INTEGER signe 32 bits.
 *
 * Sens unsigned int -> entier signe : VpnUtil_SignedIpv4, declare dans
 * vpn_util.h et defini dans vpn_util.c. Il renvoie un long :
 *   0          -> 0
 *   2147483647 -> 2147483647
 *   2147483648 -> -2147483648
 *   4294967295 -> -1
 *
 * Sens inverse (INTEGER SQLite -> unsigned int) : helper statique
 * VpnDbUnsignedIpv4, defini dans vpn_db.c et jamais expose dans ce header.
 * Il accepte la plage [-2147483648, 4294967295] afin de lire aussi les bases
 * historiques qui auraient stocke la forme non signee. Pour stored < 0 :
 *   offset = stored + ((sqlite3_int64)2147483647 + 1)
 *   resultat = 0x80000000U + (unsigned int)offset
 * Aucune conversion d'une valeur negative hors plage vers un type non signe
 * n'est effectuee. Pour stored >= 0, la valeur n'est convertie en unsigned
 * int que si elle tient dans [0, 4294967295].
 *
 * L'ancien code accepte les deux representations [-2147483648, 4294967295].
 * Les valeurs > 2147483647 ne sont donc pas rejetees : elles correspondent a
 * la forme non signee historique. -1 et 4294967295 designent tous deux
 * 0xFFFFFFFF ; deux regles dont les ip_1 se normalisent vers la meme adresse
 * sont refusees comme doublons ("VPN database contains duplicate or reversed
 * IP rules."). Les nouvelles ecritures utilisent toujours la forme signee de
 * VpnUtil_SignedIpv4.
 *
 * Aller-retour (unsigned -> stocke -> unsigned) :
 *   0          -> 0           -> 0
 *   2147483647 -> 2147483647  -> 2147483647
 *   2147483648 -> -2147483648 -> 2147483648
 *   4294967295 -> -1          -> 4294967295
 */

/* ------------------------------------------------------------------------
 * Types publics
 * ---------------------------------------------------------------------- */

typedef enum {
    VPN_DB_LIST_WHITELIST = 0,
    VPN_DB_LIST_BLACKLIST = 1
} VpnDbList;

typedef enum {
    VPN_DB_DECISION_NONE = 0,
    VPN_DB_DECISION_WHITELIST = 1,
    VPN_DB_DECISION_BLACKLIST = 2
} VpnDbDecision;

/* first/last sont des adresses IPv4 en ordre hote. last vaut toujours first
 * pour une entree simple ; l'ecriture ip_2 NULL est preservee par addIp.
 * reason est termine par zero. id est strictement positif. */
typedef struct {
    int id;
    VpnDbList list;
    unsigned int first;
    unsigned int last;
    char reason[VPN_DB_REASON_MAX + 1];
} VpnDbIpEntry;

/* guid contient la valeur stockee : 32 caracteres natifs (normalement en
 * minuscules) ou 40 hex historiques ; les comparaisons sont insensibles a la
 * casse. legacy vaut 1 pour une entree 40 hex conservee mais inactive : elle
 * n'accorde jamais d'exemption. reason est termine par zero. */
typedef struct {
    char guid[VPN_DB_GUID_MAX + 1];
    char reason[VPN_DB_REASON_MAX + 1];
    int legacy;
} VpnDbGuidEntry;

/* available vaut 1 si la base est ouverte. whitelist/blacklist comptent les
 * regles IP de chaque liste. guids compte les NGUID natifs 32 caracteres ;
 * legacyGuids compte les entrees 40 hex conservees mais inactives. Tous les
 * compteurs valent 0 quand la base est fermee. */
typedef struct {
    int available;
    int whitelist;
    int blacklist;
    int guids;
    int legacyGuids;
} VpnDbCounts;

/* ------------------------------------------------------------------------
 * Contrat des tampons d'erreur
 * ----------------------------------------------------------------------
 *
 * Si error != NULL et errorSize > 0, error[0] = 0 a l'entree. En cas
 * d'echec, un seul message public est copie et termine par zero. Tous les
 * messages font moins de 128 octets : errorSize >= 128 garantit une copie
 * complete ; une taille plus petite tronque a errorSize-1. Si error est
 * NULL ou errorSize <= 0, aucun message n'est ecrit.
 *
 * Les fonctions sans tampon d'erreur sont indiquees explicitement.
 */

/* Messages de schema et de chargement communs a Open, Reload et a la fin de
 * commit des ecritures. Les deux messages de creation de table ne peuvent
 * apparaitre que dans Open (create=1) :
 *   "VPN database table definitions are invalid."
 *   "VPN policy tables are missing or incomplete; existing data was retained."
 *   "VPN database rule tables must not have triggers."
 *   "VPN IP-rule table could not be created."        (Open seulement)
 *   "VPN GUID-rule table could not be created."      (Open seulement)
 *   "VPN database schema cannot be inspected."
 *   "VPN database schema is incompatible; existing data was retained."
 *   "VPN database schema is invalid."
 *   "VPN database exceeds the 4096 IP-rule limit."
 *   "VPN database contains an invalid IP rule."
 *   "VPN database contains an invalid IP range."
 *   "VPN database contains duplicate or reversed IP rules."
 *   "VPN database contains an invalid list type."
 *   "VPN database contains an invalid rule reason."
 *   "VPN database IP rules could not be read."
 *   "VPN database GUID schema is invalid."
 *   "VPN database exceeds the 4096 GUID-rule limit."
 *   "VPN database contains an invalid GUID entry."
 *   "VPN database GUID rules could not be read."
 *
 * Messages communs de debut d'ecriture (Add/Remove), en plus des messages de
 * schema ci-dessus (sans les deux creations de table) :
 *   "VPN policy database is unavailable or disabled."
 *   "VPN database is busy or cannot be written; no changes saved."
 *
 * Message commun de commit (Add/Remove), en plus des messages de schema et
 * de chargement ci-dessus :
 *   "VPN database write failed; no changes saved."
 */

/* ------------------------------------------------------------------------
 * Cycle de vie
 * ---------------------------------------------------------------------- */

/* Ouvre, valide et charge la base. Cree le fichier si absent. Si les deux
 * tables de regles sont absentes et que la base ne contient aucune autre
 * table, cree le schema ; un schema partiel ou etranger est refuse. path est
 * un chemin physique deja resolu par l'appelant ; NULL ou vide est refuse.
 * Retourne 1, vide error et incremente la revision en cas de succes. En cas
 * d'echec, retourne 0 et conserve la connexion, l'instantane et la revision
 * precedents. Messages possibles :
 *   "VPN policy database path is empty."
 *   "VPN policy database could not be opened; existing data was retained."
 *   "VPN policy database is busy or cannot be loaded."
 *   + les messages communs de schema et de chargement (creations incluses).
 */
int VpnDb_Open(const char *path, char *error, int errorSize);

/* Ferme la base, vide l'instantane et incremente la revision. Idempotent :
 * un appel sur une base deja fermee ne touche plus SQLite mais incremente
 * quand meme la revision, comme l'ancienne politique. Aucun tampon
 * d'erreur. Les lectures suivantes renvoient available=0, NONE ou 0. */
void VpnDb_Close(void);

/* Reouvre le chemin de la derniere ouverture reussie, sans creer de fichier
 * ni de table. Valide et charge avant de remplacer la connexion et
 * l'instantane. Retourne 1, vide error et incremente la revision en cas de
 * succes. En cas d'echec, retourne 0 et conserve l'ancienne connexion,
 * l'ancien instantane et la revision. Messages possibles :
 *   "VPN policy database is unavailable or disabled." (base fermee)
 *   "VPN policy database could not be opened; existing data was retained."
 *   "VPN policy database is busy or cannot be loaded."
 *   + les messages communs de schema et de chargement (sans les creations).
 */
int VpnDb_Reload(char *error, int errorSize);

/* ------------------------------------------------------------------------
 * Lectures sans I/O SQLite
 * ---------------------------------------------------------------------- */

/* Compteurs de l'instantane. Aucun I/O SQLite, aucun tampon d'erreur. */
VpnDbCounts VpnDb_Counts(void);

/* Generation de l'instantane. Aucun I/O, aucun tampon d'erreur.
 * Incrementee apres chaque open/reload/add/remove reussi et a chaque close.
 * Le bouclage eventuel de unsigned long est sans consequence pour les
 * comparaisons d'egalite. */
unsigned long VpnDb_Revision(void);

/* Decision pour une adresse IPv4 deja validee. Aucun I/O, aucun tampon
 * d'erreur. Whitelist gagne sur blacklist : WHITELIST si une regle
 * whitelist contient l'adresse, sinon BLACKLIST si une regle blacklist la
 * contient, sinon NONE. Toute valeur 32 bits est une adresse valide ; la
 * validation textuelle reste dans la couche commande. */
VpnDbDecision VpnDb_LookupIp(unsigned int address);

/* Vrai si guid est un NGUID natif 32 alphanumerique et qu'une entree non
 * legacy de l'instantane correspond, sans tenir compte de la casse. Aucun
 * I/O, aucun tampon d'erreur. Retourne 0 pour NULL, GUID invalide, entree
 * legacy 40 hex uniquement, ou base fermee. Les entrees legacy n'accordent
 * jamais d'exemption. */
int VpnDb_ContainsGuid(const char *guid);

/* Page d'une liste IP. page est base 1. entries doit pointer vers au moins
 * maxEntries elements ; maxEntries doit etre >= VPN_DB_PAGE_SIZE (8) ;
 * total doit etre non NULL. En cas de succes, retourne 1, ecrit au plus
 * maxEntries entrees et *total = nombre total de la liste. Le nombre
 * d'entrees valides de la page se deduit de *total et page :
 *   count = *total - (page - 1) * VPN_DB_PAGE_SIZE
 *   si count > VPN_DB_PAGE_SIZE, count = VPN_DB_PAGE_SIZE
 *   si count < 0, count = 0
 * Les entrees sont ordonnees par id. La page 1 est valide meme si *total=0 ;
 * les pages suivantes sont refusees. En cas d'echec, retourne 0, *total = 0
 * et aucune entree n'est ecrite. Aucun I/O SQLite. Messages :
 *   "VPN policy database is unavailable or disabled."
 *   "Invalid page number."
 */
int VpnDb_ListIps(VpnDbList list, int page, VpnDbIpEntry *entries,
                  int maxEntries, int *total, char *error, int errorSize);

/* Page de la liste NGUID. Meme contrat que VpnDb_ListIps : page base 1,
 * entries/maxEntries/total, maxEntries >= 8, ordre nguid, *total = nombre
 * total. La page 1 est valide meme si *total=0. En cas d'echec, *total = 0
 * et aucune entree. Aucun I/O SQLite. Les entrees legacy 40 hex sont
 * incluses avec legacy=1. Messages :
 *   "VPN policy database is unavailable or disabled."
 *   "Invalid page number."
 */
int VpnDb_ListGuids(int page, VpnDbGuidEntry *entries, int maxEntries,
                    int *total, char *error, int errorSize);

/* ------------------------------------------------------------------------
 * Mutations
 * ---------------------------------------------------------------------- */

/* Ajoute une regle IP. list doit etre WHITELIST ou BLACKLIST. first et last
 * sont des adresses IPv4 en ordre hote. hasLast=0 : IP simple, last ignore
 * et ip_2 reste NULL ; hasLast!=0 : plage first..last, first doit etre
 * <= last et ip_2 est stocke. first doit aussi etre unique dans ip_list,
 * toutes listes confondues ; un doublon est refuse. reason doit faire 1 a
 * 100 octets imprimables avec au moins un caractere autre qu'une espace.
 * id doit etre non NULL ; il recoit l'identifiant insere (0 en cas d'echec).
 * Retourne 1, vide error et incremente la revision en cas de succes. En cas
 * d'echec, retourne 0 et error recoit un des messages suivants :
 *   "The first IPv4 address must not exceed the last."
 *   "A reason of 1 to 100 printable bytes is required."
 *   "VPN policy database is unavailable or disabled."
 *   "VPN database is busy or cannot be written; no changes saved."
 *   "VPN IP rule could not be prepared."
 *   "VPN IP rule could not be saved; its starting address may already exist."
 *   "VPN rule ID limit reached."
 *   + les messages communs de schema et de commit.
 * Le message "Use dotted IPv4 addresses without a port." appartient a la
 * couche commande : vpn_db ne recoit que des unsigned int deja parses. */
int VpnDb_AddIp(VpnDbList list, unsigned int first, unsigned int last,
                int hasLast, const char *reason, int *id,
                char *error, int errorSize);

/* Supprime l'entree id de la liste list (list doit etre WHITELIST ou
 * BLACKLIST). id doit etre > 0. Retourne 1, vide error et incremente la
 * revision en cas de succes. En cas d'echec, retourne 0 et error recoit un
 * des messages suivants :
 *   "A positive entry ID is required."
 *   "VPN policy database is unavailable or disabled."
 *   "VPN database is busy or cannot be written; no changes saved."
 *   "VPN IP rule could not be prepared."
 *   "VPN IP rule could not be removed."
 *   "Entry ID was not found in this list."
 *   + les messages communs de schema et de commit. */
int VpnDb_RemoveIp(VpnDbList list, int id, char *error, int errorSize);

/* Ajoute un NGUID natif. guid doit faire exactement 32 caracteres
 * alphanumeriques ; il est stocke en minuscules et son existence est
 * verifiee sans tenir compte de la casse. Les GUID legacy 40 hex ne sont
 * pas acceptes ici. reason doit faire 1 a 100 octets imprimables avec
 * au moins un caractere autre qu'une espace. Retourne 1, vide error et
 * incremente la revision en cas de succes. En cas d'echec, retourne 0 et
 * error recoit un des messages suivants :
 *   "Use a complete 32-character Nitmod NGUID."
 *   "A reason of 1 to 100 printable bytes is required."
 *   "VPN policy database is unavailable or disabled."
 *   "VPN database is busy or cannot be written; no changes saved."
 *   "VPN GUID entry could not be prepared."
 *   "VPN GUID entry could not be saved or already exists."
 *   + les messages communs de schema et de commit. */
int VpnDb_AddGuid(const char *guid, const char *reason,
                  char *error, int errorSize);

/* Supprime un NGUID natif 32 alphanumerique ou une entree legacy 40 hex,
 * sans tenir compte de la casse. Retourne 1, vide error et incremente la
 * revision en cas de succes. En cas d'echec, retourne 0 et error recoit un
 * des messages suivants :
 *   "Use a complete native or retained legacy GUID."
 *   "VPN policy database is unavailable or disabled."
 *   "VPN database is busy or cannot be written; no changes saved."
 *   "VPN GUID entry could not be prepared."
 *   "VPN GUID entry was not found or could not be removed."
 *   + les messages communs de schema et de commit. */
int VpnDb_RemoveGuid(const char *guid, char *error, int errorSize);

#endif /* VPNGUARD_DB_H */
