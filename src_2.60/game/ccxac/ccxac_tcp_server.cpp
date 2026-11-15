#include "ccxac_tcp_server.h"
#include "ccxac_server.h"
#include "ccxac_gbridge.h"
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cstdarg>

namespace ccxac {

/* ------------------------------------------------------------------------- */
/* Etat du module                                                            */
/* ------------------------------------------------------------------------- */

static bool                  tcpInitialized = false;
static ccxac_socket_t        listenSocket = CCXAC_INVALID_SOCKET;
static int                   serverPort = 0;
static ccxacTcpClientConn_t  clients[CCXAC_TCP_MAX_CLIENTS];

static void tcpPrint(const char* fmt, ...) {
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    CCxAC_GPrint(msg);
}

/* Taille maximale d'une capture : la plus petite des deux limites. */
static unsigned int maxScreenshotSize() {
    const unsigned int a = (unsigned int)CCXAC_TCP_MAX_SS_SIZE;
    const unsigned int b = (unsigned int)CCXAC_SS_MAX_SIZE;
    return a < b ? a : b;
}

static bool screenshotStillPending(const ccxacTcpClientConn_t* conn) {
    if (conn->clientNum < 0 || conn->clientNum >= CCxAC_GMaxClients()) return false;
    int requestTime = 0;
    if (!Server::screenshotTransferPending(conn->clientNum, &requestTime)) return false;
    return requestTime == conn->ssRequestTime;
}

static void clearScreenshotTransfer(ccxacTcpClientConn_t* conn) {
    if (conn->ssBuffer) free(conn->ssBuffer);
    conn->ssBuffer = NULL;
    conn->ssSize = conn->ssReceived = 0;
    conn->ssQuality = conn->ssRequestTime = 0;
    conn->state = CCXAC_TCP_STATE_READY;
}

/* ------------------------------------------------------------------------- */

bool TcpServer::start(int port) {
    if (tcpInitialized) return true;

    if (ccxac_socket_init() != 0) {
        tcpPrint("CCxAC TCP: Failed to initialize socket library\n");
        return false;
    }

    listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSocket == CCXAC_INVALID_SOCKET) {
        tcpPrint("CCxAC TCP: Failed to create socket\n");
        ccxac_socket_cleanup();
        return false;
    }

    ccxac_socket_setreuseaddr(listenSocket);
    ccxac_socket_setnonblocking(listenSocket);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((unsigned short)port);

    if (::bind(listenSocket, (struct sockaddr*)&addr, sizeof(addr)) == CCXAC_SOCKET_ERROR) {
        tcpPrint("CCxAC TCP: Failed to bind to port %d (errno %d)\n", port, (int)ccxac_socket_errno);
        ccxac_closesocket(listenSocket);
        listenSocket = CCXAC_INVALID_SOCKET;
        ccxac_socket_cleanup();
        return false;
    }

    if (listen(listenSocket, 10) == CCXAC_SOCKET_ERROR) {
        tcpPrint("CCxAC TCP: Failed to listen on port %d\n", port);
        ccxac_closesocket(listenSocket);
        listenSocket = CCXAC_INVALID_SOCKET;
        ccxac_socket_cleanup();
        return false;
    }

    memset(clients, 0, sizeof(clients));
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        clients[i].socket = CCXAC_INVALID_SOCKET;
        clients[i].state = CCXAC_TCP_STATE_DISCONNECTED;
        clients[i].clientNum = -1;
    }

    serverPort = port;
    tcpInitialized = true;
    return true;
}

void TcpServer::stop() {
    if (!tcpInitialized) return;

    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        if (clients[i].socket != CCXAC_INVALID_SOCKET) closeClient(&clients[i]);
    }

    if (listenSocket != CCXAC_INVALID_SOCKET) {
        ccxac_closesocket(listenSocket);
        listenSocket = CCXAC_INVALID_SOCKET;
    }

    ccxac_socket_cleanup();
    tcpInitialized = false;
    serverPort = 0;
}

