#include "net/ip_memory.h"

static const int kTrySeconds = 12;

static std::vector<std::string> split(const std::string& list)
{
	std::vector<std::string> out;
	size_t start = 0;
	while (start < list.size())
	{
		size_t comma = list.find(',', start);
		if (comma == std::string::npos)
			comma = list.size();
		if (comma > start)
			out.push_back(list.substr(start, comma - start));
		start = comma + 1;
	}
	return out;
}

bool migrateIp(StateMap& state)
{
	auto it = state.find("last_ip");
	if (it == state.end())
		return false;
	std::string ip = it->second;
	state.erase(it);
	if (!ip.empty() && state["main_ip"].empty())
		rememberIp(state, ip);
	return true;
}

void rememberIp(StateMap& state, const std::string& ip)
{
	state["main_ip"] = ip;
	std::string list = ip;
	int kept = 1;
	for (const std::string& old : split(state["recent_ips"]))
		if (old != ip && kept < 3)
		{
			list += "," + old;
			kept++;
		}
	state["recent_ips"] = list;
}

std::vector<std::string> recentIps(const StateMap& state, const std::string& selected)
{
	std::vector<std::string> out;
	auto it = state.find("recent_ips");
	if (it == state.end())
		return out;
	for (const std::string& ip : split(it->second))
		if (ip != selected && out.size() < 2)
			out.push_back(ip);
	return out;
}

SearchClock searchClock(int elapsedSeconds)
{
	return {kTrySeconds - elapsedSeconds % kTrySeconds, elapsedSeconds / kTrySeconds + 1, elapsedSeconds >= kTrySeconds};
}
