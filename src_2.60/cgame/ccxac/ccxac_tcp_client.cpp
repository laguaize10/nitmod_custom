#include "ccxac_tcp_client.h"
#include "ccxac_bridge.h"
#include "../game/ccxac/ccxac_common.h"
#include <cstring>
#include <cstdlib>

namespace ccxac {

/* ------------------------------------------------------------------------- */
/* Etat du module                                                            */
/* ------------------------------------------------------------------------- */

static bool                 socketLibReady = false;
static ccxac_socket_t       clientSocket = CCXAC_INVALID_SOCKET;
static ccxacTcpState_t      clientState = CCXAC_TCP_STATE_DISCONNECTED;
static int                  connectStartTime = 0;
static int                  lastActivityTime = 0;

/* Capture en cours d'envoi (copie privée) */
static unsigned char*       sendBuffer = NULL;
static int                  sendSize = 0;
static int                  sendOffset = 0;
static bool                 endQueued = false;

/* Message en cours d'envoi : un seul à la fois, repris si send() est partiel */
static unsigned char        outBuffer[sizeof(ccxacTcpHeader_t) + CCXAC_TCP_CHUNK_SIZE];
static int                  outLen = 0;
static int                  outOffset = 0;

static unsigned char        recvBuffer[1024];
static int                  recvBufferLen = 0;

#define CCXAC_TCP_CONNECT_TIMEOUT    5000
#define CCXAC_TCP_HANDSHAKE_TIMEOUT  5000

#ifdef MSG_NOSIGNAL
#define CCXAC_SEND_FLAGS MSG_NOSIGNAL
#else
#define CCXAC_SEND_FLAGS 0
#endif

static int maxScreenshotSize() {
    const int a = CCXAC_TCP_MAX_SS_SIZE;
    const int b = CCXAC_SS_MAX_SIZE;
    return a < b ? a : b;
}

/* ------------------------------------------------------------------------- */

bool TcpClient::connect(const char* serverIP, int port) {
    if (!serverIP || !*serverIP || port <= 0 || port > 65535) return false;
    if (clientSocket != CCXAC_INVALID_SOCKET) disconnect();

    if (!socketLibReady) {
        if (ccxac_socket_init() != 0) return false;
        socketLibReady = true;
    }

    clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (clientSocket == CCXAC_INVALID_SOCKET) return false;

    ccxac_socket_setnonblocking(clientSocket);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);

    if (inet_pton(AF_INET, serverIP, &addr.sin_addr) <= 0) {
        /* Pas une IP : résolution DNS (IPv4 uniquement) */
        struct addrinfo hints, *result = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(serverIP, NULL, &hints, &result) != 0 || !result) {
            ccxac_closesocket(clientSocket);
            clientSocket = CCXAC_INVALID_SOCKET;
            return false;
        }
        addr.sin_addr = ((struct sockaddr_in*)result->ai_addr)->sin_addr;
        freeaddrinfo(result);
    }

    if (::connect(clientSocket, (struct sockaddr*)&addr, sizeof(addr)) == CCXAC_SOCKET_ERROR) {
        if (!ccxac_socket_wouldblock()) {
            ccxac_closesocket(clientSocket);
            clientSocket = CCXAC_INVALID_SOCKET;
            return false;
        }
        /* connexion en cours (normal en mode non bloquant) */
    }

    clientState = CCXAC_TCP_STATE_CONNECTING;
    connectStartTime = CCxAC_GameTime();
    lastActivityTime = connectStartTime;
    return true;
}

void TcpClient::disconnect() {
    if (clientSocket != CCXAC_INVALID_SOCKET) {
        /* Au revoir au mieux, sans intercaler dans un message à moitié envoyé */
        if ((clientState == CCXAC_TCP_STATE_READY || clientState == CCXAC_TCP_STATE_CONNECTED) &&
            outOffset >= outLen) {
            ccxacTcpHeader_t header;
            header.type = CCXAC_TCP_MSG_DISCONNECT;
            header.flags = 0;
            header.dataLen = 0;
            send(clientSocket, (const char*)&header, (int)sizeof(header), CCXAC_SEND_FLAGS);
        }
        ccxac_closesocket(clientSocket);
        clientSocket = CCXAC_INVALID_SOCKET;
    }

    clientState = CCXAC_TCP_STATE_DISCONNECTED;
    clearTransfer();
    outLen = outOffset = 0;
    recvBufferLen = 0;
}

