#include "net/proto.h"

#include <initializer_list>
#include <stdlib.h>

#include "sync/save.h"

const char kHelloDatagram[] = "SYNCSAVEMANAGER_HELLO v1\n";

static bool startsWith(const std::string& s, const char* prefix, size_t& after)
{
	std::string p(prefix);
	if (s.compare(0, p.size(), p) != 0)
		return false;
	after = p.size();
	return true;
}

// Parses a non-empty decimal number from s[pos..] up to the next space or end.
static bool number(const std::string& s, size_t& pos, uint64_t max, uint64_t& out)
{
	size_t start = pos;
	out = 0;
	while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9')
	{
		out = out * 10 + (uint64_t)(s[pos++] - '0');
		if (out > max)
			return false;
	}
	return pos > start;
}

static bool isHash(const std::string& s)
{
	if (s.size() != 64)
		return false;
	for (char c : s)
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return false;
	return true;
}

// Reads a space-terminated token from s[pos..], consuming the space.
static std::string token(const std::string& s, size_t& pos)
{
	size_t end = s.find(' ', pos);
	std::string t = s.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
	pos = end == std::string::npos ? s.size() : end + 1;
	return t;
}

bool parseReply(const std::string& line, Reply& out)
{
	size_t p;
	out = Reply();
	if (line == "OK")
	{
		out.ok = true;
		return true;
	}
	if (startsWith(line, "OK ", p))
	{
		out.ok = true;
		out.rest = line.substr(p);
		return true;
	}
	uint64_t code;
	if (startsWith(line, "ERR ", p) && number(line, p, 999, code))
	{
		out.code = (int)code;
		out.rest = p < line.size() && line[p] == ' ' ? line.substr(p + 1) : "";
		return p == line.size() || line[p] == ' ';
	}
	return false;
}

bool parseListEntry(const std::string& line, ListEntry& out)
{
	size_t p = 0;
	out.id = token(line, p);
	out.hash = token(line, p);
	uint64_t files, bytes;
	if (!isValidId(out.id) || !isHash(out.hash) || !number(line, p, kMaxFiles, files) || p >= line.size() || line[p] != ' ')
		return false;
	p++;
	if (!number(line, p, kMaxBytes, bytes) || p != line.size())
		return false;
	out.files = (uint32_t)files;
	out.bytes = bytes;
	return true;
}

bool parseSaveHeader(const std::string& rest, uint32_t& files, uint64_t& bytes, std::string& hash)
{
	size_t p = 0;
	uint64_t f;
	if (!number(rest, p, kMaxFiles, f) || p >= rest.size() || rest[p++] != ' ')
		return false;
	if (!number(rest, p, kMaxBytes, bytes) || p >= rest.size() || rest[p++] != ' ')
		return false;
	hash = rest.substr(p);
	files = (uint32_t)f;
	return isHash(hash);
}

bool parseFrameHeader(const std::string& line, FrameHeader& out)
{
	size_t p;
	if (!startsWith(line, "FILE ", p))
		return false;
	out.sha = token(line, p);
	if (!isHash(out.sha) || !number(line, p, kMaxBytes, out.size) || p >= line.size() || line[p] != ' ')
		return false;
	out.path = line.substr(p + 1);
	return isValidRelPath(out.path);
}

static bool oneOf(const std::string& s, std::initializer_list<const char*> options)
{
	for (const char* o : options)
		if (s == o)
			return true;
	return false;
}

bool parseCheckReply(const std::string& rest, CheckReply& out)
{
	size_t p = 0;
	out.state = token(rest, p);
	out.action = token(rest, p);
	std::string base = token(rest, p);
	out.newBase = base == "-" ? "" : base;
	return !rest.empty() && p == rest.size() && rest.back() != ' ' &&
	       oneOf(out.state, {"up_to_date", "no_cloud", "unverified", "pending_upload", "pending_download", "conflict"}) &&
	       oneOf(out.action, {"none", "get", "put", "ask", "wait"}) && (base == "-" || isHash(base));
}

bool parseStatusReply(const std::string& rest, StatusReply& out)
{
	size_t p = 0;
	out.mode = token(rest, p);
	out.cloud = token(rest, p);
	out.lastSync = token(rest, p);
	return !rest.empty() && p == rest.size() && rest.back() != ' ' && oneOf(out.mode, {"automatic", "ask", "backup_only"}) &&
	       oneOf(out.cloud, {"active", "disabled", "no_session", "offline", "error"}) && !out.lastSync.empty();
}

bool parseHere(const std::string& datagram, int& tcpPort, std::string& host)
{
	size_t p;
	if (datagram.empty() || datagram.back() != '\n' || !startsWith(datagram, "SYNCSAVEMANAGER_HERE v1 ", p))
		return false;
	uint64_t port;
	if (!number(datagram, p, 65535, port) || port == 0 || datagram[p] != ' ')
		return false;
	tcpPort = (int)port;
	host = datagram.substr(p + 1, datagram.size() - p - 2);
	return true;
}

static bool isVersion(const std::string& v)
{
	return !v.empty() && v.size() <= 32 && v.find_first_not_of("0123456789.") == std::string::npos;
}

bool parseAppInfo(const std::string& rest, AppInfo& out)
{
	out = AppInfo();
	if (rest == "none")
		return true;
	size_t p = 0;
	out.version = token(rest, p);
	out.sha256 = token(rest, p);
	if (!isVersion(out.version) || !isHash(out.sha256) || p >= rest.size())
		return false;
	out.present = number(rest, p, kMaxApp, out.size) && p == rest.size() && out.size > 0;
	return out.present;
}

bool parseGetApp(const std::string& rest, uint64_t& size, std::string& sha256)
{
	size_t p = 0;
	if (!number(rest, p, kMaxApp, size) || size == 0 || p >= rest.size() || rest[p] != ' ')
		return false;
	sha256 = rest.substr(p + 1);
	return isHash(sha256);
}

int compareVersions(const std::string& a, const std::string& b)
{
	size_t i = 0, j = 0;
	while (i < a.size() || j < b.size())
	{
		unsigned long x = strtoul(a.c_str() + i, nullptr, 10), y = strtoul(b.c_str() + j, nullptr, 10);
		if (x != y)
			return x < y ? -1 : 1;
		i = a.find('.', i);
		j = b.find('.', j);
		i = i == std::string::npos ? a.size() : i + 1;
		j = j == std::string::npos ? b.size() : j + 1;
	}
	return 0;
}

bool parseTitleEntry(const std::string& line, TitleEntry& out)
{
	std::string f[5];
	size_t p = 0;
	for (int i = 0; i < 5; i++)
	{
		size_t tab = line.find('\t', p);
		if ((tab == std::string::npos) != (i == 4))
			return false; // exactly 4 tabs
		f[i] = line.substr(p, tab == std::string::npos ? std::string::npos : tab - p);
		if (f[i] == "-")
			f[i].clear();
		p = tab + 1;
	}
	if (!isValidId(f[0]) || f[1].size() > 200)
		return false;
	out = {f[0], f[1], f[2], f[3], f[4]};
	return true;
}
