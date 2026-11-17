/*
 * vpnguard/vpn_json.c
 *
 * Parseur JSON strict, recursif, sans allocation et sans dependance a un
 * octet NUL final : toutes les lectures sont bornees par (length - at).
 *
 * Il ne construit aucun document. Il valide la grammaire, decode les cles
 * d'objet (echappements compris) et ne retient que les booleens decisionnels
 * situes au niveau attendu.
 */
#include "vpn_json.h"

#include <string.h>

#define VPNJSON_KEY_MAX 128

/* Contexte d'analyse d'un objet. */
#define CTX_ROOT      0
#define CTX_SECURITY  1
#define CTX_OTHER     2

/* Absence de cle decisionnelle. */
#define DECISION_NONE (-1)

typedef struct {
    const char *body;
    int length;
    int at;
    int depth;
    VpnProvider provider;
    int securitySeen;      /* vpnapi : cle racine "security" rencontree */
    int rootForbidden;     /* racine : error/errors/message present */
    unsigned int forbiddenMask;
    unsigned int seenMask; /* bits des cles decisionnelles lues */
    unsigned int trueMask; /* bits des cles decisionnelles a true */
} JsonParser;

/* ------------------------------------------------------------------ */
/* Primitives bornees                                                  */
/* ------------------------------------------------------------------ */

static int JsonPeek(const JsonParser *p)
{
    if (p->at >= p->length) return -1;
    return (int)(unsigned char)p->body[p->at];
}

static void JsonSkipWs(JsonParser *p)
{
    int c;

    for (;;) {
        c = JsonPeek(p);
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return;
        p->at++;
    }
}

static int JsonIsDigit(int c)
{
    return c >= '0' && c <= '9';
}

static int JsonHexDigit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Compare un litteral sans jamais depasser length. */
static int JsonLiteral(JsonParser *p, const char *text)
{
    int i;
    int count = (int)strlen(text);

    if (p->length - p->at < count) return 0;
    for (i = 0; i < count; ++i) {
        if (p->body[p->at + i] != text[i]) return 0;
    }
    p->at += count;
    return 1;
}

static int JsonHex4(JsonParser *p, unsigned int *value)
{
    unsigned int result = 0U;
    int digit;
    int i;

    if (p->length - p->at < 4) return 0;
    for (i = 0; i < 4; ++i) {
        digit = JsonHexDigit((unsigned char)p->body[p->at + i]);
        if (digit < 0) return 0;
        result = (result << 4) | (unsigned int)digit;
    }
    p->at += 4;
    if (value) *value = result;
    return 1;
}

/*
 * Emet un point de code en UTF-8. out == NULL : simple comptage.
 * Retourne 0 si le tampon ne peut plus contenir le tout + le zero final.
 */
static int JsonEmit(char *out, int outSize, int *written, unsigned int code)
{
    unsigned char bytes[4];
    int count;
    int i;

    if (code < 0x80U) {
        bytes[0] = (unsigned char)code;
        count = 1;
    } else if (code < 0x800U) {
        bytes[0] = (unsigned char)(0xC0U | (code >> 6));
        bytes[1] = (unsigned char)(0x80U | (code & 0x3FU));
        count = 2;
    } else if (code < 0x10000U) {
        bytes[0] = (unsigned char)(0xE0U | (code >> 12));
        bytes[1] = (unsigned char)(0x80U | ((code >> 6) & 0x3FU));
        bytes[2] = (unsigned char)(0x80U | (code & 0x3FU));
        count = 3;
    } else {
        bytes[0] = (unsigned char)(0xF0U | (code >> 18));
        bytes[1] = (unsigned char)(0x80U | ((code >> 12) & 0x3FU));
        bytes[2] = (unsigned char)(0x80U | ((code >> 6) & 0x3FU));
        bytes[3] = (unsigned char)(0x80U | (code & 0x3FU));
        count = 4;
    }

    if (out) {
        if (count >= outSize - *written) return 0;
        for (i = 0; i < count; ++i) out[*written + i] = (char)bytes[i];
    }
    *written += count;
    return 1;
}

