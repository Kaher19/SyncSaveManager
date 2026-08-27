#pragma once

// TCP session with the PC (docs/protocol.md). Blocking, with timeouts; use from a worker thread.

#include <gctypes.h>
#include <string>

class Connection
{
public:
	~Connection() { close(); }
	bool open(u32 ip, int port);
	void close();
	bool sendLine(const std::string& line); // appends '\n'
	bool sendBytes(const void* data, size_t n);
	bool readLine(std::string& out);          // without '\n'; max 1 KiB
	bool readExact(void* dst, size_t n);

private:
	bool fill(); // reads more bytes into buf; false on error/timeout/close
	s32 sock = -1;
	std::string buf;
};
