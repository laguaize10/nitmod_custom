/*
 * vpnguard/vpn_util.c
 *
 * Implementation C90 des helpers de vpnguard. Aucune dependance au jeu,
 * aucune allocation dynamique, aucun formateur C99 (pas de snprintf).
 */
#include "vpn_util.h"

#include <limits.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/time.h>
#include <time.h>
#endif

#define VPNUTIL_WORK_TEXT 96

/* ------------------------------------------------------------------ */
/* Helpers internes                                                    */
/* ------------------------------------------------------------------ */

static int VpnUtilIsDigit(char c)
{
    return c >= '0' && c <= '9';
}

static int VpnUtilHexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int VpnUtilValidPort(const char *port)
{
    unsigned int value = 0U;
    int length;
    int i;

    if (!port) return 0;
    length = (int)strlen(port);
    if (length <= 0 || length > 5) return 0;
    for (i = 0; i < length; ++i) {
        if (!VpnUtilIsDigit(port[i])) return 0;
        value = value * 10U + (unsigned int)(port[i] - '0');
    }
    return value > 0U && value <= 65535U;
}

/* Adresses IPv4 a portee globale uniquement (meme liste que l'interface
 * historique : prive, loopback, CGNAT, lien local, multicast/reserve,
 * documentation, benchmarking). */
