#ifndef CCXAC_SERVER_H
#define CCXAC_SERVER_H

/*
 * CCxAC - module serveur (qagame).
 * Suivi des joueurs, détection, captures, sanctions et commandes console.
 */

#include "ccxac_common.h"

namespace ccxac {

class Server {
public:
    /* Initialise le sous-système (un appel par démarrage de partie). */
    static void init();
    /* Libère tous les tampons (fin de partie). */
    static void shutdown();
    /* Remet à zéro l'état par carte. */
    static void reset();
    /* Travail par frame serveur. */
    static void frame();
    /* Événements de connexion. */
    static void clientConnect(int clientNum);
    static void clientBegin(int clientNum);
    static void clientDisconnect(int clientNum);
    /* Drapeaux de usercmd (compatibilité clients Nitmod d'origine). */
    static void usercmd(int clientNum, unsigned int flags);
    /* Messages binaires du client. */
    static void handleBinaryMessage(int clientNum, const char* buf, int buflen);
    /* Transport TCP des captures (appelé par ccxac_tcp_server). */
    static bool screenshotTransferPending(int clientNum, int* requestTime);
    static void screenshotTransferProgress(int clientNum);
    static void screenshotTransferReceived(int clientNum, const unsigned char* data, int size);
    /* Demandes de capture. */
    static void requestScreenshot(int clientNum, int quality, const char* reason);
    static void requestScreenshotAll(int quality, const char* reason);
    /* Commandes console et admin en jeu. */
    static bool consoleCommand(const char* command);
    static bool clientCommand(int clientNum, const char* command);
    /* Signale un gamehack confirmé. */
    static void reportGamehack(int clientNum, const char* details);
    /* Affiche l'état. */
    static void printStatus(int clientNum, int recipient);
};

} /* namespace ccxac */

#endif /* CCXAC_SERVER_H */
