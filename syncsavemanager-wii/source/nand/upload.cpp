#include "nand/upload.h"

#include <gccore.h>
#include <stdio.h>
#include <vector>

#include "nand/isfs.h"
#include "net/client.h"
#include "net/proto.h"
#include "sync/save.h"
#include "sync/sha256.h"

struct LocalFile
{
	std::string path, sha;
	u32 size = 0;
};

// Streams a NAND file through `each(chunk, n)`; false on a read error or a size change.
template <typename F>
static bool readChunks(const std::string& path, u32 size, AlignedBuf& buf, F each)
{
	s32 fd = ISFS_Open(path.c_str(), ISFS_OPEN_READ);
	if (fd < 0)
		return false;
	u32 total = 0;
	bool ok = true;
	while (ok)
	{
		s32 n = ISFS_Read(fd, buf.p, buf.size);
		if (n <= 0)
		{
			ok = n == 0;
			break;
		}
		total += (u32)n;
		ok = total <= size && each(buf.p, (size_t)n);
	}
	ISFS_Close(fd);
	return ok && total == size;
}

std::string uploadToPc(Connection& c, const std::string& id)
{
	if (!nandInit())
		return "Could not open the Wii's memory.";
	const std::string data = "/title/00010000/" + idToHex(id) + "/data";
	std::vector<std::string> paths;
	if (!nandWalk(data, paths))
		return "This game has no save on this Wii.";
	if (paths.size() > (size_t)kMaxFiles)
		return "This save has too many files to copy.";

	AlignedBuf buf(32 * 1024);
	if (!buf.p)
		return "Out of memory.";
	std::vector<LocalFile> files;
	uint64_t bytes = 0;
	ContentHasher whole;
	for (const std::string& p : paths)
	{
		LocalFile f;
		f.path = p;
		if (!isValidRelPath(p) || !nandFileSize(data + "/" + p, f.size))
			return "This save contains a file that can't be copied: " + p;
		bytes += f.size;
		if (bytes > kMaxBytes)
			return "This save is too big to copy.";
		Sha256 sha;
		whole.beginFile(p, f.size);
		if (!readChunks(data + "/" + p, f.size, buf, [&](const u8* d, size_t n) {
			    sha.update(d, n);
			    whole.update(d, n);
			    return true;
		    }))
			return "Could not read the save from the Wii's memory.";
		uint8_t digest[32];
		sha.finish(digest);
		char hex[65];
		for (int i = 0; i < 32; i++)
			snprintf(hex + i * 2, 3, "%02x", digest[i]);
		f.sha = hex;
		files.push_back(f);
	}
	std::string hash = whole.finish();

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
