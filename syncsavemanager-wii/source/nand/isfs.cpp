#include "nand/isfs.h"

#include <algorithm>
#include <gccore.h>
#include <malloc.h>
#include <ogc/machine/processor.h>
#include <stdio.h>
#include <string.h>

AlignedBuf::AlignedBuf(size_t n) : p((u8*)memalign(32, (n + 31) & ~31)), size(p ? n : 0) {}
AlignedBuf::~AlignedBuf() { free(p); }

// IOS still checks NAND permissions per title even with AHBPROT off: without this, every other game's data/
// reads as "permission denied" on a real Wii (Dolphin doesn't check). Patch the running IOS's FS permission
// check in MEM2 (the known libruntimeiospatch byte pattern). Lasts until the next IOS reload.
int nandUnlock()
{
	if (read32(0x0D800064) != 0xFFFFFFFF)
		return -1; // AHBPROT on: no access to IOS memory (meta.xml needs <ahb_access/>)
	write16(0x0D8B420A, 0); // drop MEM2 protection so IOS code is writable
	static const u8 from[] = {0x42, 0x8B, 0xD0, 0x01, 0x25, 0x66};
	static const u8 to[] = {0x42, 0x8B, 0xE0, 0x01, 0x25, 0x66};
	int patched = 0;
	for (u8* p = (u8*)*(u32*)0x80003134; p < (u8*)0x94000000 - sizeof(from); p++)
	{
		if (memcmp(p, from, sizeof(from)) == 0)
		{
			memcpy(p, to, sizeof(to));
			DCFlushRange(p, sizeof(to));
			patched++;
			p += sizeof(to);
		}
	}
	return patched;
}

bool nandInit()
{
	static bool done = false;
	if (!done)
	{
		nandUnlock();
		done = ISFS_Initialize() >= 0;
	}
	return done;
}

bool nandGetAttr(const std::string& path, NandAttr& a)
{
	return ISFS_GetAttr(path.c_str(), &a.owner, &a.group, &a.attr, &a.ownerPerm, &a.groupPerm, &a.otherPerm) >= 0;
}

bool nandSetAttr(const std::string& path, const NandAttr& a)
{
	return ISFS_SetAttr(path.c_str(), a.owner, a.group, a.attr, a.ownerPerm, a.groupPerm, a.otherPerm) >= 0;
}

bool nandListDir(const std::string& path, std::vector<std::string>& names)
{
	names.clear();
	u32 num = 0;
	if (ISFS_ReadDir(path.c_str(), nullptr, &num) < 0)
		return false;
	if (num == 0)
		return true;
	AlignedBuf buf(num * 13 + 32); // names are NUL-separated, max 12 chars
	if (!buf.p || ISFS_ReadDir(path.c_str(), (char*)buf.p, &num) < 0)
		return false;
	const char* p = (const char*)buf.p;
	for (u32 i = 0; i < num; i++, p += strlen(p) + 1)
		names.push_back(p);
	return true;
}

static bool walk(const std::string& base, const std::string& rel, std::vector<std::string>& out, int depth)
{
	std::vector<std::string> names;
	if (depth > 8 || !nandListDir(rel.empty() ? base : base + "/" + rel, names))
		return false;
	for (const std::string& n : names)
	{
		std::string child = rel.empty() ? n : rel + "/" + n;
		std::vector<std::string> probe;
		if (nandListDir(base + "/" + child, probe)) // a directory
		{
			if (!walk(base, child, out, depth + 1))
				return false;
		}
		else
			out.push_back(child);
	}
	return true;
}

bool nandWalk(const std::string& dir, std::vector<std::string>& files)
{
	files.clear();
	if (!walk(dir, "", files, 1))
		return false;
	std::sort(files.begin(), files.end());
	return true;
}

bool nandFileSize(const std::string& path, u32& size)
{
	s32 fd = ISFS_Open(path.c_str(), ISFS_OPEN_READ);
	if (fd < 0)
		return false;
	AlignedBuf st(sizeof(fstats));
	bool ok = st.p && ISFS_GetFileStats(fd, (fstats*)st.p) >= 0;
	if (ok)
		size = ((fstats*)st.p)->file_length;
	ISFS_Close(fd);
	return ok;
}

bool nandCopyToSd(const std::string& nandPath, const std::string& sdPath)
{
	s32 fd = ISFS_Open(nandPath.c_str(), ISFS_OPEN_READ);
	if (fd < 0)
		return false;
	FILE* f = fopen(sdPath.c_str(), "wb");
	AlignedBuf buf(32 * 1024);
	bool ok = f && buf.p;
	while (ok)
	{
		s32 n = ISFS_Read(fd, buf.p, buf.size);
		if (n <= 0)
		{
			ok = n == 0;
			break;
		}
		ok = fwrite(buf.p, 1, (size_t)n, f) == (size_t)n;
	}
	ISFS_Close(fd);
	if (f && fclose(f) != 0)
		ok = false;
	return ok;
}
