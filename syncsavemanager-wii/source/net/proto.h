#pragma once

// Parsing for docs/protocol.md. No platform dependencies (host-tested in tests/test_proto.cpp).

#include <stdint.h>
#include <string>

// Status line: "OK <rest>" or "ERR <code> <message>".
struct Reply
{
	bool ok = false;
	int code = 0;     // ERR code; 0 for OK
	std::string rest; // OK: everything after "OK " (may be empty); ERR: the message
};
bool parseReply(const std::string& line, Reply& out);

// LIST line: "<ID4> <hash> <files> <bytes>".
struct ListEntry
{
	std::string id, hash;
	uint32_t files = 0;
	uint64_t bytes = 0;
};
bool parseListEntry(const std::string& line, ListEntry& out);

// "<n> <bytes> <hash>" (rest of the OK line for GET). Rejects over-limit saves.
bool parseSaveHeader(const std::string& rest, uint32_t& files, uint64_t& bytes, std::string& hash);

// Frame header: "FILE <sha256> <size> <path>". Path is validated with isValidRelPath.
struct FrameHeader
{
	std::string sha, path;
	uint64_t size = 0;
};
bool parseFrameHeader(const std::string& line, FrameHeader& out);

// CHECK reply (rest of the OK line): "<state> <action> <new_base_wii|->".
// state: up_to_date|no_cloud|unverified|pending_upload|pending_download|conflict
// action: none|get|put|ask|wait. newBase is empty for "-".
struct CheckReply
{
	std::string state, action, newBase;
};
bool parseCheckReply(const std::string& rest, CheckReply& out);

// STATUS reply (rest of the OK line): "<mode> <cloud_state> <last_cloud_sync|->".
struct StatusReply
{
	std::string mode, cloud, lastSync;
};
bool parseStatusReply(const std::string& rest, StatusReply& out);

// APPINFO reply (after "OK "): "<version> <sha256> <size>" or "none" (present=false).
struct AppInfo
{
	bool present = false;
	std::string version, sha256;
	uint64_t size = 0;
};
const uint64_t kMaxApp = 16 * 1024 * 1024;
bool parseAppInfo(const std::string& rest, AppInfo& out);
// GETAPP reply (after "OK "): "<size> <sha256>", then the bytes.
bool parseGetApp(const std::string& rest, uint64_t& size, std::string& sha256);
// Dotted versions compared as integers field by field ("0.0.10" > "0.0.9"); <0, 0, >0. Invalid parts count as 0.
int compareVersions(const std::string& a, const std::string& b);

// TITLES line: "<ID4>\t<title>\t<region>\t<publisher>\t<year>"; "-" fields become "".
struct TitleEntry
{
	std::string id, title, region, publisher, year;
};
bool parseTitleEntry(const std::string& line, TitleEntry& out);
// Most IDs one TITLES line may carry.
const int kMaxTitles = 40;

// Discovery reply: "SYNCSAVEMANAGER_HERE v1 <tcp_port> <host>\n".
bool parseHere(const std::string& datagram, int& tcpPort, std::string& host);

extern const char kHelloDatagram[];
