#include "tcp_debug_server.h"

namespace gbarecomp::debug {
TcpDebugServer::TcpDebugServer() = default;
TcpDebugServer::~TcpDebugServer() = default;
bool TcpDebugServer::run(int, const Context&) { return false; }
void TcpDebugServer::stop() {}
}  // namespace gbarecomp::debug