void TcpServer::frame() {
    if (!tcpInitialized) return;
    acceptConnections();
    processClients();
    checkTimeouts();
}

bool TcpServer::isRunning() { return tcpInitialized; }

int TcpServer::getPort() { return serverPort; }

void TcpServer::disconnectClient(int clientNum) {
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        if (clients[i].clientNum == clientNum && clients[i].socket != CCXAC_INVALID_SOCKET) {
            closeClient(&clients[i]);
            break;
        }
    }
}

void TcpServer::acceptConnections() {
    struct sockaddr_in clientAddr;
#ifdef _WIN32
    int addrLen = sizeof(clientAddr);
#else
    socklen_t addrLen = sizeof(clientAddr);
#endif

    ccxac_socket_t clientSocket = accept(listenSocket, (struct sockaddr*)&clientAddr, &addrLen);
    if (clientSocket == CCXAC_INVALID_SOCKET) return;

    ccxacTcpClientConn_t* conn = NULL;
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        if (clients[i].socket == CCXAC_INVALID_SOCKET) {
            conn = &clients[i];
            break;
        }
    }

    if (!conn) {
        tcpPrint("CCxAC TCP: Max clients reached, rejecting connection\n");
        ccxac_closesocket(clientSocket);
        return;
    }

    memset(conn, 0, sizeof(*conn));
    conn->socket = clientSocket;
    conn->state = CCXAC_TCP_STATE_CONNECTED;
    conn->clientNum = -1;   /* inconnu avant le handshake */
    conn->connectTime = CCxAC_GGameTime();
    conn->lastActivityTime = conn->connectTime;

    inet_ntop(AF_INET, &clientAddr.sin_addr, conn->clientIP, sizeof(conn->clientIP));
    conn->clientPort = ntohs(clientAddr.sin_port);

    ccxac_socket_setnonblocking(clientSocket);
    ccxac_socket_setnodelay(clientSocket);
}

void TcpServer::processClients() {
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        ccxacTcpClientConn_t* conn = &clients[i];
        if (conn->socket == CCXAC_INVALID_SOCKET) continue;

        /* Tampon plein sans message complet : flux invalide. */
        if (conn->recvBufferLen >= CCXAC_TCP_RECV_BUFFER) {
            tcpPrint("CCxAC TCP: Receive buffer overflow from %s:%d\n", conn->clientIP, conn->clientPort);
            closeClient(conn);
            continue;
        }

        int recvLen = (int)recv(conn->socket,
                                (char*)(conn->recvBuffer + conn->recvBufferLen),
                                CCXAC_TCP_RECV_BUFFER - conn->recvBufferLen,
                                0);

        if (recvLen > 0) {
            conn->recvBufferLen += recvLen;
            conn->lastActivityTime = CCxAC_GGameTime();
            processClientData(conn);
        } else if (recvLen == 0) {
            closeClient(conn);   /* fermeture normale par le client */
        } else if (!ccxac_socket_wouldblock()) {
            tcpPrint("CCxAC TCP: Error receiving from %s:%d (errno %d)\n",
                     conn->clientIP, conn->clientPort, (int)ccxac_socket_errno);
            closeClient(conn);
        }
    }
}

