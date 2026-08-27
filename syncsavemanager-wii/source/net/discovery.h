#pragma once

#include <gctypes.h>
#include <string>

// UDP discovery (docs/protocol.md). Port is provisional.
constexpr unsigned short kDiscoveryPort = 48200;

// Sends HELLO to `lastIp` (if non-zero) and to the broadcast address, then waits up to
// `waitMs` for a HERE reply. Returns the PC's IP (network byte order) or 0.
u32 discoverPc(u32 lastIp, int waitMs, int& tcpPort, std::string& host);
