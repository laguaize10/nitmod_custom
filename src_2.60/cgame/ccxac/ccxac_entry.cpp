#include "ccxac_client.h"
#include "ccxac_entry.h"

void CCxAC_ClientInit(void) { ccxac::Client::init(); }
void CCxAC_ClientShutdown(void) { ccxac::Client::shutdown(); }
void CCxAC_ClientFrame(void) { ccxac::Client::frame(); }
void CCxAC_ClientMessage(const char *buf, int buflen) { ccxac::Client::handleBinaryMessage(buf, buflen); }
