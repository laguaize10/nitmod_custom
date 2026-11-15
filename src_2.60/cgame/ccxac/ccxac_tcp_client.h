#ifndef CCXAC_TCP_CLIENT_H
#define CCXAC_TCP_CLIENT_H

/*
 * CCxAC - client TCP (cgame).
 * Se connecte au serveur sur le même port que le jeu (net_port), en TCP,
 * et lui envoie les captures d'écran par morceaux.
 */

#include "../game/ccxac/ccxac_tcp.h"

namespace ccxac {

class TcpClient {
public:
    /* Connexion asynchrone au serveur. */
    static bool connect(const char* serverIP, int port);
    /* Ferme la connexion et libère les tampons. */
    static void disconnect();
    /* Traitement par frame client. */
    static void frame();

    static bool isConnected();
    static bool isReady();
    static bool isTransferring();

    /* Copie la capture et l'envoie par morceaux ; false si le TCP n'est pas prêt. */
    static bool sendScreenshot(const unsigned char* data, int size, int quality);

private:
    static void processConnecting();
    static void sendHandshake();
    static void processConnected();
    static void processReceive();
    static bool queueMessage(ccxacTcpMessageType_t type, const void* data, int dataLen);
    static bool flushOutput();
    static void clearTransfer();
};

} /* namespace ccxac */

#endif /* CCXAC_TCP_CLIENT_H */
