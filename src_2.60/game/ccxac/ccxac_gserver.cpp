#include "ccxac_server.h"
#include "ccxac_gserver.h"

extern "C" {
void CCxAC_ServerInit(void) { ccxac::Server::init(); }
void CCxAC_ServerShutdown(void) { ccxac::Server::shutdown(); }
void CCxAC_ServerReset(void) { ccxac::Server::reset(); }
void CCxAC_ServerFrame(void) { ccxac::Server::frame(); }
void CCxAC_ServerClientConnect(int n) { ccxac::Server::clientConnect(n); }
void CCxAC_ServerClientBegin(int n) { ccxac::Server::clientBegin(n); }
void CCxAC_ServerClientDisconnect(int n) { ccxac::Server::clientDisconnect(n); }
void CCxAC_ServerUsercmd(int n, unsigned int flags) { ccxac::Server::usercmd(n, flags); }
void CCxAC_ServerMessage(int n, const char *buf, int len) { ccxac::Server::handleBinaryMessage(n, buf, len); }
int CCxAC_ServerConsoleCommand(const char *line) { return ccxac::Server::consoleCommand(line) ? 1 : 0; }
}