static int VpnUtilPublicV4(const unsigned char *p)
{
    if (p[0] == 0 || p[0] == 10 || p[0] == 127 || p[0] >= 224) return 0;
    if (p[0] == 100 && (p[1] & 0xc0) == 64) return 0;
    if (p[0] == 169 && p[1] == 254) return 0;
    if (p[0] == 172 && (p[1] & 0xf0) == 16) return 0;
    if (p[0] == 192 && p[1] == 168) return 0;
    if (p[0] == 192 && p[1] == 0 && (p[2] == 0 || p[2] == 2)) return 0;
    if (p[0] == 198 && (p[1] == 18 || p[1] == 19)) return 0;
    if (p[0] == 198 && p[1] == 51 && p[2] == 100) return 0;
    if (p[0] == 203 && p[1] == 0 && p[2] == 113) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Chaines bornees                                                     */
/* ------------------------------------------------------------------ */

void VpnUtil_Copy(char *dst, int size, const char *src)
{
    int i;

    if (!dst || size <= 0) return;
    if (!src) src = "";
    i = 0;
    while (src[i] && i < size - 1) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

void VpnUtil_Append(char *dst, int size, const char *src)
{
    int at;
    int i;

    if (!dst || size <= 0) return;
    if (!src) src = "";
    at = (int)strlen(dst);
    if (at > size - 1) at = size - 1;
    i = 0;
    while (src[i] && at < size - 1) {
        dst[at] = src[i];
        ++at;
        ++i;
    }
    dst[at] = '\0';
}

void VpnUtil_AppendInt(char *dst, int size, int value)
{
    char digits[16];
    char one[2];
    unsigned int magnitude;
    int count = 0;
    int i;

    if (!dst || size <= 0) return;
    if (value < 0) {
        VpnUtil_Append(dst, size, "-");
        /* Evite tout debordement sur INT_MIN. */
        magnitude = (unsigned int)(-(value + 1)) + 1U;
    } else {
        magnitude = (unsigned int)value;
    }
    do {
        digits[count] = (char)('0' + (int)(magnitude % 10U));
        ++count;
        magnitude /= 10U;
    } while (magnitude != 0U && count < (int)sizeof(digits));
    one[1] = '\0';
    for (i = count - 1; i >= 0; --i) {
        one[0] = digits[i];
        VpnUtil_Append(dst, size, one);
    }
}

void VpnUtil_JoinArgs(const char *const *argv, int first, int argc,
                      char *out, int outSize)
{
    int i;

    if (!out || outSize <= 0) return;
    out[0] = '\0';
    if (!argv || first < 0) return;
    for (i = first; i < argc; ++i) {
        if (i > first) VpnUtil_Append(out, outSize, " ");
        VpnUtil_Append(out, outSize, argv[i]);
    }
}

void VpnUtil_LowerInPlace(char *text)
{
    if (!text) return;
    for (; *text; ++text) {
        if (*text >= 'A' && *text <= 'Z') *text = (char)(*text + 32);
    }
}

int VpnUtil_EqualNoCase(const char *left, const char *right)
{
    char a;
    char b;

    if (!left) left = "";
    if (!right) right = "";
    for (;;) {
        a = *left++;
        b = *right++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return 0;
        if (!a) return 1;
    }
}

/* ------------------------------------------------------------------ */
/* Nombres et pagination                                               */
/* ------------------------------------------------------------------ */

int VpnUtil_ParsePositiveInt(const char *text, int *value)
{
    int result = 0;
    int digit;
    const char *p;

    if (value) *value = 0;
    if (!text || !*text || !value) return 0;
    for (p = text; *p; ++p) {
        if (!VpnUtilIsDigit(*p)) return 0;
        digit = *p - '0';
        if (result > (INT_MAX - digit) / 10) return 0;
        result = result * 10 + digit;
    }
    if (result <= 0) return 0;
    *value = result;
    return 1;
}

int VpnUtil_PageCount(int total)
{
    if (total <= 0) return 1;
    return (total + VPNUTIL_PAGE_SIZE - 1) / VPNUTIL_PAGE_SIZE;
}

int VpnUtil_PageValid(int page, int total)
{
    return page >= 1 && page <= VpnUtil_PageCount(total);
}

/* ------------------------------------------------------------------ */
/* Adresses                                                            */
/* ------------------------------------------------------------------ */

int VpnUtil_NormalizeAddress(const char *raw, char *canonical, int size)
{
    char working[VPNUTIL_WORK_TEXT];
    char address[VPNUTIL_WORK_TEXT];
    char text[VPNUTIL_ADDRESS_TEXT_MAX];
    unsigned char packed[16];
    int length;
    int bracket;
    int colon;
    int i;
    int global;

    if (canonical && size > 0) canonical[0] = '\0';
    if (!raw || !canonical || size <= 0) return 0;
    length = (int)strlen(raw);
    if (length <= 0 || length > 80) return 0;
    if (length + 1 > (int)sizeof(working)) return 0;
    memcpy(working, raw, (size_t)length + 1U);

    if (working[0] == '[') {
        bracket = -1;
        for (i = 1; i < length; ++i) {
            if (working[i] == ']') { bracket = i; break; }
        }
        if (bracket < 0) return 0;
        if (bracket + 1 != length) {
            if (working[bracket + 1] != ':') return 0;
            if (!VpnUtilValidPort(working + bracket + 2)) return 0;
        }
        memcpy(address, working + 1, (size_t)(bracket - 1));
        address[bracket - 1] = '\0';
    } else {
        colon = -1;
        for (i = 0; i < length; ++i) {
            if (working[i] != ':') continue;
            if (colon >= 0) { colon = -2; break; }
            colon = i;
        }
        if (colon == -2) {
            memcpy(address, working, (size_t)length + 1U);
        } else if (colon >= 0) {
            if (!VpnUtilValidPort(working + colon + 1)) return 0;
            memcpy(address, working, (size_t)colon);
            address[colon] = '\0';
        } else {
            memcpy(address, working, (size_t)length + 1U);
        }
    }

    if (address[0] == '\0') return 0;
    memset(packed, 0, sizeof(packed));

    if (inet_pton(AF_INET, address, packed) == 1) {
        if (!VpnUtilPublicV4(packed)) return 0;
        if (!inet_ntop(AF_INET, packed, text, (size_t)sizeof(text))) return 0;
    } else if (inet_pton(AF_INET6, address, packed) == 1) {
        global = 1;
        for (i = 0; i < 10; ++i) {
            if (packed[i] != 0) { global = 0; break; }
        }
        if (global && packed[10] == 0xff && packed[11] == 0xff) {
            if (!VpnUtilPublicV4(packed + 12)) return 0;
            if (!inet_ntop(AF_INET, packed + 12, text, (size_t)sizeof(text))) return 0;
        } else {
            if ((packed[0] & 0xe0) != 0x20) return 0;
            if (packed[0] == 0x20 && packed[1] == 0x01 &&
                packed[2] == 0x0d && packed[3] == 0xb8) return 0;
            if (!inet_ntop(AF_INET6, packed, text, (size_t)sizeof(text))) return 0;
        }
    } else {
        return 0;
    }

    VpnUtil_Copy(canonical, size, text);
    return canonical[0] != '\0';
}

int VpnUtil_ParseIpv4(const char *text, unsigned int *address)
{
    unsigned int result = 0U;
    unsigned int octet;
    int length;
    int at;
    int begin;
    int part;

    if (address) *address = 0U;
    if (!text || !address) return 0;
    length = (int)strlen(text);
    if (length <= 0 || length > 15) return 0;
    at = 0;
    for (part = 0; part < 4; ++part) {
        begin = at;
        octet = 0U;
        while (at < length && VpnUtilIsDigit(text[at])) {
            octet = octet * 10U + (unsigned int)(text[at] - '0');
            ++at;
            if (octet > 255U || at - begin > 3) return 0;
        }
        if (at == begin) return 0;
        result = (result << 8) | octet;
        if (part < 3) {
            if (at >= length || text[at] != '.') return 0;
            ++at;
        }
    }
    if (at != length) return 0;
    *address = result;
    return 1;
}

void VpnUtil_FormatIpv4(unsigned int address, char *out, int size)
{
    if (!out || size <= 0) return;
    out[0] = '\0';
    VpnUtil_AppendInt(out, size, (int)((address >> 24) & 255U));
    VpnUtil_Append(out, size, ".");
    VpnUtil_AppendInt(out, size, (int)((address >> 16) & 255U));
    VpnUtil_Append(out, size, ".");
    VpnUtil_AppendInt(out, size, (int)((address >> 8) & 255U));
    VpnUtil_Append(out, size, ".");
    VpnUtil_AppendInt(out, size, (int)(address & 255U));
}

/*
 * Valeur signee 32 bits attendue par ip_list (ip_1/ip_2).
 * Aucune conversion non signee -> signee hors plage n'est effectuee :
 * seules des valeurs <= 0x7FFFFFFF sont converties en long, la branche
 * negative construit le resultat dans le domaine negatif.
 */
long VpnUtil_SignedIpv4(unsigned int address)
{
    unsigned long distance;

    if (address <= 0x7FFFFFFFU) {
        return (long)address;
    }
    /* distance = 2^32 - address, dans [1 .. 2^31] */
    distance = 0xFFFFFFFFUL - (unsigned long)address + 1UL;
    /* -distance sans jamais produire 2^31 comme valeur signee positive */
    return -((long)(distance - 1UL)) - 1L;
}

void VpnUtil_EscapeQuery(const char *input, char *out, int outSize)
{
    static const char hex[] = "0123456789ABCDEF";
    const unsigned char *p;
    unsigned char c;
    int written = 0;

    if (!out || outSize <= 0) return;
    out[0] = '\0';
    if (!input) return;
    for (p = (const unsigned char *)input; *p; ++p) {
        c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            if (written + 1 >= outSize) break;
            out[written] = (char)c;
            ++written;
        } else {
            if (written + 3 >= outSize) break;
            out[written] = '%';
            out[written + 1] = hex[c >> 4];
            out[written + 2] = hex[c & 15];
            written += 3;
        }
    }
    out[written] = '\0';
}

/* ------------------------------------------------------------------ */
/* NGUID et raisons                                                    */
/* ------------------------------------------------------------------ */

int VpnUtil_NormalizeNguid(const char *guid, char *out, int outSize)
{
    char local[VPNUTIL_NGUID_LEN + 1];
    char c;
    int i;

    if (out && outSize > 0) out[0] = '\0';
    if (!guid || !out) return 0;
    if (outSize < VPNUTIL_NGUID_LEN + 1) return 0;
    if ((int)strlen(guid) != VPNUTIL_NGUID_LEN) return 0;
    for (i = 0; i < VPNUTIL_NGUID_LEN; ++i) {
        c = guid[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))) return 0;
        local[i] = c;
    }
    local[VPNUTIL_NGUID_LEN] = '\0';
    VpnUtil_Copy(out, outSize, local);
    return 1;
}