/*
 * Analyse une chaine JSON. out != NULL : decode dans out (cles d'objet),
 * et echoue si la valeur decodee n'y tient pas entierement (aucune
 * troncature). out == NULL : valide les echappements sans rien conserver.
 */
static int JsonString(JsonParser *p, char *out, int outSize, int *outLen)
{
    unsigned int code;
    unsigned int low;
    int written = 0;
    int c;

    if (out && outSize <= 0) return 0;
    if (JsonPeek(p) != '"') return 0;
    p->at++;
    for (;;) {
        c = JsonPeek(p);
        if (c < 0) return 0;               /* fin de tampon sans guillemet */
        if (c == '"') { p->at++; break; }
        if (c < 0x20) return 0;            /* controle non echappe */
        if (c != '\\') {
            if (out) {
                if (written >= outSize - 1) return 0;
                out[written] = (char)c;
            }
            ++written;
            p->at++;
            continue;
        }
        p->at++;
        c = JsonPeek(p);
        if (c < 0) return 0;
        p->at++;
        if (c == 'u') {
            if (!JsonHex4(p, &code)) return 0;
            if (code >= 0xD800U && code <= 0xDBFFU) {
                if (JsonPeek(p) != '\\') return 0;
                p->at++;
                if (JsonPeek(p) != 'u') return 0;
                p->at++;
                if (!JsonHex4(p, &low)) return 0;
                if (low < 0xDC00U || low > 0xDFFFU) return 0;
                code = 0x10000U + ((code - 0xD800U) << 10) + (low - 0xDC00U);
            } else if (code >= 0xDC00U && code <= 0xDFFFU) {
                return 0;                  /* substitution isolee */
            }
            if (!JsonEmit(out, outSize, &written, code)) return 0;
            continue;
        }
        switch (c) {
        case '"': case '\\': case '/': code = (unsigned int)c; break;
        case 'b': code = 8U; break;
        case 'f': code = 12U; break;
        case 'n': code = 10U; break;
        case 'r': code = 13U; break;
        case 't': code = 9U; break;
        default: return 0;
        }
        if (!JsonEmit(out, outSize, &written, code)) return 0;
    }
    if (out) out[written] = '\0';
    if (outLen) *outLen = written;
    return 1;
}

