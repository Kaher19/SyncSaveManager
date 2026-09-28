#include "net/client.h"
#include "net/entropy.h"

#include <network.h>
#include <string.h>

static const s32 kTimeoutMs = 15000;

bool Connection::open(u32 ip, int port)
{
	close();
	sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if (sock < 0)
		return false;
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_len = sizeof(to);
	to.sin_family = AF_INET;
	to.sin_port = htons((u16)port);
	to.sin_addr.s_addr = ip;
	if (net_connect(sock, (struct sockaddr*)&to, sizeof(to)) < 0)
	{
		close();
		return false;
	}
	return true;
}

void Connection::close()
{
	if (sock >= 0)
		net_close(sock);
	sock = -1;
	buf.clear();
}

bool Connection::sendBytes(const void* data, size_t n)
{
	const char* p = (const char*)data;
	while (n > 0)
	{
		s32 r = net_send(sock, p, n > 32768 ? 32768 : n, 0);
		if (r <= 0)
			return false;
		p += r;
		n -= (size_t)r;
	}
	return true;
}

bool Connection::sendLine(const std::string& line)
{
	std::string l = line + "\n";
	return sendBytes(l.data(), l.size());
}

bool Connection::fill()
{
	if (sock < 0)
		return false;
	struct pollsd pd = {sock, POLLIN, 0};
	if (net_poll(&pd, 1, kTimeoutMs) <= 0)
		return false;
	char tmp[4096];
	s32 r = net_recv(sock, tmp, sizeof(tmp), 0);
	if (r <= 0)
		return false;
	buf.append(tmp, (size_t)r);
	entropyStir(); // network arrival times are hard to predict
	return true;
}

bool Connection::readLine(std::string& out)
{
	size_t nl;
	while ((nl = buf.find('\n')) == std::string::npos)
		if (buf.size() > 1024 || !fill())
			return false;
	out = buf.substr(0, nl);
	buf.erase(0, nl + 1);
	return true;
}

bool Connection::readExact(void* dst, size_t n)
{
	char* p = (char*)dst;
	while (n > 0)
	{
		if (buf.empty() && !fill())
			return false;
		size_t take = buf.size() < n ? buf.size() : n;
		memcpy(p, buf.data(), take);
		buf.erase(0, take);
		p += take;
		n -= take;
	}
	return true;
}
