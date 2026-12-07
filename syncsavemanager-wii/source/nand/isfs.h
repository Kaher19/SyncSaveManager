#pragma once

// Small ISFS helpers (NAND). Call nandInit() once before use; worker thread only.

#include <gctypes.h>
#include <string>
#include <vector>

bool nandInit();
// Lifts IOS NAND permission checks; returns how many places were patched, -1 if AHBPROT is on.
int nandUnlock();

struct NandAttr
{
	u32 owner = 0;
	u16 group = 0;
	u8 attr = 0, ownerPerm = 3, groupPerm = 3, otherPerm = 0;
};
bool nandGetAttr(const std::string& path, NandAttr& out);
bool nandSetAttr(const std::string& path, const NandAttr& a);

// Entry names of a directory; false if `path` is not a readable directory.
bool nandListDir(const std::string& path, std::vector<std::string>& names);

// Every file under `dir`, as '/'-separated paths relative to it, sorted. Empty dirs are skipped.
bool nandWalk(const std::string& dir, std::vector<std::string>& files);

// Size of a NAND file.
bool nandFileSize(const std::string& path, u32& size);

// Copies a NAND file to an SD (stdio) path in chunks.
bool nandCopyToSd(const std::string& nandPath, const std::string& sdPath);

// 32-byte aligned buffer for ISFS I/O, freed on scope exit.
struct AlignedBuf
{
	explicit AlignedBuf(size_t n);
	~AlignedBuf();
	AlignedBuf(const AlignedBuf&) = delete;
	AlignedBuf& operator=(const AlignedBuf&) = delete;
	u8* p;
	size_t size;
};
