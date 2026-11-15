#ifndef CCXAC_CLIENT_H
#define CCXAC_CLIENT_H

/*
 * CCxAC - module client.
 * Capture d'écran, battement de cœur, anti-falsification et canal binaire.
 */

#include "../game/ccxac/ccxac_common.h"

namespace ccxac {

class Client {
public:
    /* Initialise l'état client (appelé à chaque CG_Init). */
    static void init();
    /* Libère tout l'état client. */
    static void shutdown();
    /* Travail par frame (capture différée, envois bornés, heartbeat). */
    static void frame();
    /* Envoie un battement de cœur au serveur. */
    static void sendHeartbeat();
    /* Traite une demande de capture (qualité). */
    static void handleScreenshotRequest(int quality);
    /* Capture puis compresse la frame courante. */
    static void captureScreenshot(int quality);
    /* Découpe et envoie le JPEG par le canal binaire. */
    static void sendScreenshotData(const void* data, int size);
    /* Signale la fin de l'envoi d'une capture. */
    static void sendScreenshotComplete();
    /* Répond à une liste de cvars demandée par le serveur. */
    static void handleCvarRequest(const char* names, int length);
    /* Traite un message binaire du serveur. */
    static void handleBinaryMessage(const char* buf, int buflen);
    /* Envoie un message binaire au serveur. */
    static void sendBinaryMessage(ccxacMessageType_t type, const void* data, int dataLen);
    /* Indique si le serveur a annoncé CCxAC actif. */
    static int isEnabled();
    /* Indique si le serveur demande le scan des modules. */
    static int isModuleScanEnabled();
    /* Indique si le serveur demande l'anti-falsification. */
    static int isAntiTamperEnabled();
    /* Version du module client. */
    static const char* getVersion();
private:
    /* Compresse un tampon RGB en JPEG (stb_image_write). */
    static void compressScreenshot(const unsigned char* rawData, int width, int height,
                                   int quality, unsigned char** outData, int* outSize);
};

} /* namespace ccxac */

#endif /* CCXAC_CLIENT_H */