int VpnUtil_IsLegacyGuid(const char *guid)
{
    int i;

    if (!guid) return 0;
    if ((int)strlen(guid) != VPNUTIL_LEGACY_GUID_LEN) return 0;
    for (i = 0; i < VPNUTIL_LEGACY_GUID_LEN; ++i) {
        if (VpnUtilHexValue(guid[i]) < 0) return 0;
    }
    return 1;
}

int VpnUtil_ValidReason(const char *reason)
{
    int length;
    int i;
    int nonSpace = 0;

    if (!reason) return 0;
    length = (int)strlen(reason);
    if (length <= 0 || length > VPNUTIL_REASON_MAX) return 0;
    for (i = 0; i < length; ++i) {
        if ((unsigned char)reason[i] < 32 || reason[i] == 127) return 0;
        if (reason[i] != ' ') nonSpace = 1;
    }
    return nonSpace;
}

void VpnUtil_DisplayReason(const char *reason, char *out, int outSize)
{
    char one[2];
    unsigned char c;
    int written = 0;

    if (!out || outSize <= 0) return;
    out[0] = '\0';
    if (!reason) return;
    one[1] = '\0';
    while (*reason) {
        if (written >= VPNUTIL_REASON_DISPLAY_MAX) {
            VpnUtil_Append(out, outSize, "...");
            return;
        }
        c = (unsigned char)*reason;
        ++reason;
        if (c < 32 || c == 127) c = (unsigned char)' ';
        one[0] = (char)c;
        VpnUtil_Append(out, outSize, one);
        ++written;
    }
}

/* ------------------------------------------------------------------ */
/* Chemins et horloge                                                  */
/* ------------------------------------------------------------------ */

int VpnUtil_ValidPathComponent(const char *text)
{
    int length;
    int i;
    char c;

    if (!text) return 0;
    length = (int)strlen(text);
    if (length <= 0 || length > VPNUTIL_PATH_MAX) return 0;
    if (length == 1 && text[0] == '.') return 0;
    if (length == 2 && text[0] == '.' && text[1] == '.') return 0;
    for (i = 0; i < length; ++i) {
        c = text[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    }
    return 1;
}

unsigned long VpnUtil_MonotonicMs(void)
{
#if defined(_WIN32)
    /* GetTickCount boucle a 2^32 ms ; les differences non signees restent
     * correctes pour tout intervalle inferieur a ~24 jours. */
    return (unsigned long)GetTickCount();
#else
#if defined(CLOCK_MONOTONIC)
    {
        struct timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
            return (unsigned long)ts.tv_sec * 1000UL +
                   (unsigned long)(ts.tv_nsec / 1000000L);
        }
    }
#endif
    {
        struct timeval tv;
        if (gettimeofday(&tv, NULL) == 0) {
            return (unsigned long)tv.tv_sec * 1000UL +
                   (unsigned long)(tv.tv_usec / 1000L);
        }
    }
    return 0UL;
#endif
}
