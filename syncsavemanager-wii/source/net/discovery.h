#pragma once

// UDP discovery (ecosystem spec §5.1). Port is provisional.
constexpr unsigned short kDiscoveryPort = 48200;

// Broadcasts "SYNCSAVEMANAGER_HELLO v1" on the LAN. Needs the network up.
// Returns false if the socket could not be created or the send failed.
bool discoveryBroadcastHello();