static int JsonNumber(JsonParser *p)
{
    int c;

    c = JsonPeek(p);
    if (c == '-') { p->at++; c = JsonPeek(p); }
    if (c == '0') {
        p->at++;
    } else if (c >= '1' && c <= '9') {
        p->at++;
        while (JsonIsDigit(JsonPeek(p))) p->at++;
    } else {
        return 0;
    }
    if (JsonPeek(p) == '.') {
        p->at++;
        if (!JsonIsDigit(JsonPeek(p))) return 0;
        while (JsonIsDigit(JsonPeek(p))) p->at++;
    }
    c = JsonPeek(p);
    if (c == 'e' || c == 'E') {
        p->at++;
        c = JsonPeek(p);
        if (c == '+' || c == '-') p->at++;
        if (!JsonIsDigit(JsonPeek(p))) return 0;
        while (JsonIsDigit(JsonPeek(p))) p->at++;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Noms de cles                                                        */
/* ------------------------------------------------------------------ */

/* Comparaison exacte (JSON est sensible a la casse) sur la longueur
 * decodee : une cle contenant un zero ne peut pas usurper un nom. */
static int JsonKeyIs(const char *key, int keyLen, const char *name)
{
    int count = (int)strlen(name);

    if (keyLen != count) return 0;
    return memcmp(key, name, (size_t)count) == 0;
}

/* Bit de la cle decisionnelle pour ce fournisseur, DECISION_NONE sinon.
 * Les noms de vpnapi.io ne sont valides que dans "security", ceux de
 * ipapi.is uniquement a la racine : le contexte est verifie par l'appelant. */
static int JsonDecisionBit(VpnProvider provider, const char *key, int keyLen)
{
    if (provider == VPN_PROVIDER_VPNAPI) {
        if (JsonKeyIs(key, keyLen, "vpn"))   return 0;
        if (JsonKeyIs(key, keyLen, "proxy")) return 1;
        if (JsonKeyIs(key, keyLen, "tor"))   return 2;
        if (JsonKeyIs(key, keyLen, "relay")) return 3;
        return DECISION_NONE;
    }
    if (JsonKeyIs(key, keyLen, "is_bogon"))      return 0;
    if (JsonKeyIs(key, keyLen, "is_crawler"))    return 1;
    if (JsonKeyIs(key, keyLen, "is_datacenter")) return 2;
    if (JsonKeyIs(key, keyLen, "is_tor"))        return 3;
    if (JsonKeyIs(key, keyLen, "is_proxy"))      return 4;
    if (JsonKeyIs(key, keyLen, "is_vpn"))        return 5;
    if (JsonKeyIs(key, keyLen, "is_abuser"))     return 6;
    return DECISION_NONE;
}

/* error=1, errors=2, message=4 ; 0 si ce n'est pas une cle interdite. */
static unsigned int JsonForbiddenBit(const char *key, int keyLen)
{
    if (JsonKeyIs(key, keyLen, "error"))   return 1U;
    if (JsonKeyIs(key, keyLen, "errors"))  return 2U;
    if (JsonKeyIs(key, keyLen, "message")) return 4U;
    return 0U;
}

/* ------------------------------------------------------------------ */
/* Valeurs et objets                                                   */
/* ------------------------------------------------------------------ */

static int JsonParseValue(JsonParser *p, int context);
static int JsonParseObject(JsonParser *p, int context);

static int JsonParseBool(JsonParser *p, int *value)
{
    if (JsonLiteral(p, "true")) {
        if (value) *value = 1;
        return 1;
    }
    if (JsonLiteral(p, "false")) {
        if (value) *value = 0;
        return 1;
    }
    return 0;
}

/* Lit un booleen decisionnel deja identifie, refuse les doublons.
 * 0 = ok, -1 = invalide. */
static int JsonReadDecision(JsonParser *p, int bit)
{
    unsigned int flag;
    int value;

    if (bit < 0 || bit > 30) return -1;    /* garde contre 1U << bit */
    flag = 1U << (unsigned int)bit;
    if (p->seenMask & flag) return -1;
    JsonSkipWs(p);
    if (!JsonParseBool(p, &value)) return -1;
    p->seenMask |= flag;
    if (value) p->trueMask |= flag;
    return 0;
}

static int JsonParseMember(JsonParser *p, int context, const char *key, int keyLen)
{
    unsigned int forbidden;
    int bit;

    if (context == CTX_ROOT) {
        /* vpnapi.io : seul l'objet racine "security" porte les booleens. */
        if (p->provider == VPN_PROVIDER_VPNAPI &&
            JsonKeyIs(key, keyLen, "security")) {
            if (p->securitySeen) return 0;
            p->securitySeen = 1;
            JsonSkipWs(p);
            if (JsonPeek(p) != '{') return 0;
            return JsonParseObject(p, CTX_SECURITY);
        }
        /* Les cles d'erreur ne sont testees qu'a la racine. */
        forbidden = JsonForbiddenBit(key, keyLen);
        if (forbidden != 0U) {
            if (p->forbiddenMask & forbidden) return 0;
            p->forbiddenMask |= forbidden;
            p->rootForbidden = 1;
            return JsonParseValue(p, CTX_OTHER);
        }
        /* ipapi.is : les booleens sont racine uniquement. */
        if (p->provider == VPN_PROVIDER_IPAPI) {
            bit = JsonDecisionBit(p->provider, key, keyLen);
            if (bit != DECISION_NONE) return JsonReadDecision(p, bit) == 0 ? 1 : 0;
        }
        return JsonParseValue(p, CTX_OTHER);
    }

    if (context == CTX_SECURITY) {
        /* vpnapi.io : booleens directs de "security" uniquement. */
        bit = JsonDecisionBit(p->provider, key, keyLen);
        if (bit != DECISION_NONE) return JsonReadDecision(p, bit) == 0 ? 1 : 0;
        return JsonParseValue(p, CTX_OTHER);
    }

    return JsonParseValue(p, CTX_OTHER);
}

static int JsonParseObject(JsonParser *p, int context)
{
    char key[VPNJSON_KEY_MAX];
    int keyLen;
    int c;

    if (p->depth >= VPNJSON_MAX_DEPTH) return 0;   /* 33e niveau refuse */
    p->depth++;
    p->at++;                                        /* '{' */
    JsonSkipWs(p);
    if (JsonPeek(p) == '}') {
        p->at++;
        p->depth--;
        return 1;
    }
    for (;;) {
        keyLen = 0;
        if (!JsonString(p, key, (int)sizeof(key), &keyLen)) return 0;
        JsonSkipWs(p);
        if (JsonPeek(p) != ':') return 0;
        p->at++;
        JsonSkipWs(p);
        if (!JsonParseMember(p, context, key, keyLen)) return 0;
        JsonSkipWs(p);
        c = JsonPeek(p);
        if (c == ',') {
            p->at++;
            JsonSkipWs(p);
            continue;
        }
        if (c == '}') {
            p->at++;
            break;
        }
        return 0;                                   /* virgule finale, EOF... */
    }
    p->depth--;
    return 1;
}

static int JsonParseArray(JsonParser *p)
{
    int c;

    if (p->depth >= VPNJSON_MAX_DEPTH) return 0;
    p->depth++;
    p->at++;                                        /* '[' */
    JsonSkipWs(p);
    if (JsonPeek(p) == ']') {
        p->at++;
        p->depth--;
        return 1;
    }
    for (;;) {
        if (!JsonParseValue(p, CTX_OTHER)) return 0;
        JsonSkipWs(p);
        c = JsonPeek(p);
        if (c == ',') {
            p->at++;
            JsonSkipWs(p);
            continue;
        }
        if (c == ']') {
            p->at++;
            break;
        }
        return 0;
    }
    p->depth--;
    return 1;
}

static int JsonParseValue(JsonParser *p, int context)
{
    int c;

    c = JsonPeek(p);
    if (c < 0) return 0;
    if (c == '{') return JsonParseObject(p, context);
    if (c == '[') return JsonParseArray(p);
    if (c == '"') return JsonString(p, 0, 0, 0);
    if (c == '-' || JsonIsDigit(c)) return JsonNumber(p);
    if (JsonLiteral(p, "true")) return 1;
    if (JsonLiteral(p, "false")) return 1;
    if (JsonLiteral(p, "null")) return 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Entree publique                                                     */
/* ------------------------------------------------------------------ */

static void JsonFail(char *diagnostic, int diagnosticSize)
{
    static const char text[] = "provider returned an invalid response";
    int i = 0;

    if (!diagnostic || diagnosticSize <= 0) return;
    while (text[i] && i < diagnosticSize - 1) {
        diagnostic[i] = text[i];
        ++i;
    }
    diagnostic[i] = '\0';
}

VpnVerdict VpnJson_Parse(VpnProvider provider, const char *body, int length,
                         char *diagnostic, int diagnosticSize)
{
    JsonParser parser;
    unsigned int required;

    if (diagnostic && diagnosticSize > 0) diagnostic[0] = '\0';
    if (!body || length <= 0 || length > VPNJSON_MAX_BODY) {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    if (provider != VPN_PROVIDER_VPNAPI && provider != VPN_PROVIDER_IPAPI) {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }

    memset(&parser, 0, sizeof(parser));
    parser.body = body;
    parser.length = length;
    parser.provider = provider;

    JsonSkipWs(&parser);
    if (JsonPeek(&parser) != '{') {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    if (!JsonParseObject(&parser, CTX_ROOT)) {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    JsonSkipWs(&parser);
    if (parser.at != parser.length) {               /* donnees apres la racine */
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    if (parser.rootForbidden) {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    if (provider == VPN_PROVIDER_VPNAPI) {
        if (!parser.securitySeen) {
            JsonFail(diagnostic, diagnosticSize);
            return VPN_VERDICT_UNKNOWN;
        }
        required = 0x0FU;                            /* vpn proxy tor relay */
    } else {
        required = 0x7FU;                            /* 7 booleens ipapi.is */
    }
    if ((parser.seenMask & required) != required) {
        JsonFail(diagnostic, diagnosticSize);
        return VPN_VERDICT_UNKNOWN;
    }
    return parser.trueMask != 0U ? VPN_VERDICT_BLOCKED : VPN_VERDICT_ALLOWED;
}
