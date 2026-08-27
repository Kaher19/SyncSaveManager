#include "net/discovery.h"

#include <network.h>
#include <string.h>

#include "net/proto.h"

static bool sendHello(s32 sock, u32 ip)
{
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_len = sizeof(to);
	to.sin_family = AF_INET;
	to.sin_port = htons(kDiscoveryPort);
	to.sin_addr.s_addr = ip;
	return net_sendto(sock, kHelloDatagram, strlen(kHelloDatagram), 0, (struct sockaddr*)&to, sizeof(to)) >= 0;
}

u32 discoverPc(u32 lastIp, int waitMs, int& tcpPort, std::string& host)
{
	s32 sock = net_socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
	if (sock < 0)
		return 0;
	u32 yes = 1;
	net_setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));

	if (lastIp)
		sendHello(sock, lastIp);
	sendHello(sock, INADDR_BROADCAST);

	u32 found = 0;
	struct pollsd pd = {sock, POLLIN, 0};
	while (!found && net_poll(&pd, 1, waitMs) > 0)
	{
		char reply[256];
		struct sockaddr_in from;
		socklen_t len = sizeof(from);
		s32 n = net_recvfrom(sock, reply, sizeof(reply), 0, (struct sockaddr*)&from, &len);
		if (n > 0 && parseHere(std::string(reply, (size_t)n), tcpPort, host))
			found = from.sin_addr.s_addr;
	}
	net_close(sock);
	return found;
}
