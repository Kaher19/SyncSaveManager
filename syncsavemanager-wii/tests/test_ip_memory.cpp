// Host tests for source/net/ip_memory.cpp: main IP, recent IPs, search countdown (SPEC-offline-home-sounds-ip-memory).
#include "net/ip_memory.h"
#include "check.h"

static std::string join(const std::vector<std::string>& v)
{
	std::string s;
	for (const std::string& x : v)
		s += (s.empty() ? "" : ",") + x;
	return s;
}

int main()
{
	// 1.1.0 state: last_ip becomes main_ip and the first recent entry.
	StateMap old = {{"last_ip", "192.168.1.20"}};
	CHECK(migrateIp(old));
	CHECK_EQ(old["main_ip"], std::string("192.168.1.20"));
	CHECK_EQ(old["recent_ips"], std::string("192.168.1.20"));
	CHECK(old.find("last_ip") == old.end());
	CHECK(!migrateIp(old)); // nothing left to migrate

	StateMap empty;
	CHECK(!migrateIp(empty));
	CHECK(recentIps(empty, "").empty());

	// Newest first, deduped, at most 3; main_ip follows the last success.
	StateMap s;
	rememberIp(s, "10.0.0.1");
	rememberIp(s, "10.0.0.2");
	rememberIp(s, "10.0.0.3");
	CHECK_EQ(s["recent_ips"], std::string("10.0.0.3,10.0.0.2,10.0.0.1"));
	rememberIp(s, "10.0.0.4");
	CHECK_EQ(s["recent_ips"], std::string("10.0.0.4,10.0.0.3,10.0.0.2"));
	rememberIp(s, "10.0.0.2");
	CHECK_EQ(s["recent_ips"], std::string("10.0.0.2,10.0.0.4,10.0.0.3"));
	CHECK_EQ(s["main_ip"], std::string("10.0.0.2"));

	// The picker: at most 2, never the IP in the selector.
	CHECK_EQ(join(recentIps(s, "10.0.0.2")), std::string("10.0.0.4,10.0.0.3"));
	CHECK_EQ(join(recentIps(s, "10.0.0.4")), std::string("10.0.0.2,10.0.0.3"));
	CHECK_EQ(join(recentIps(s, "1.2.3.4")), std::string("10.0.0.2,10.0.0.4"));
	StateMap one;
	rememberIp(one, "10.0.0.9");
	CHECK(recentIps(one, "10.0.0.9").empty());

	// Search countdown: 12 s per try; "not found" once the first try runs out; retries count from 2.
	SearchClock c = searchClock(0);
	CHECK_EQ(c.secondsLeft, 12);
	CHECK_EQ(c.retry, 1);
	CHECK(!c.notFound);
	c = searchClock(11);
	CHECK_EQ(c.secondsLeft, 1);
	CHECK(!c.notFound);
	c = searchClock(12);
	CHECK_EQ(c.secondsLeft, 12);
	CHECK_EQ(c.retry, 2);
	CHECK(c.notFound);
	c = searchClock(30);
	CHECK_EQ(c.secondsLeft, 6);
	CHECK_EQ(c.retry, 3);
	CHECK(c.notFound);

	return checkReport("test_ip_memory");
}
