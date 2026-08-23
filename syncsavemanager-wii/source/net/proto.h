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

// Discovery reply: "SYNCSAVEMANAGER_HERE v1 <tcp_port> <host>\n".
bool parseHere(const std::string& datagram, int& tcpPort, std::string& host);

extern const char kHelloDatagram[];