void TcpServer::processClientData(ccxacTcpClientConn_t* conn) {
    while (conn->recvBufferLen >= (int)sizeof(ccxacTcpHeader_t)) {
        ccxacTcpHeader_t header;
        memcpy(&header, conn->recvBuffer, sizeof(header));
        const int totalMsgLen = (int)sizeof(ccxacTcpHeader_t) + header.dataLen;

        if (totalMsgLen > CCXAC_TCP_RECV_BUFFER) {
            tcpPrint("CCxAC TCP: Oversized message from %s:%d\n", conn->clientIP, conn->clientPort);
            closeClient(conn);
            return;
        }
        if (conn->recvBufferLen < totalMsgLen) break;   /* attendre la suite */

        unsigned char* data = conn->recvBuffer + sizeof(ccxacTcpHeader_t);

        switch (header.type) {
        case CCXAC_TCP_MSG_HANDSHAKE:
            if (header.dataLen >= sizeof(ccxacTcpHandshake_t)) {
                ccxacTcpHandshake_t hs;
                memcpy(&hs, data, sizeof(hs));
                handleHandshake(conn, &hs);
            }
            break;

        case CCXAC_TCP_MSG_SS_START:
            if (header.dataLen >= sizeof(ccxacTcpSsStart_t)) {
                ccxacTcpSsStart_t st;
                memcpy(&st, data, sizeof(st));
                handleScreenshotStart(conn, &st);
            }
            break;

        case CCXAC_TCP_MSG_SS_DATA:
            handleScreenshotData(conn, data, header.dataLen);
            break;

        case CCXAC_TCP_MSG_SS_END:
            handleScreenshotEnd(conn);
            break;

        case CCXAC_TCP_MSG_DISCONNECT:
            closeClient(conn);
            return;

        default:
            tcpPrint("CCxAC TCP: Unknown message type %d from %s:%d\n",
                     (int)header.type, conn->clientIP, conn->clientPort);
            break;
        }

        /* La clôture d'une preuve peut bannir le client et fermer ce slot. */
        if (conn->socket == CCXAC_INVALID_SOCKET || conn->state == CCXAC_TCP_STATE_DISCONNECTED) return;

        const int remaining = conn->recvBufferLen - totalMsgLen;
        if (remaining > 0) memmove(conn->recvBuffer, conn->recvBuffer + totalMsgLen, (size_t)remaining);
        conn->recvBufferLen = remaining;
    }
}

void TcpServer::handleHandshake(ccxacTcpClientConn_t* conn, const ccxacTcpHandshake_t* handshake) {
    if (handshake->magic != CCXAC_BINARY_MAGIC) {
        tcpPrint("CCxAC TCP: Invalid handshake magic from %s:%d\n", conn->clientIP, conn->clientPort);
        closeClient(conn);
        return;
    }

    const int slot = (int)handshake->clientNum;
    if (slot < 0 || slot >= CCxAC_GMaxClients() || CCxAC_GClientIsBot(slot)) {
        tcpPrint("CCxAC TCP: Invalid client slot %d from %s:%d\n", slot, conn->clientIP, conn->clientPort);
        closeClient(conn);
        return;
    }

    /* L'IP de la connexion doit etre celle du slot annonce. */
    char slotIp[64];
    CCxAC_GClientIp(slot, slotIp, sizeof(slotIp));
    char* colon = strchr(slotIp, ':');
    if (colon) *colon = '\0';
    const bool loopback = !strcmp(conn->clientIP, "127.0.0.1") && (!strcmp(slotIp, "localhost") || !strcmp(slotIp, "127.0.0.1"));
    if (strcmp(slotIp, conn->clientIP) != 0 && !loopback) {
        tcpPrint("CCxAC TCP: Handshake IP mismatch for slot %d (%s, slot IP %s)\n", slot, conn->clientIP, slotIp);
        closeClient(conn);
        return;
    }

    conn->clientNum = slot;
    conn->state = CCXAC_TCP_STATE_READY;
    sendAck(conn);
}

void TcpServer::handleScreenshotStart(ccxacTcpClientConn_t* conn, const ccxacTcpSsStart_t* ssStart) {
    if (conn->state != CCXAC_TCP_STATE_READY) {
        tcpPrint("CCxAC TCP: Screenshot start in wrong state from %s:%d\n", conn->clientIP, conn->clientPort);
        return;
    }

    /* Les donnees ne servent qu'a une demande de capture en attente. */
    int requestTime = 0;
    if (!Server::screenshotTransferPending(conn->clientNum, &requestTime)) return;

    if (!ssStart->totalSize || ssStart->totalSize > maxScreenshotSize()) {
        tcpPrint("CCxAC TCP: Screenshot size rejected (%u bytes) from client %d\n",
                 ssStart->totalSize, conn->clientNum);
        return;
    }

    clearScreenshotTransfer(conn);
    conn->ssBuffer = (unsigned char*)malloc(ssStart->totalSize);
    if (!conn->ssBuffer) {
        tcpPrint("CCxAC TCP: Failed to allocate screenshot buffer (%u bytes)\n", ssStart->totalSize);
        return;
    }

    conn->ssSize = ssStart->totalSize;
    conn->ssReceived = 0;
    conn->ssQuality = ssStart->quality;
    conn->ssRequestTime = requestTime;
    conn->state = CCXAC_TCP_STATE_TRANSFERRING;
}

