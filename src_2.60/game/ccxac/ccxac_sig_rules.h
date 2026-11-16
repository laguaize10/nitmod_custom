/*
 * CCxAC - logique pure de correspondance des signatures de modules
 * (ccxac_cheats.cfg : type,nom,sha1,action). Sans dépendance au moteur :
 * testable seule (voir tests/test_sig_rules.cpp).
 *
 * Politique :
 *   - nom : correspondance EXACTE du nom de fichier (insensible à la casse).
 *           Jamais de sous-chaîne implicite. Un joker (* ou ?) n'est actif
 *           que s'il est écrit explicitement dans la règle.
 *   - SHA1 connu (40 hex) + nom correspondant : détection fiable -> sanction.
 *   - SHA1 "*" (nom seul) : correspondance non confirmée -> journal seulement,
 *           jamais de kick ni de ban.
 *   - nom "*" + SHA1 "*" : règle qui toucherait tout -> invalide, ignorée.
 */
#ifndef CCXAC_SIG_RULES_H
#define CCXAC_SIG_RULES_H

#include <cctype>
#include <cstring>

namespace ccxac {
namespace sigrules {

enum Verdict {
    NO_MATCH = 0,   /* aucune correspondance */
    LOG_ONLY = 1,   /* nom correspondant, empreinte non confirmée : journal, aucune sanction */
    CONFIRMED = 2   /* nom + SHA1 connus : l'action de la règle s'applique */
};

inline bool hasWildcard(const char* s) {
    return s && (std::strchr(s, '*') || std::strchr(s, '?'));
}

/* Joker explicite : '*' = toute suite, '?' = un caractère ; insensible à la casse. */
inline bool globMatch(const char* p, const char* t) {
    while (*p) {
        if (*p == '*') {
            while (*p == '*') ++p;
            if (!*p) return true;
            for (; *t; ++t)
                if (globMatch(p, t)) return true;
            return false;
        }
        if (!*t) return false;
        if (*p != '?' &&
            std::tolower(static_cast<unsigned char>(*p)) != std::tolower(static_cast<unsigned char>(*t)))
            return false;
        ++p;
        ++t;
    }
    return *t == '\0';
}

inline bool equalsNoCase(const char* a, const char* b) {
    while (*a && *b) {
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b)))
            return false;
        ++a;
        ++b;
    }
    return *a == *b;
}

inline bool endsWithNoCase(const char* s, const char* suffix) {
    const size_t sl = std::strlen(s), xl = std::strlen(suffix);
    return sl >= xl && equalsNoCase(s + (sl - xl), suffix);
}

/* ".so" suivi de la fin ou d'un ".<version>" (libGL.so.1) ; ".dll" en fin de nom. */
inline bool isDllName(const char* name) {
    if (endsWithNoCase(name, ".dll")) return true;
    for (const char* p = name; *p; ++p) {
        if (p[0] == '.' && std::tolower(static_cast<unsigned char>(p[1])) == 's' &&
            std::tolower(static_cast<unsigned char>(p[2])) == 'o' && (p[3] == '\0' || p[3] == '.'))
            return true;
    }
    return false;
}

inline bool typeMatches(const char* type, const char* moduleName) {
    if (equalsNoCase(type, "dll")) return isDllName(moduleName);
    if (equalsNoCase(type, "exe")) return endsWithNoCase(moduleName, ".exe");
    if (equalsNoCase(type, "process")) return true;
    return false;
}

inline bool isSha1Hex(const char* s) {
    if (!s || std::strlen(s) != 40) return false;
    for (int i = 0; i < 40; ++i)
        if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
    return true;
}

/* Règle utilisable ? Renvoie un texte d'erreur, ou NULL si la règle est valide. */
inline const char* checkRule(const char* type, const char* name, const char* checksum) {
    if (!equalsNoCase(type, "dll") && !equalsNoCase(type, "exe") && !equalsNoCase(type, "process"))
        return "unknown type";
    if (!name[0]) return "empty name";
    const bool anySha = std::strcmp(checksum, "*") == 0;
    if (!anySha && !isSha1Hex(checksum)) return "SHA1 must be 40 hex digits or *";
    if (anySha && std::strcmp(name, "*") == 0) return "name * with SHA1 * would match every module";
    return NULL;
}

/* digest : SHA1 du module (40 hex) fourni par le client. */
inline Verdict evaluate(const char* ruleType, const char* ruleName, const char* ruleChecksum,
                        const char* moduleName, const char* digest) {
    if (checkRule(ruleType, ruleName, ruleChecksum)) return NO_MATCH;
    if (!typeMatches(ruleType, moduleName)) return NO_MATCH;

    const bool anyName = std::strcmp(ruleName, "*") == 0;
    if (!anyName) {
        const bool nameOk = hasWildcard(ruleName) ? globMatch(ruleName, moduleName)
                                                  : equalsNoCase(ruleName, moduleName);
        if (!nameOk) return NO_MATCH;
    }
    if (std::strcmp(ruleChecksum, "*") == 0) return LOG_ONLY;
    return equalsNoCase(ruleChecksum, digest) ? CONFIRMED : NO_MATCH;
}

/* Supprime espaces, tabulations et retours chariot aux deux extrémités (en place). */
inline void trim(char* s) {
    size_t n = std::strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = '\0';
    size_t lead = 0;
    while (s[lead] == ' ' || s[lead] == '\t') ++lead;
    if (lead) std::memmove(s, s + lead, std::strlen(s + lead) + 1);
}

}  // namespace sigrules
}  // namespace ccxac

#endif
