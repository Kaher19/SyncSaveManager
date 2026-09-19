#include "nand/upload.h"

#include <stdio.h>
#include <vector>

#include "nand/isfs.h"
#include "nand/scan.h"
#include "net/client.h"
#include "net/proto.h"
#include "sync/save.h"

std::string uploadToPc(Connection& c, const std::string& id)
{
	std::vector<LocalFile> files;
	std::string hash;
	std::string e = scanNandSave(id, files, hash);
	if (!e.empty())
		return e;
	const std::string data = "/title/00010000/" + idToHex(id) + "/data";
	uint64_t bytes = 0;
	for (const LocalFile& f : files)
		bytes += f.size;
	AlignedBuf buf(32 * 1024);
	if (!buf.p)
		return "Out of memory.";

	char cmd[160];
	snprintf(cmd, sizeof(cmd), "PUT %s %u %llu %s", id.c_str(), (unsigned)files.size(), (unsigned long long)bytes, hash.c_str());
	if (!c.sendLine(cmd))
		return "Lost the connection to the PC.";
	for (const LocalFile& f : files)
	{
		char head[128];
		snprintf(head, sizeof(head), "FILE %s %u %s", f.sha.c_str(), (unsigned)f.size, f.path.c_str());
		if (!c.sendLine(head) || !readChunks(data + "/" + f.path, f.size, buf, [&](const u8* d, size_t n) { return c.sendBytes(d, n); }))
			return "The transfer was interrupted. Nothing was changed on the PC.";
	}

	std::string line;
	Reply rep;
	if (!c.readLine(line) || !parseReply(line, rep))
		return "Lost the connection to the PC. Check the PC before trying again.";
	if (rep.ok)
		return rep.rest == hash ? "" : "The PC confirmed a different save. Check the PC.";
	if (rep.code == 409)
		return "Dolphin is open on the PC. Close it and try again.";
	return "The PC refused the save: " + rep.rest;
}
