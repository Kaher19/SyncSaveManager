#pragma once

// Shared save model (spec/SPEC-save-hash.md): game IDs, path rules, canonical hash.
// Must agree byte for byte with syncsavemanager-desktop/src/save/.

#include <stdint.h>
#include <string>
#include <vector>

constexpr int kMaxFiles = 256;
constexpr uint64_t kMaxBytes = 32u * 1024 * 1024; // Brawl (RSBE) saves reach ~16.7 MB

// 4 chars, each A-Z or 0-9.
bool isValidId(const std::string& id);
// "RSPE" -> "52535045"; empty string if invalid.
std::string idToHex(const std::string& id);
// "52535045" (any case) -> "RSPE"; empty string unless it decodes to a valid ID.
std::string hexToId(const std::string& hex);

// Safe relative path inside data/: '/'-separated, no empty/'.'/'..' components,
// each 1-12 printable ASCII bytes without '/' or '\', at most 8 components.
bool isValidRelPath(const std::string& p);

struct SaveFile
{
	std::string path;
	std::vector<uint8_t> data;
};

// Canonical content hash, lowercase hex. Sorts `files` by path.
std::string contentHash(std::vector<SaveFile>& files);
