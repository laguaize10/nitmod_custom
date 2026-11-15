#ifndef CCXAC_COMMON_H
#define CCXAC_COMMON_H

/*
 * CCxAC - anti-triche intégré à qagame, cgame et ui.
 * Définitions partagées entre qagame et cgame.
 */

#define CCXAC_VERSION_MAJOR 1
#define CCXAC_VERSION_MINOR 2
#define CCXAC_VERSION_PATCH 1
#define CCXAC_VERSION_STRING "1.2.1"

/* Magie du canal binaire : "CCXA". */
#define CCXAC_BINARY_MAGIC 0x43435841

#pragma pack(push, 1)
typedef struct ccxacBinaryHeader_s {
    unsigned int   magic;   /* CCXAC_BINARY_MAGIC */
    unsigned short type;    /* ccxacMessageType_t */
    unsigned short dataLen; /* octets suivant l'en-tête */
} ccxacBinaryHeader_t;
#pragma pack(pop)

/* Types de messages du canal binaire. */
typedef enum {
    CCXAC_MSG_HEARTBEAT       = 0,  /* client -> serveur : vie */
    CCXAC_MSG_SS_REQUEST      = 1,  /* serveur -> client : demande de capture (int qualité) */
    CCXAC_MSG_SS_DATA         = 2,  /* client -> serveur : morceau JPEG */
    CCXAC_MSG_SS_COMPLETE     = 3,  /* client -> serveur : fin de capture */
    CCXAC_MSG_VIOLATION       = 4,  /* client -> serveur : violation auto-signalée */
    CCXAC_MSG_STATUS          = 5,  /* serveur -> client : état (bits) + version */
    CCXAC_MSG_CVAR_REQUEST    = 6,  /* serveur -> client : noms séparés par NUL */
    CCXAC_MSG_CVAR_RESPONSE   = 7,  /* client -> serveur : paires nom\0valeur\0 */
    CCXAC_MSG_MODULE          = 8,  /* client -> serveur : md5 sha1 nom-hex */
    CCXAC_MSG_MODULE_COMPLETE = 9,  /* client -> serveur : fin de scan modules */
    CCXAC_MSG_HELLO           = 10, /* client -> serveur : initialisation cgame */
    CCXAC_MSG_SS_FAILED       = 11, /* client -> serveur : capture impossible */
    CCXAC_MSG_MEMORY_STATUS   = 12, /* client -> serveur : état du scan mémoire */
    CCXAC_MSG_MEMORY_HIT      = 13, /* client -> serveur : empreinte mémoire connue */
    CCXAC_MSG_FC_CLEAR       = 14, /* serveur -> client : efface les regles forcecvar */
    CCXAC_MSG_FC_RULE        = 15, /* serveur -> client : une regle forcecvar */
    _CCXAC_MSG_MAX
} ccxacMessageType_t;

/* Bits du message STATUS. */
#define CCXAC_STATUS_ENABLED     0x01
#define CCXAC_STATUS_MODULES     0x02
#define CCXAC_STATUS_ANTITAMPER  0x04

/* Types de violations. */
typedef enum {
    CCXAC_VIOLATION_NONE       = 0,
    CCXAC_VIOLATION_CVAR       = 1,
    CCXAC_VIOLATION_WALLHACK   = 2,
    CCXAC_VIOLATION_CHECKSUM   = 4,
    CCXAC_VIOLATION_SS_BLOCKED = 5,
    CCXAC_VIOLATION_TAMPER     = 6,
    CCXAC_VIOLATION_NO_RESPONSE= 7,
    CCXAC_VIOLATION_GAMEHACK   = 8,
    _CCXAC_VIOLATION_MAX
} ccxacViolationType_t;

/* Drapeaux d'état client (information seulement). */
typedef enum {
    CCXAC_STATUSFLAG_NONE      = 0x00,
    CCXAC_STATUSFLAG_CONNECTED = 0x01,
    CCXAC_STATUSFLAG_HELLO     = 0x02,
    CCXAC_STATUSFLAG_HEARTBEAT = 0x04,
    CCXAC_STATUSFLAG_CLEAN     = 0x08,
    CCXAC_STATUSFLAG_FLAGGED   = 0x10,
    CCXAC_STATUSFLAG_BANNED    = 0x20
} ccxacStatusFlags_t;

/* Constantes de capture. */
#define CCXAC_SS_CHUNK_SIZE       8192
#define CCXAC_SS_MAX_SIZE         (1024 * 1024 * 2)
#define CCXAC_SS_QUALITY_MIN      1
#define CCXAC_SS_QUALITY_MAX      100
#define CCXAC_SS_QUALITY_DEFAULT  85

/* Rythme. */
#define CCXAC_HEARTBEAT_INTERVAL  30000
#define CCXAC_HEARTBEAT_TIMEOUT   60000
#define CCXAC_SS_MIN_INTERVAL     30000
#define CCXAC_SS_MAX_PER_HOUR     60
#define CCXAC_CVAR_SCAN_INTERVAL  300000
#define CCXAC_MODULE_SCAN_INTERVAL 30000

/* Limite de noms de cvars envoyés dans un message. */
#define CCXAC_CVAR_BATCH          128

/* Taille maximale d'un message binaire (identique à game/q_shared.h). */
#ifndef MAX_BINARY_MESSAGE
#define MAX_BINARY_MESSAGE 32768
#endif

#endif /* CCXAC_COMMON_H */
