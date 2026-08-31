#include "nand/install.h"

#include <gccore.h>
#include <set>
#include <stdio.h>
#include <vector>

#include "nand/backup.h"
#include "nand/isfs.h"
#include "net/client.h"
#include "net/proto.h"
#include "sync/save.h"
#include "sync/sha256.h"

static const std::string kTmp = "/tmp/ssm";

static std::string hex(const uint8_t d[32])
{
	char out[65];
	for (int i = 0; i < 32; i++)
		snprintf(out + i * 2, 3, "%02x", d[i]);
	return out;
}

struct Received
{
	std::string path, tmp;
};

// Reads the GET reply and every frame into kTmp/fNNN, checking each file's hash and the whole save's.
static std::string receive(Connection& c, const std::string& id, std::vector<Received>& out)
{
	std::string line;
	Reply rep;
	if (!c.sendLine("GET " + id) || !c.readLine(line) || !parseReply(line, rep))
		return "Lost the connection to the PC.";
	if (!rep.ok)
		return "The PC refused: " + rep.rest;
	uint32_t n;
	uint64_t bytes, left;
	std::string want;
	if (!parseSaveHeader(rep.rest, n, bytes, want))
		return "The PC sent an invalid reply.";
	left = bytes;

	AlignedBuf buf(32 * 1024);
	if (!buf.p)
		return "Out of memory.";
	ContentHasher whole;
	for (uint32_t i = 0; i < n; i++)
	{
		FrameHeader fh;
		if (!c.readLine(line) || !parseFrameHeader(line, fh))
			return "The PC sent an invalid file.";
		if ((!out.empty() && fh.path <= out.back().path) || fh.size > left)
			return "The PC sent files out of order or over the size limit.";
		left -= fh.size;
		char name[16];
		snprintf(name, sizeof(name), "/f%03u", (unsigned)i);
		std::string tmp = kTmp + name;
		if (ISFS_CreateFile(tmp.c_str(), 0, 3, 3, 3) < 0)
			return "Could not write to the Wii's memory (/tmp).";
		s32 fd = ISFS_Open(tmp.c_str(), ISFS_OPEN_WRITE);
		if (fd < 0)
			return "Could not write to the Wii's memory (/tmp).";
		Sha256 sha;
		whole.beginFile(fh.path, fh.size);
		bool ok = true;
		for (uint64_t rem = fh.size; ok && rem > 0;)
		{
			size_t chunk = rem < buf.size ? (size_t)rem : buf.size;
			ok = c.readExact(buf.p, chunk) && ISFS_Write(fd, buf.p, chunk) == (s32)chunk;
			sha.update(buf.p, chunk);
			whole.update(buf.p, chunk);
			rem -= chunk;
		}
		ISFS_Close(fd);
		if (!ok)
			return "The transfer was interrupted. Your save was not changed.";
		uint8_t digest[32];
		sha.finish(digest);
		if (hex(digest) != fh.sha)
			return "A file arrived damaged. Your save was not changed.";
		out.push_back({fh.path, tmp});
	}
	if (left != 0 || whole.finish() != want)
		return "The save arrived damaged. Your save was not changed.";
	return "";
}

// Moves the received files into kTmp/data/<path> and gives everything the game's ownership.
static std::string assemble(const std::vector<Received>& files, const NandAttr& dirAttr, const NandAttr& fileAttr)
{
	const std::string root = kTmp + "/data";
	if (ISFS_CreateDir(root.c_str(), 0, 3, 3, 3) < 0)
		return "Could not write to the Wii's memory (/tmp).";
	std::set<std::string> dirs;
	for (const Received& f : files)
	{
		for (size_t s = f.path.find('/'); s != std::string::npos; s = f.path.find('/', s + 1))
			if (dirs.insert(f.path.substr(0, s)).second && ISFS_CreateDir((root + "/" + f.path.substr(0, s)).c_str(), 0, 3, 3, 3) < 0)
				return "Could not write to the Wii's memory (/tmp).";
		if (ISFS_Rename(f.tmp.c_str(), (root + "/" + f.path).c_str()) < 0)
			return "Could not write to the Wii's memory (/tmp).";
	}
	// Ownership last: once a dir belongs to the game we may no longer write into it.
	bool ok = true;
	for (const Received& f : files)
		ok = ok && nandSetAttr(root + "/" + f.path, fileAttr);
	for (auto d = dirs.rbegin(); d != dirs.rend(); ++d) // deepest first
		ok = ok && nandSetAttr(root + "/" + *d, dirAttr);
	ok = ok && nandSetAttr(root, dirAttr);
	return ok ? "" : "Could not give the save files the game's ownership. Your save was not changed.";
}

std::string installFromPc(Connection& c, const std::string& id)
{
	if (!nandInit())
		return "Could not open the Wii's memory.";
	const std::string data = "/title/00010000/" + idToHex(id) + "/data";
	NandAttr dirAttr, fileAttr;
	if (!nandGetAttr(data, dirAttr))
		return "This game has no save on this Wii yet. Play it once, then try again.";
	std::vector<std::string> existing;
	if (!nandWalk(data, existing))
		return "Could not read the current save.";
	fileAttr = dirAttr;
	if (!existing.empty())
		nandGetAttr(data + "/" + existing[0], fileAttr);

	if (nandBackupToSd(data, id).empty())
		return "Could not back up the current save to the SD card. Nothing was changed.";

	ISFS_Delete(kTmp.c_str()); // leftovers from an interrupted run
	if (ISFS_CreateDir(kTmp.c_str(), 0, 3, 3, 3) < 0)
		return "Could not write to the Wii's memory (/tmp).";
	std::vector<Received> files;
	std::string e = receive(c, id, files);
	if (e.empty())
		e = assemble(files, dirAttr, fileAttr);
	if (!e.empty())
	{
		ISFS_Delete(kTmp.c_str());
		return e;
	}

	// The swap: the only moment the real save is touched.
	const std::string old = kTmp + "/old";
	if (ISFS_Rename(data.c_str(), old.c_str()) < 0)
	{
		ISFS_Delete(kTmp.c_str());
		return "Could not replace the save (NAND permissions). Nothing was changed.";
	}
	if (ISFS_Rename((kTmp + "/data").c_str(), data.c_str()) < 0)
	{
		if (ISFS_Rename(old.c_str(), data.c_str()) < 0)
			return "Replacing the save failed. Restore it from the backup on the SD card."; // keep kTmp: it holds the old save
		ISFS_Delete(kTmp.c_str());
		return "Could not replace the save. Nothing was changed.";
	}
	ISFS_Delete(kTmp.c_str());
	return "";
}
