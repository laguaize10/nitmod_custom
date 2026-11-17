/*
 * vpnguard/vpn_util.h
 *
 * Helpers C90 partages par les modules vpnguard : validation d'adresses,
 * NGUID, raisons, pagination, chaines bornees, horloge monotone.
 *
 * Aucune dependance au jeu, aucune allocation memoire, aucun appel systeme
 * autre que l'horloge. Les tampons sont toujours termines par un zero et
 * les tailles sont exprimees en octets, taille du zero final incluse.
 */
#ifndef VPNGUARD_UTIL_H
#define VPNGUARD_UTIL_H

/* Limites reprises de l'interface existante. */
#define VPNUTIL_NGUID_LEN            32
#define VPNUTIL_LEGACY_GUID_LEN      40
#define VPNUTIL_REASON_MAX          100
#define VPNUTIL_REASON_DISPLAY_MAX  120
#define VPNUTIL_PAGE_SIZE             8
#define VPNUTIL_ADDRESS_TEXT_MAX     64
#define VPNUTIL_PATH_MAX            200

/* ------------------------------------------------------------------------
 * Chaines bornees
 * ---------------------------------------------------------------------- */

/* Copie en tronquant, termine toujours par zero (no-op si size <= 0). */
void VpnUtil_Copy(char *dst, int size, const char *src);

/* Concatene en tronquant, termine toujours par zero. */
void VpnUtil_Append(char *dst, int size, const char *src);

/* Concatene la forme decimale de value (negatifs acceptes). */
void VpnUtil_AppendInt(char *dst, int size, int value);

/* Concatene argv[first..argc-1] separes par une espace. */
void VpnUtil_JoinArgs(const char *const *argv, int first, int argc,
                      char *out, int outSize);

/* Minuscules ASCII en place. */
void VpnUtil_LowerInPlace(char *text);

/* Comparaison ASCII insensible a la casse, NULL traite comme chaine vide. */
int  VpnUtil_EqualNoCase(const char *left, const char *right);

/* ------------------------------------------------------------------------
 * Nombres et pagination
 * ---------------------------------------------------------------------- */

/* Entier decimal strictement positif sans signe ni espace.
 * Retourne 1 et ecrit *value si valide, 0 sinon. */
int  VpnUtil_ParsePositiveInt(const char *text, int *value);

/* Nombre de pages de VPNUTIL_PAGE_SIZE entrees, jamais inferieur a 1. */
int  VpnUtil_PageCount(int total);

/* Vrai si page appartient a [1..VpnUtil_PageCount(total)]. */
int  VpnUtil_PageValid(int page, int total);

/* ------------------------------------------------------------------------
 * Adresses
 * ---------------------------------------------------------------------- */

/* Retire un port optionnel ("a.b.c.d:port", "[v6]:port"), refuse tout ce
 * qui n'est pas une adresse publique routable (privee, loopback, lien local,
 * CGNAT, multicast, documentation, ULA...), puis ecrit la forme canonique
 * (IPv4 mappee ramenee en IPv4). Retourne 1 si canonique a ete produite. */
int  VpnUtil_NormalizeAddress(const char *raw, char *canonical, int size);

/* IPv4 pointillee stricte : quatre octets 0-255, aucun autre caractere. */
int  VpnUtil_ParseIpv4(const char *text, unsigned int *address);

/* Ecrit "a.b.c.d" pour une adresse IPv4 en entier non signe. */
void VpnUtil_FormatIpv4(unsigned int address, char *out, int size);

/* Representation entiere signee 32 bits utilisee par la base existante
 * (les adresses >= 2^31 deviennent negatives). */
long VpnUtil_SignedIpv4(unsigned int address);

/* Echappement RFC 3986 (seuls A-Z a-z 0-9 - _ . ~ sont laisses tels quels). */
void VpnUtil_EscapeQuery(const char *input, char *out, int outSize);

/* ------------------------------------------------------------------------
 * NGUID et raisons
 * ---------------------------------------------------------------------- */

/* NGUID natif : exactement VPNUTIL_NGUID_LEN alphanumeriques, ecrit en
 * minuscules. Retourne 1 si valide, 0 sinon (out vide). */
int  VpnUtil_NormalizeNguid(const char *guid, char *out, int outSize);

/* Entree historique : exactement VPNUTIL_LEGACY_GUID_LEN hexadecimales.
 * Ces entrees sont conservees mais n'accordent jamais d'exemption. */
int  VpnUtil_IsLegacyGuid(const char *guid);

/* Raison : 1 a VPNUTIL_REASON_MAX octets imprimables (ni < 32 ni 127),
 * avec au moins un caractere autre qu'une espace. */
int  VpnUtil_ValidReason(const char *reason);

/* Version affichable : caracteres de controle remplaces par une espace,
 * troncature a VPNUTIL_REASON_DISPLAY_MAX suivie de "...". */
void VpnUtil_DisplayReason(const char *reason, char *out, int outSize);

/* ------------------------------------------------------------------------
 * Chemins et horloge
 * ---------------------------------------------------------------------- */

/* Composant de chemin relatif sur : non vide, ni "." ni "..", et
 * uniquement A-Z a-z 0-9 _ - . (aucun separateur). */
int  VpnUtil_ValidPathComponent(const char *text);

/* Horloge monotone en millisecondes, utilisable depuis n'importe quel
 * thread. Les differences doivent etre calculees en arithmetique non
 * signee pour rester correctes au bouclage. */
unsigned long VpnUtil_MonotonicMs(void);

#endif /* VPNGUARD_UTIL_H */
