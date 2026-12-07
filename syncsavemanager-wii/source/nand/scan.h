#pragma once

#include <gccore.h>
#include <string>
#include <vector>

#include "nand/isfs.h"

struct LocalFile
{
	std::string path, sha;
	u32 size = 0;
};

// Hashes the NAND save `id`: every file's SHA-256 and the canonical content hash, reading in chunks.
// Returns "" on success, or a user-facing error message.
// `title`, if given, gets the title from the save's banner.bin ("" if none).
std::string scanNandSave(const std::string& id, std::vector<LocalFile>& files, std::string& hash, std::string* title = nullptr);

// Streams a NAND file through `each(chunk, n)` (returns false to stop). False on a read error,
// a stop, or a size other than `size`.
template <typename F>
bool readChunks(const std::string& path, u32 size, AlignedBuf& buf, F each)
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
