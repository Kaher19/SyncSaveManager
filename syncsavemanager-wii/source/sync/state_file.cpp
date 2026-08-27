#include "sync/state_file.h"

StateMap parseState(const std::string& text)
{
	StateMap out;
	size_t start = 0;
	while (start < text.size())
	{
		size_t end = text.find('\n', start);
		std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
		start = end == std::string::npos ? text.size() : end + 1;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		size_t eq = line.find('=');
		if (eq != std::string::npos && eq > 0)
			out[line.substr(0, eq)] = line.substr(eq + 1);
	}
	return out;
}

std::string formatState(const StateMap& state)
{
	std::string out;
	for (const auto& kv : state)
		if (!kv.first.empty() && kv.first.find_first_of("=\n") == std::string::npos && kv.second.find('\n') == std::string::npos)
			out += kv.first + "=" + kv.second + "\n";
	return out;
}
