#include "net/discovery.h"

#include <network.h>
#include <string.h>

#include "drivers/Logger.h"
#include "net/proto.h"

static bool sendHello(s32 sock, u32 ip)
{
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_len = sizeof(to);
	to.sin_family = AF_INET;
	to.sin_port = htons(kDiscoveryPort);
	to.sin_addr.s_addr = ip;
	s32 r = net_sendto(sock, kHelloDatagram, strlen(kHelloDatagram), 0, (struct sockaddr*)&to, sizeof(to));
	LOG("discovery: hello to %s -> %d", inet_ntoa(to.sin_addr), r);
	return r >= 0;
}

u32 subnetBroadcast(u32 ip)
{
	return htonl(ntohl(ip) | 0xFF);
}

u32 discoverPc(u32 lastIp, int waitMs, int& tcpPort, std::string& host)
{
	s32 sock = net_socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
	if (sock < 0)
	{
		LOG("discovery: socket failed %d", sock);
		return 0;
	}
	u32 yes = 1;
	net_setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
	// Bind before sending: the console's network stack doesn't always deliver replies to an unbound socket.
	struct sockaddr_in local;
	memset(&local, 0, sizeof(local));
	local.sin_len = sizeof(local);
	local.sin_family = AF_INET;
	local.sin_addr.s_addr = INADDR_ANY;
	[[maybe_unused]] s32 bound = net_bind(sock, (struct sockaddr*)&local, sizeof(local));
	LOG("discovery: bind -> %d", bound);

	if (lastIp)
		sendHello(sock, lastIp);
	// The subnet's own broadcast (x.y.z.255) reaches the PC where 255.255.255.255 doesn't (real Wii, many routers).
	// shortcut: assumes a /24 network, the usual home setup; read the netmask from if_config if a user needs another.
	u32 self = net_gethostip();
	if (self)
		sendHello(sock, subnetBroadcast(self));
	sendHello(sock, INADDR_BROADCAST);

	u32 found = 0;
	struct pollsd pd = {sock, POLLIN, 0};
	while (!found && net_poll(&pd, 1, waitMs) > 0)
	{
		char reply[256];
		struct sockaddr_in from;
		socklen_t len = sizeof(from);
		s32 n = net_recvfrom(sock, reply, sizeof(reply), 0, (struct sockaddr*)&from, &len);
		LOG("discovery: reply %d bytes from %s", n, inet_ntoa(from.sin_addr));
		if (n > 0 && parseHere(std::string(reply, (size_t)n), tcpPort, host))
			found = from.sin_addr.s_addr;
	}
	net_close(sock);
	return found;
}
