#pragma once

// Pairing and auth derivations (spec/SPEC-pairing.md). Must match syncsavemanager-desktop/src/pair/exchange.rs.
// Platform-free (host-tested in tests/test_auth.cpp); randomness comes from the caller.

#include <stdint.h>
#include <string>

typedef uint8_t Key[32];
typedef uint8_t Nonce[16];

void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32]);

void x25519PublicKey(const Key sk, Key pk);
void pairCommit(const Key pkWii, Key out);
void pairShared(const Key sk, const Key peer, Key out);
void pairSecret(const Key shared, const Key pkWii, const Key pkPc, Key out);
std::string pairCode(const Key shared, const Key pkWii, const Key pkPc); // 6 digits

void authProof(const Key secret, bool fromPc, const std::string& consoleId, const Nonce nonceWii, const Nonce noncePc, Key out);
bool equal32(const Key a, const Key b); // constant time

std::string toHex(const uint8_t* b, size_t n);
bool fromHex(const std::string& s, uint8_t* out, size_t n); // exactly n bytes, lowercase
