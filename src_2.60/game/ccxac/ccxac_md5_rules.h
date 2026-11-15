#ifndef CCXAC_MD5_RULES_H
#define CCXAC_MD5_RULES_H

/* Liste noire MD5 de modules :
 * un hash MD5 de 32 caractères hexadécimaux, suivi d'un libellé facultatif.
 * Aucune dépendance STL : les règles vivent dans un tableau fixe. */

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ccxac {
namespace md5rules {

static const size_t MAX_FILE_BYTES = 1024 * 1024;
static const size_t MAX_RULES = 2048;
static const size_t MAX_MODULE_NAME = 127;
static const size_t MAX_LABEL = 127;

struct Entry {
    char hash[33];
    char label[128];
};

struct Rules {
    unsigned int count;
    Entry entries[MAX_RULES];
};

inline int hexValue(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool normalizeHash(const char* source, size_t length, char* result, size_t resultSize) {
    if (!source || std::strlen(source) != length || resultSize < length + 1) return false;
    for (size_t i = 0; i < length; ++i) {
        const int value = hexValue(static_cast<unsigned char>(source[i]));
        if (value < 0) return false;
        result[i] = "0123456789abcdef"[value];
    }
    result[length] = '\0';
    return true;
}

inline void copyText(char* target, size_t targetSize, const char* source, size_t length) {
    if (!targetSize) return;
    if (length >= targetSize) length = targetSize - 1;
    if (source && length) std::memcpy(target, source, length);
    target[length] = '\0';
}

inline bool validBasename(const char* name) {
    if (!name) return false;
    const size_t length = std::strlen(name);
    if (!length || length > MAX_MODULE_NAME || std::strcmp(name, ".") == 0 ||
        std::strcmp(name, "..") == 0) return false;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':') return false;
    }
    return true;
}

/* Rend un texte sûr pour une ligne de journal (pas de couleur ni de guillemets). */
inline void safeText(const char* source, char* target, size_t targetSize, size_t limit = 255) {
    if (!targetSize) return;
    size_t out = 0;
    if (source) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(source);
             *p && out < limit && out + 1 < targetSize; ++p) {
            const unsigned char c = *p;
            target[out++] = (c < 32 || c == 127 || c == '"' || c == '\\' ||
                             c == ';' || c == '^') ? '_' : static_cast<char>(c);
        }
    }
    target[out] = '\0';
}

inline bool decodeBasename(const char* encoded, char* name, size_t nameSize) {
    if (!encoded || !name || nameSize < MAX_MODULE_NAME + 1) return false;
    const size_t length = std::strlen(encoded);
    if (!length || length > MAX_MODULE_NAME * 2 || (length % 2) != 0) return false;
    char decoded[MAX_MODULE_NAME + 1];
    for (size_t i = 0; i < length; i += 2) {
        const int hi = hexValue(static_cast<unsigned char>(encoded[i]));
        const int lo = hexValue(static_cast<unsigned char>(encoded[i + 1]));
        if (hi < 0 || lo < 0) return false;
        decoded[i / 2] = static_cast<char>((hi << 4) | lo);
    }
    decoded[length / 2] = '\0';
    if (!validBasename(decoded)) return false;
    copyText(name, nameSize, decoded, length / 2);
    return true;
}

inline const Entry* find(const Rules& rules, const char* hash) {
    if (!hash) return NULL;
    for (unsigned int i = 0; i < rules.count; ++i)
        if (std::strcmp(rules.entries[i].hash, hash) == 0) return &rules.entries[i];
    return NULL;
}

/* Analyse transactionnelle : la liste active n'est remplacée qu'en cas de succès. */
inline bool parse(const char* contents, int length, Rules& result,
                  size_t& errorLine, const char*& error) {
    errorLine = 0;
    error = NULL;
    if (!contents || length < 0 || static_cast<size_t>(length) > MAX_FILE_BYTES) {
        error = "fichier absent ou supérieur à 1 Mio";
        return false;
    }
    /* Tampon statique : évite 327 Kio de pile pour une liste de 2048 règles. */
    static Rules parsed;
    parsed.count = 0;
    size_t at = (length >= 3 && std::memcmp(contents, "\xef\xbb\xbf", 3) == 0) ? 3 : 0;
    size_t lineNumber = 0;
    while (at < static_cast<size_t>(length)) {
        ++lineNumber;
        size_t start = at;
        while (at < static_cast<size_t>(length) && contents[at] != '\n') ++at;
        size_t end = at;
        if (at < static_cast<size_t>(length)) ++at;
        errorLine = lineNumber;
        if (end - start > 512) { error = "ligne supérieure à 512 octets"; return false; }
        for (size_t i = start; i < end; ++i) {
            const unsigned char c = static_cast<unsigned char>(contents[i]);
            if ((c < 32 && c != '\r' && c != '\t') || c == 127) {
                error = "caractère de contrôle ou lecture incomplète";
                return false;
            }
        }
        /* Commentaires '#' et '//'. */
        size_t comment = end;
        for (size_t i = start; i < end; ++i) {
            if (contents[i] == '#') { comment = i; break; }
            if (contents[i] == '/' && i + 1 < end && contents[i + 1] == '/') { comment = i; break; }
        }
        end = comment;
        while (start < end && (contents[start] == ' ' || contents[start] == '\t' ||
                               contents[start] == '\r')) ++start;
        while (end > start && (contents[end - 1] == ' ' || contents[end - 1] == '\t' ||
                               contents[end - 1] == '\r')) --end;
        if (start == end) continue;
        size_t space = start;
        while (space < end && contents[space] != ' ' && contents[space] != '\t') ++space;
        char hash[33];
        char token[33];
        const size_t hashLength = space - start;
        if (hashLength != 32) { error = "MD5 hexadécimal de 32 chiffres attendu"; return false; }
        copyText(token, sizeof(token), contents + start, hashLength);
        if (!normalizeHash(token, 32, hash, sizeof(hash))) {
            error = "MD5 hexadécimal de 32 chiffres attendu";
            return false;
        }
        size_t labelStart = space;
        while (labelStart < end && (contents[labelStart] == ' ' || contents[labelStart] == '\t')) ++labelStart;
        if (end - labelStart > MAX_LABEL) { error = "libellé supérieur à 127 octets"; return false; }
        Entry entry;
        copyText(entry.hash, sizeof(entry.hash), hash, 32);
        char rawLabel[128];
        copyText(rawLabel, sizeof(rawLabel), contents + labelStart, end - labelStart);
        char safeLabel[128];
        safeText(rawLabel, safeLabel, sizeof(safeLabel), MAX_LABEL);
        copyText(entry.label, sizeof(entry.label), safeLabel, std::strlen(safeLabel));
        if (parsed.count >= MAX_RULES) { error = "plus de 2048 hashes distincts"; return false; }
        parsed.entries[parsed.count++] = entry;
    }
    std::memcpy(&result, &parsed, sizeof(parsed));
    errorLine = 0;
    error = NULL;
    return true;
}

} /* namespace md5rules */
} /* namespace ccxac */

#endif /* CCXAC_MD5_RULES_H */
