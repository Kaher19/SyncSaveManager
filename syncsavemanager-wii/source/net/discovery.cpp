#include "net/discovery.h"

#include <network.h>
#include <string.h>

static const char kHello[] = "SYNCSAVEMANAGER_HELLO v1\n";

bool discoveryBroadcastHello()
{
	static s32 sock = -1;
	if (sock < 0)
	{
		sock = net_socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
		if (sock < 0)
			return false;
		u32 yes = 1;
		net_setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
	}

	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_len = sizeof(to);
	to.sin_family = AF_INET;
	to.sin_port = htons(kDiscoveryPort);
	to.sin_addr.s_addr = INADDR_BROADCAST;

	return net_sendto(sock, kHello, sizeof(kHello) - 1, 0, (struct sockaddr*)&to, sizeof(to)) >= 0;
}
