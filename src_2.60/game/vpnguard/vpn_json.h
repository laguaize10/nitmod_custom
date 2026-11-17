/*
 * vpnguard/vpn_json.h
 *
 * Verdicts partages par le module et parseur JSON minimal, strict et sans
 * allocation. Le parseur ne construit pas de document : il valide la
 * reponse et lit uniquement les booleens qui decident du verdict.
 *
 * Regles (strictness et echec ouvert) :
 *   - objet racine obligatoire, aucune donnee apres la racine ;
 *   - profondeur maximale VPNJSON_MAX_DEPTH ;
 *   - un booleen manquant ou d'un autre type rend la reponse invalide ;
 *   - presence de "error", "errors" ou "message" a la racine : invalide ;
 * Doublons de cles :
 *   - seuls les doublons des cles qui influencent le verdict sont rejetes.
 * Toute anomalie produit VPN_VERDICT_UNKNOWN (echec ouvert), jamais un
 * abandon ni un blocage du joueur.
 */
#ifndef VPNGUARD_JSON_H
#define VPNGUARD_JSON_H

/* Corps maximal accepte, identique a la limite du transport. */
#define VPNJSON_MAX_BODY  65536

/* Profondeur maximale des conteneurs imbriques. */
#define VPNJSON_MAX_DEPTH    32

/* Verdict d'une adresse ou d'une inspection. */
typedef enum {
    VPN_VERDICT_UNKNOWN = 0,   /* aucune decision fiable : le joueur reste */
    VPN_VERDICT_ALLOWED = 1,
    VPN_VERDICT_BLOCKED = 2
} VpnVerdict;

/* Fournisseur interroge : determine les cles lues dans la reponse. */
typedef enum {
    VPN_PROVIDER_VPNAPI = 0,   /* https://vpnapi.io  : objet "security" */
    VPN_PROVIDER_IPAPI  = 1    /* https://api.ipapi.is : booleens racine */
} VpnProvider;

/*
 * Valide body[0..length-1] et retourne le verdict du fournisseur.
 * diagnostic (facultatif, taille > 0) recoit un texte public et neutre :
 * jamais de cle API, jamais d'extrait de la reponse.
 * Ne lit jamais au-dela de length et n'ecrit jamais hors des tampons.
 */
VpnVerdict VpnJson_Parse(VpnProvider provider, const char *body, int length,
                         char *diagnostic, int diagnosticSize);

#endif /* VPNGUARD_JSON_H */
