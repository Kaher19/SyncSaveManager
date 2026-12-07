// Host tests for source/sync/save.cpp against the shared vectors in testdata/hash-vectors.
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdio.h>
#include <sys/stat.h>

#include "sync/save.h"
#include "sync/sha256.h"
#include "check.h"

static void readTree(const std::string& root, const std::string& rel, std::vector<SaveFile>& out)
{
	std::string dir = rel.empty() ? root : root + "/" + rel;
	DIR* d = opendir(dir.c_str());
	CHECK(d != nullptr);
	while (dirent* e = readdir(d))
	{
		std::string name = e->d_name;
		if (name == "." || name == "..")
			continue;
		std::string r = rel.empty() ? name : rel + "/" + name;
		struct stat st;
		stat((root + "/" + r).c_str(), &st);
		if (S_ISDIR(st.st_mode))
			readTree(root, r, out);
		else
		{
			std::ifstream f(root + "/" + r, std::ios::binary);
			out.push_back({r, std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {})});
		}
	}
	closedir(d);
}

static void testSha256()
{
	Sha256 h;
	h.update("abc", 3);
	uint8_t out[32];
	h.finish(out);
	char hex[65];
	for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", out[i]);
	CHECK_EQ(std::string(hex), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

static void testVectors(const std::string& vectors)
{
	std::ifstream exp(vectors + "/expected.txt");
	CHECK(exp.good());
	std::string line;
	while (std::getline(exp, line))
	{
		std::istringstream ss(line);
		std::string c, want;
		ss >> c >> want;
		std::vector<SaveFile> files;
		if (c != "empty")
			readTree(vectors + "/" + c, "", files);
		CHECK_EQ(contentHash(files), want);
	}
}

static void testIds()
{
	CHECK_EQ(idToHex("RSPE"), "52535045");
	CHECK_EQ(idToHex("RMCJ"), "524d434a");
	CHECK_EQ(hexToId("524D434A"), "RMCJ");
	for (const char* bad : {"", "RSP", "RSPEX", "rspe", "RS-E"})
		CHECK_EQ(idToHex(bad), "");
	for (const char* bad : {"5253504", "525350451", "zz535045", "00000000", "72737065"})
		CHECK_EQ(hexToId(bad), "");
}

static void testPaths()
{
	for (const char* ok : {"data.bin", "banner.bin", "sub/b.dat", "a/b/c/d/e/f/g/h", "FILE 1.DAT", "123456789012"})
		CHECK(isValidRelPath(ok));
	for (const char* bad : {"", "/x", "x/", "../x", "a/../../x", "./x", "a//b", "..", ".", "a\\b",
	                        "1234567890123", "a/b/c/d/e/f/g/h/i", "caf\xc3\xa9", "tab\there"})
		CHECK(!isValidRelPath(bad));
	CHECK(!isValidRelPath(std::string("a\0b", 3)));
}

static void testBanner()
{
	uint8_t b[0xA0] = {'W', 'I', 'B', 'N'};
	const char16_t* t = u"Pok\u00e9mon \u30dd";
	for (int i = 0; t[i]; i++)
	{
		b[0x20 + 2 * i] = (uint8_t)(t[i] >> 8);
		b[0x21 + 2 * i] = (uint8_t)t[i];
	}
	CHECK_EQ(bannerTitle(b, sizeof(b)), "Pok\xc3\xa9mon \xe3\x83\x9d");
	CHECK_EQ(bannerTitle(b, 0x9F), "");
	b[0] = 'X';
	CHECK_EQ(bannerTitle(b, sizeof(b)), "");
}

int main(int argc, char** argv)
{
	testBanner();
	testSha256();
	testVectors(argc > 1 ? argv[1] : "../testdata/hash-vectors");
	testIds();
	testPaths();
	return checkReport("test_save");
}
