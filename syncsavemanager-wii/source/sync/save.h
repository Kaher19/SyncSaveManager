#pragma once

// Shared save model (spec/SPEC-save-hash.md): game IDs, path rules, canonical hash.
// Must agree byte for byte with syncsavemanager-desktop/src/save/.

#include <stdint.h>
#include <string>
#include <vector>

#include "sync/sha256.h"

constexpr int kMaxFiles = 256;
constexpr uint64_t kMaxBytes = 32u * 1024 * 1024; // Brawl (RSBE) saves reach ~16.7 MB

// 4 chars, each A-Z or 0-9.
bool isValidId(const std::string& id);
// "RSPE" -> "52535045"; empty string if invalid.
std::string idToHex(const std::string& id);
// "52535045" (any case) -> "RSPE"; empty string unless it decodes to a valid ID.
std::string hexToId(const std::string& hex);

// The game title in a save's banner.bin (magic "WIBN", UTF-16BE at 0x20, 32 units) as UTF-8; "" if none.
std::string bannerTitle(const uint8_t* data, size_t n);

// Safe relative path inside data/: '/'-separated, no empty/'.'/'..' components,
// each 1-12 printable ASCII bytes without '/' or '\', at most 8 components.
bool isValidRelPath(const std::string& p);

struct SaveFile
{
	std::string path;
	std::vector<uint8_t> data;
};

// Streaming form of the canonical hash: call beginFile then update (the file's bytes) for
// each file in path order, then finish. Used to hash saves without holding them in RAM.
class ContentHasher
{
public:
	ContentHasher();
	void beginFile(const std::string& path, uint64_t size);
	void update(const void* data, size_t n) { h.update(data, n); }
	std::string finish(); // lowercase hex

private:
	Sha256 h;
};

// Canonical content hash, lowercase hex. Sorts `files` by path.
std::string contentHash(std::vector<SaveFile>& files);
