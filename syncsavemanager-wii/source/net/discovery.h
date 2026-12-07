#pragma once

#include <gctypes.h>
#include <string>

// UDP discovery (docs/protocol.md). Port is provisional.
constexpr unsigned short kDiscoveryPort = 48200;

// x.y.z.255 for an address x.y.z.w (network byte order in and out).
u32 subnetBroadcast(u32 ip);

// Sends HELLO to `lastIp` (if non-zero), the subnet broadcast and 255.255.255.255, then waits up to
// `waitMs` for a HERE reply. Returns the PC's IP (network byte order) or 0.
u32 discoverPc(u32 lastIp, int waitMs, int& tcpPort, std::string& host);
