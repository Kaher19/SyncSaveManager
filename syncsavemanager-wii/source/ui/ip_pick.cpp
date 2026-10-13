#include "ui/ip_pick.h"

#include <stdio.h>

void IpPick::step(int delta) { octet[field] = (uint8_t)((octet[field] + delta % 256 + 256) % 256); }

void IpPick::move(int delta)
{
	field += delta;
	field = field < 0 ? 0 : field > 3 ? 3 : field;
}

std::string IpPick::text() const
{
	char buf[16];
	snprintf(buf, sizeof(buf), "%u.%u.%u.%u", octet[0], octet[1], octet[2], octet[3]);
	return buf;
}

uint32_t IpPick::address() const
{
	return (uint32_t)octet[0] << 24 | (uint32_t)octet[1] << 16 | (uint32_t)octet[2] << 8 | octet[3];
}

IpPick ipPickFrom(const std::string& dotted)
{
	IpPick p;
	unsigned a, b, c, d;
	char extra;
	if (sscanf(dotted.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 && a < 256 && b < 256 && c < 256 && d < 256)
	{
		p.octet[0] = (uint8_t)a;
		p.octet[1] = (uint8_t)b;
		p.octet[2] = (uint8_t)c;
		p.octet[3] = (uint8_t)d;
	}
	return p;
}
