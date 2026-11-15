#ifndef CCXAC_TCP_SERVER_H
#define CCXAC_TCP_SERVER_H

/*
 * CCxAC - serveur TCP (qagame).
 * Écoute sur le même port que le serveur de jeu (net_port), en TCP,
 * et reçoit les captures d'écran envoyées par les clients.
 */

#include "ccxac_tcp.h"

namespace ccxac {

/* État d'une connexion TCP cliente */
typedef struct {
    ccxac_socket_t      socket;
    ccxacTcpState_t     state;
    int                 clientNum;          /* slot de jeu (-1 si inconnu) */
    char                clientIP[64];
    unsigned short      clientPort;

    /* Tampon de réception de la capture */
    unsigned char*      ssBuffer;
    unsigned int        ssSize;             /* taille totale attendue */
    unsigned int        ssReceived;         /* octets reçus */
    int                 ssQuality;          /* qualité JPEG */
    int                 ssRequestTime;      /* demande en attente sur le canal de jeu */

    /* Tampon pour les messages partiels */
    unsigned char       recvBuffer[CCXAC_TCP_RECV_BUFFER];
    int                 recvBufferLen;

    int                 connectTime;
    int                 lastActivityTime;
} ccxacTcpClientConn_t;

#define CCXAC_TCP_MAX_CLIENTS   64
#define CCXAC_TCP_TIMEOUT       30000       /* 30 secondes */

class TcpServer {
public:
    /* Démarre le serveur TCP sur le port donné. */
    static bool start(int port);
    /* Arrête le serveur TCP. */
    static void stop();
    /* Traitement par frame serveur. */
    static void frame();
    static bool isRunning();
    static int  getPort();
    /* Ferme la connexion d'un client (par numéro de slot). */
    static void disconnectClient(int clientNum);

private:
    static void acceptConnections();
    static void processClients();
    static void processClientData(ccxacTcpClientConn_t* conn);
    static void handleHandshake(ccxacTcpClientConn_t* conn, const ccxacTcpHandshake_t* handshake);
    static void handleScreenshotStart(ccxacTcpClientConn_t* conn, const ccxacTcpSsStart_t* ssStart);
    static void handleScreenshotData(ccxacTcpClientConn_t* conn, const unsigned char* data, int dataLen);
    static void handleScreenshotEnd(ccxacTcpClientConn_t* conn);
    static void sendAck(ccxacTcpClientConn_t* conn);
    static void closeClient(ccxacTcpClientConn_t* conn);
    static void checkTimeouts();
    static ccxacTcpClientConn_t* findClientByNum(int clientNum);
};

} /* namespace ccxac */

#endif /* CCXAC_TCP_SERVER_H */
