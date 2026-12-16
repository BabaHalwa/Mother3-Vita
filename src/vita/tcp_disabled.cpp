#include "tcp_debug_server.h"

namespace gbarecomp::debug {
TcpDebugServer::TcpDebugServer() = default;
TcpDebugServer::~TcpDebugServer() = default;
bool TcpDebugServer::run(int, const Context&) { return false; }
void TcpDebugServer::stop() {}
#ifdef MOTHER3_MODERN_HLE
std::string TcpDebugServer::execute(const Context&, const std::string&) { return {}; }
#endif
}  // namespace gbarecomp::debug
