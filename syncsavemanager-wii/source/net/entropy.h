#pragma once

// Entropy pool for keys and nonces (spec/SPEC-pairing.md, "Wii randomness"). libogc2 has no RNG:
// the pool hashes timebase samples taken at variable-latency events. Thread-safe.

#include <stddef.h>
#include <stdint.h>

void entropyStir();                            // mixes in the timebase now; call at unpredictable moments
void entropyAdd(const void* data, size_t n);   // mixes in extra data (MAC, RTC...)
void entropyBytes(uint8_t* out, size_t n);
