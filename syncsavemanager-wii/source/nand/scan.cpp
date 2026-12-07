#include "nand/scan.h"

#include <stdio.h>

#include "sync/save.h"
#include "sync/sha256.h"

std::string scanNandSave(const std::string& id, std::vector<LocalFile>& files, std::string& hash, std::string* title)
{
	files.clear();
	if (title)
		title->clear();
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
		bool first = true;
		if (!readChunks(data + "/" + p, f.size, buf, [&](const u8* d, size_t n) {
			    if (first && title && p == "banner.bin")
				    *title = bannerTitle(d, n);
			    first = false;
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
	hash = whole.finish();
	return "";
}