void TcpServer::handleScreenshotData(ccxacTcpClientConn_t* conn, const unsigned char* data, int dataLen) {
    if (conn->state != CCXAC_TCP_STATE_TRANSFERRING || !conn->ssBuffer) return;
    if (!screenshotStillPending(conn)) {
        clearScreenshotTransfer(conn);
        return;
    }
    if (!data || dataLen <= 0) return;

    if (conn->ssReceived > conn->ssSize || (unsigned int)dataLen > conn->ssSize - conn->ssReceived) {
        clearScreenshotTransfer(conn);
        return;
    }

    memcpy(conn->ssBuffer + conn->ssReceived, data, (size_t)dataLen);
    conn->ssReceived += (unsigned int)dataLen;
    Server::screenshotTransferProgress(conn->clientNum);
}

void TcpServer::handleScreenshotEnd(ccxacTcpClientConn_t* conn) {
    if (conn->state != CCXAC_TCP_STATE_TRANSFERRING || !conn->ssBuffer) return;
    if (!screenshotStillPending(conn)) {
        clearScreenshotTransfer(conn);
        return;
    }

    if (conn->ssReceived != conn->ssSize) {
        tcpPrint("CCxAC TCP: Screenshot incomplete from client %d (%u/%u bytes)\n",
                 conn->clientNum, conn->ssReceived, conn->ssSize);
        clearScreenshotTransfer(conn);
        return;
    }

    /* On detache le tampon et on acquitte avant les rappels : la fin de la
     * preuve peut deconnecter le client et fermer ce slot TCP. */
    const int clientNum = conn->clientNum;
    const unsigned int size = conn->ssSize;
    unsigned char* data = conn->ssBuffer;
    conn->ssBuffer = NULL;
    clearScreenshotTransfer(conn);
    sendAck(conn);

    Server::screenshotTransferReceived(clientNum, data, (int)size);
    free(data);
}

void TcpServer::sendAck(ccxacTcpClientConn_t* conn) {
    ccxacTcpHeader_t header;
    header.type = CCXAC_TCP_MSG_SS_ACK;
    header.flags = 0;
    header.dataLen = 0;

    const int sent = (int)send(conn->socket, (const char*)&header, sizeof(header), 0);
    if (sent != (int)sizeof(header))
        tcpPrint("CCxAC TCP: Failed to send ACK to %s:%d\n", conn->clientIP, conn->clientPort);
}

void TcpServer::closeClient(ccxacTcpClientConn_t* conn) {
    if (conn->socket != CCXAC_INVALID_SOCKET) {
        ccxac_closesocket(conn->socket);
        conn->socket = CCXAC_INVALID_SOCKET;
    }

    clearScreenshotTransfer(conn);

    conn->state = CCXAC_TCP_STATE_DISCONNECTED;
    conn->clientNum = -1;
    conn->recvBufferLen = 0;
}

void TcpServer::checkTimeouts() {
    const int now = CCxAC_GGameTime();
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        ccxacTcpClientConn_t* conn = &clients[i];
        if (conn->socket == CCXAC_INVALID_SOCKET) continue;
        if (now - conn->lastActivityTime > CCXAC_TCP_TIMEOUT) closeClient(conn);
    }
}

ccxacTcpClientConn_t* TcpServer::findClientByNum(int clientNum) {
    for (int i = 0; i < CCXAC_TCP_MAX_CLIENTS; i++) {
        if (clients[i].clientNum == clientNum && clients[i].socket != CCXAC_INVALID_SOCKET)
            return &clients[i];
    }
    return NULL;
}

} /* namespace ccxac */
