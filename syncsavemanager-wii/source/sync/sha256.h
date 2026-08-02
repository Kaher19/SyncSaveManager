#pragma once

#include <stddef.h>
#include <stdint.h>

// Minimal SHA-256 (FIPS 180-4). No platform dependencies, so it builds on the host for tests.
struct Sha256
{
	Sha256();
	void update(const void* data, size_t len);
	void finish(uint8_t out[32]);

private:
	void block(const uint8_t* p);
	uint32_t h[8];
	uint8_t buf[64];
	uint64_t total = 0;
	size_t used = 0;
};