void TcpClient::clearTransfer() {
    if (sendBuffer) free(sendBuffer);
    sendBuffer = NULL;
    sendSize = sendOffset = 0;
    endQueued = false;
}

void TcpClient::frame() {
    if (clientSocket == CCXAC_INVALID_SOCKET) return;

    switch (clientState) {
    case CCXAC_TCP_STATE_CONNECTING:
        processConnecting();
        break;

    case CCXAC_TCP_STATE_CONNECTED:
        sendHandshake();
        break;

    case CCXAC_TCP_STATE_HANDSHAKING:
        if (!flushOutput() && clientSocket == CCXAC_INVALID_SOCKET) return;
        processReceive();
        if (clientSocket != CCXAC_INVALID_SOCKET && clientState == CCXAC_TCP_STATE_HANDSHAKING &&
            CCxAC_GameTime() - lastActivityTime > CCXAC_TCP_HANDSHAKE_TIMEOUT)
            disconnect();
        break;

    case CCXAC_TCP_STATE_READY:
    case CCXAC_TCP_STATE_TRANSFERRING:
        processConnected();
        break;

    default:
        break;
    }
}

bool TcpClient::isConnected() {
    return clientSocket != CCXAC_INVALID_SOCKET &&
           clientState != CCXAC_TCP_STATE_DISCONNECTED &&
           clientState != CCXAC_TCP_STATE_ERROR;
}

bool TcpClient::isReady() { return clientState == CCXAC_TCP_STATE_READY; }

bool TcpClient::isTransferring() { return clientState == CCXAC_TCP_STATE_TRANSFERRING; }

/* ------------------------------------------------------------------------- */

void TcpClient::processConnecting() {
    if (CCxAC_GameTime() - connectStartTime > CCXAC_TCP_CONNECT_TIMEOUT) {
        disconnect();
        return;
    }

    fd_set writeSet, errorSet;
    struct timeval tv = {0, 0};
    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(clientSocket, &writeSet);
    FD_SET(clientSocket, &errorSet);

    const int result = select((int)clientSocket + 1, NULL, &writeSet, &errorSet, &tv);
    if (result <= 0) return;

    if (FD_ISSET(clientSocket, &errorSet)) {
        disconnect();
        return;
    }

    if (FD_ISSET(clientSocket, &writeSet)) {
        /* Sous Linux un connect refusé rend aussi le socket "écrivable" */
        int err = 0;
#ifdef _WIN32
        int len = sizeof(err);
#else
        socklen_t len = sizeof(err);
#endif
        if (getsockopt(clientSocket, SOL_SOCKET, SO_ERROR, (char*)&err, &len) != 0 || err != 0) {
            disconnect();
            return;
        }
        ccxac_socket_setnodelay(clientSocket);
        clientState = CCXAC_TCP_STATE_CONNECTED;
        lastActivityTime = CCxAC_GameTime();
    }
}

void TcpClient::sendHandshake() {
    ccxacTcpHandshake_t handshake;
    memset(&handshake, 0, sizeof(handshake));
    handshake.magic = CCXAC_BINARY_MAGIC;
    handshake.clientNum = (unsigned short)CCxAC_ClientNum();

    if (queueMessage(CCXAC_TCP_MSG_HANDSHAKE, &handshake, (int)sizeof(handshake))) {
        clientState = CCXAC_TCP_STATE_HANDSHAKING;
        lastActivityTime = CCxAC_GameTime();
    } else if (clientSocket != CCXAC_INVALID_SOCKET) {
        disconnect();
    }
}

void TcpClient::processConnected() {
    /* Terminer d'abord l'envoi du message précédent */
    if (!flushOutput()) {
        if (clientSocket == CCXAC_INVALID_SOCKET) return;
    } else if (clientState == CCXAC_TCP_STATE_TRANSFERRING) {
        if (sendOffset < sendSize) {
            int chunk = sendSize - sendOffset;
            if (chunk > CCXAC_TCP_CHUNK_SIZE) chunk = CCXAC_TCP_CHUNK_SIZE;
            if (queueMessage(CCXAC_TCP_MSG_SS_DATA, sendBuffer + sendOffset, chunk))
                sendOffset += chunk;
        } else if (!endQueued) {
            if (queueMessage(CCXAC_TCP_MSG_SS_END, NULL, 0)) endQueued = true;
        } else {
            /* SS_END entièrement parti */
            clearTransfer();
            clientState = CCXAC_TCP_STATE_READY;
        }
        if (clientSocket == CCXAC_INVALID_SOCKET) return;
    }

    processReceive();
}

