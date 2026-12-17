/* Adresse MAC du poste pour la cle userinfo "x" (original : GetMacAddress, Linux eth0).
 * Aucun include du jeu ici : evite les conflits de types avec les en-tetes Windows. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <stdio.h>

int CG_NitmodGetMac(char *out, int size) {
    static unsigned char buffer[32768];
    IP_ADAPTER_INFO *a;
    ULONG len = sizeof(buffer);
    const unsigned char *best = NULL;
    int bestRank = 0, i, nonzero;

    if (!out || size < 18) return 0;
    out[0] = 0;
    if (GetAdaptersInfo((IP_ADAPTER_INFO *)buffer, &len) != NO_ERROR) return 0;
    for (a = (IP_ADAPTER_INFO *)buffer; a; a = a->Next) {
        int rank;
        if (a->AddressLength != 6) continue;
        nonzero = 0;
        for (i = 0; i < 6; ++i) if (a->Address[i]) nonzero = 1;
        if (!nonzero || a->Type == 24) continue;          /* 24 = loopback */
        rank = (a->Type == 6 || a->Type == 71) ? 2 : 1;   /* ethernet / wifi d'abord */
        if (rank > bestRank) { best = a->Address; bestRank = rank; }
    }
    if (!best) return 0;
    snprintf(out, size, "%02X-%02X-%02X-%02X-%02X-%02X",
             best[0], best[1], best[2], best[3], best[4], best[5]);
    return 1;
}

int CG_NitmodMinimizeWindow(void) {
    HWND h = GetForegroundWindow();
    if (!h) return 0;
    ShowWindow(h, SW_MINIMIZE);
    return 1;
}
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
int CG_NitmodMinimizeWindow(void) { return 0; }
#include <dirent.h>
#include <stdio.h>
#include <string.h>

static int macRank(const char *name) {
    if (!strcmp(name, "lo") || !strncmp(name, "docker", 6) || !strncmp(name, "veth", 4) ||
        !strncmp(name, "br-", 3) || !strncmp(name, "virbr", 5) || !strncmp(name, "tun", 3) ||
        !strncmp(name, "tap", 3)) return 0;
    if (!strncmp(name, "eth", 3) || !strncmp(name, "en", 2)) return 3;
    if (!strncmp(name, "wl", 2)) return 2;
    return 1;
}

int CG_NitmodGetMac(char *out, int size) {
    DIR *dir;
    struct dirent *e;
    int bestRank = 0;
    char best[64];

    if (!out || size < 18) return 0;
    out[0] = 0;
    best[0] = 0;
    dir = opendir("/sys/class/net");
    if (!dir) return 0;
    while ((e = readdir(dir))) {
        char path[320], line[64];
        FILE *f;
        unsigned v[6];
        int rank, i, nonzero = 0;
        if (e->d_name[0] == '.') continue;
        rank = macRank(e->d_name);
        if (rank <= bestRank) continue;
        snprintf(path, sizeof(path), "/sys/class/net/%s/address", e->d_name);
        f = fopen(path, "r");
        if (!f) continue;
        if (!fgets(line, sizeof(line), f)) { fclose(f); continue; }
        fclose(f);
        if (sscanf(line, "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) continue;
        for (i = 0; i < 6; ++i) if (v[i]) nonzero = 1;
        if (!nonzero) continue;
        snprintf(best, sizeof(best), "%02X-%02X-%02X-%02X-%02X-%02X",
                 v[0] & 255, v[1] & 255, v[2] & 255, v[3] & 255, v[4] & 255, v[5] & 255);
        bestRank = rank;
    }
    closedir(dir);
    if (!bestRank) return 0;
    snprintf(out, size, "%s", best);
    return 1;
}
#else
int CG_NitmodGetMac(char *out, int size) { (void)out; (void)size; return 0; }
int CG_NitmodMinimizeWindow(void) { return 0; }
#endif
