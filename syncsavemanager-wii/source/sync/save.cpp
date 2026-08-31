#include "sync/save.h"

#include <algorithm>
#include <stdio.h>

#include "sync/sha256.h"

static bool isIdChar(char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

bool isValidId(const std::string& id)
{
	return id.size() == 4 && std::all_of(id.begin(), id.end(), isIdChar);
}

std::string idToHex(const std::string& id)
{
	if (!isValidId(id))
		return "";
	char hex[9];
	snprintf(hex, sizeof(hex), "%02x%02x%02x%02x", id[0], id[1], id[2], id[3]);
	return hex;
}

static int hexVal(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

std::string hexToId(const std::string& hex)
{
	if (hex.size() != 8)
		return "";
	std::string id;
	for (int i = 0; i < 4; i++)
	{
		int hi = hexVal(hex[i * 2]), lo = hexVal(hex[i * 2 + 1]);
		if (hi < 0 || lo < 0)
			return "";
		id += (char)(hi * 16 + lo);
	}
	return isValidId(id) ? id : "";
}

bool isValidRelPath(const std::string& p)
{
	if (p.empty())
		return false;
	int components = 0;
	size_t start = 0;
	while (true)
	{
		size_t end = p.find('/', start);
		std::string c = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (c.empty() || c.size() > 12 || c == "." || c == ".." || ++components > 8)
			return false;
		for (unsigned char b : c)
			if (b < 0x20 || b > 0x7e || b == '\\')
				return false;
		if (end == std::string::npos)
			return true;
		start = end + 1;
	}
}

static void putBe(Sha256& h, uint64_t v, int bytes)
{
	uint8_t b[8];
	for (int i = 0; i < bytes; i++)
		b[i] = (uint8_t)(v >> ((bytes - 1 - i) * 8));
	h.update(b, bytes);
}

ContentHasher::ContentHasher()
{
	h.update("SSM-HASH-1", 11); // includes the trailing NUL
}

void ContentHasher::beginFile(const std::string& path, uint64_t size)
{
	putBe(h, path.size(), 4);
	h.update(path.data(), path.size());
	putBe(h, size, 8);
}

std::string ContentHasher::finish()
{
	uint8_t out[32];
	h.finish(out);
	char hex[65];
	for (int i = 0; i < 32; i++)
		snprintf(hex + i * 2, 3, "%02x", out[i]);
	return hex;
}

std::string contentHash(std::vector<SaveFile>& files)
{
	std::sort(files.begin(), files.end(), [](const SaveFile& a, const SaveFile& b) { return a.path < b.path; });
	ContentHasher h;
	for (const SaveFile& f : files)
	{
		h.beginFile(f.path, f.data.size());
		h.update(f.data.data(), f.data.size());
	}
	return h.finish();
}