void TcpClient::processReceive() {
    if (clientSocket == CCXAC_INVALID_SOCKET) return;

    const int recvLen = (int)recv(clientSocket,
                                  (char*)(recvBuffer + recvBufferLen),
                                  (int)sizeof(recvBuffer) - recvBufferLen,
                                  0);

    if (recvLen > 0) {
        recvBufferLen += recvLen;
        lastActivityTime = CCxAC_GameTime();

        while (recvBufferLen >= (int)sizeof(ccxacTcpHeader_t)) {
            ccxacTcpHeader_t header;
            memcpy(&header, recvBuffer, sizeof(header));
            const int totalMsgLen = (int)sizeof(ccxacTcpHeader_t) + header.dataLen;

            if (totalMsgLen > (int)sizeof(recvBuffer)) {   /* flux invalide */
                disconnect();
                return;
            }
            if (recvBufferLen < totalMsgLen) break;

            switch (header.type) {
            case CCXAC_TCP_MSG_SS_ACK:
                if (clientState == CCXAC_TCP_STATE_HANDSHAKING) clientState = CCXAC_TCP_STATE_READY;
                break;
            case CCXAC_TCP_MSG_DISCONNECT:
                disconnect();
                return;
            default:
                break;
            }

            const int remaining = recvBufferLen - totalMsgLen;
            if (remaining > 0) memmove(recvBuffer, recvBuffer + totalMsgLen, (size_t)remaining);
            recvBufferLen = remaining;
        }
    } else if (recvLen == 0) {
        disconnect();   /* fermé par le serveur */
    } else if (!ccxac_socket_wouldblock()) {
        disconnect();
    }
}

/* ------------------------------------------------------------------------- */

bool TcpClient::sendScreenshot(const unsigned char* data, int size, int quality) {
    if (clientState != CCXAC_TCP_STATE_READY || outOffset < outLen) return false;
    if (!data || size <= 0 || size > maxScreenshotSize()) return false;

    unsigned char* copy = (unsigned char*)malloc((size_t)size);
    if (!copy) return false;
    memcpy(copy, data, (size_t)size);

    ccxacTcpSsStart_t start;
    start.totalSize = (unsigned int)size;
    start.quality = (unsigned short)quality;
    start.reserved = 0;

    if (!queueMessage(CCXAC_TCP_MSG_SS_START, &start, (int)sizeof(start))) {
        free(copy);
        return false;
    }

    clearTransfer();
    sendBuffer = copy;
    sendSize = size;
    sendOffset = 0;
    endQueued = false;
    clientState = CCXAC_TCP_STATE_TRANSFERRING;
    return true;
}

bool TcpClient::queueMessage(ccxacTcpMessageType_t type, const void* data, int dataLen) {
    if (clientSocket == CCXAC_INVALID_SOCKET) return false;
    if (outOffset < outLen) return false;   /* le message précédent n'est pas parti */
    if (dataLen < 0 || dataLen > CCXAC_TCP_CHUNK_SIZE) return false;

    ccxacTcpHeader_t header;
    header.type = (unsigned char)type;
    header.flags = 0;
    header.dataLen = (unsigned short)dataLen;

    memcpy(outBuffer, &header, sizeof(header));
    if (data && dataLen > 0) memcpy(outBuffer + sizeof(header), data, (size_t)dataLen);
    outLen = (int)sizeof(header) + dataLen;
    outOffset = 0;

    flushOutput();   /* le reste partira aux frames suivantes */
    return clientSocket != CCXAC_INVALID_SOCKET;
}

/* true : plus rien en attente ; false : reste à envoyer (ou connexion fermée) */
bool TcpClient::flushOutput() {
    if (clientSocket == CCXAC_INVALID_SOCKET) return false;

    while (outOffset < outLen) {
        const int sent = (int)send(clientSocket, (const char*)outBuffer + outOffset,
                                   outLen - outOffset, CCXAC_SEND_FLAGS);
        if (sent > 0) {
            outOffset += sent;
            lastActivityTime = CCxAC_GameTime();
        } else if (sent == CCXAC_SOCKET_ERROR && ccxac_socket_wouldblock()) {
            return false;
        } else {
            disconnect();
            return false;
        }
    }

    outLen = outOffset = 0;
    return true;
}

} /* namespace ccxac */
