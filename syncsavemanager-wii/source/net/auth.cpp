#include "net/auth.h"

#include <stdio.h>
#include <string.h>
#include <vector>

#include "monocypher.h"
#include "sync/sha256.h"

void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32])
{
	uint8_t k[64] = {0};
	if (keyLen > 64)
	{
		Sha256 h;
		h.update(key, keyLen);
		h.finish(k);
	}
	else
		memcpy(k, key, keyLen);
	uint8_t pad[64], inner[32];
	for (int i = 0; i < 64; i++)
		pad[i] = k[i] ^ 0x36;
	Sha256 in;
	in.update(pad, 64);
	in.update(msg, msgLen);
	in.finish(inner);
	for (int i = 0; i < 64; i++)
		pad[i] = k[i] ^ 0x5c;
	Sha256 outer;
	outer.update(pad, 64);
	outer.update(inner, 32);
	outer.finish(out);
}

static void sha(Key out, const char* label, const uint8_t* a, const uint8_t* b = nullptr, const uint8_t* c = nullptr)
{
	Sha256 h;
	h.update(label, strlen(label));
	for (const uint8_t* p : {a, b, c})
		if (p)
			h.update(p, 32);
	h.finish(out);
}

void x25519PublicKey(const Key sk, Key pk) { crypto_x25519_public_key(pk, sk); }
void pairCommit(const Key pkWii, Key out) { sha(out, "SSM-PAIR-COMMIT-1", pkWii); }
void pairShared(const Key sk, const Key peer, Key out) { crypto_x25519(out, sk, peer); }
void pairSecret(const Key shared, const Key pkWii, const Key pkPc, Key out) { sha(out, "SSM-PAIR-SECRET-1", shared, pkWii, pkPc); }

std::string pairCode(const Key shared, const Key pkWii, const Key pkPc)
{
	Key h;
	sha(h, "SSM-PAIR-CODE-1", pkWii, pkPc, shared);
	uint32_t v = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
	char out[8];
	snprintf(out, sizeof(out), "%06u", (unsigned)(v % 1000000));
	return out;
}

void authProof(const Key secret, bool fromPc, const std::string& consoleId, const Nonce nonceWii, const Nonce noncePc, Key out)
{
	std::string label = fromPc ? "SSM-AUTH-PC-1" : "SSM-AUTH-WII-1";
	std::vector<uint8_t> msg(label.begin(), label.end());
	msg.insert(msg.end(), consoleId.begin(), consoleId.end());
	msg.insert(msg.end(), nonceWii, nonceWii + 16);
	msg.insert(msg.end(), noncePc, noncePc + 16);
	hmacSha256(secret, 32, msg.data(), msg.size(), out);
}

bool equal32(const Key a, const Key b) { return crypto_verify32(a, b) == 0; }

std::string toHex(const uint8_t* b, size_t n)
{
	static const char digits[] = "0123456789abcdef";
	std::string s;
	for (size_t i = 0; i < n; i++)
	{
		s += digits[b[i] >> 4];
		s += digits[b[i] & 15];
	}
	return s;
}

bool fromHex(const std::string& s, uint8_t* out, size_t n)
{
	if (s.size() != n * 2)
		return false;
	auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
	for (size_t i = 0; i < n; i++)
	{
		int hi = nib(s[2 * i]), lo = nib(s[2 * i + 1]);
		if (hi < 0 || lo < 0)
			return false;
		out[i] = (uint8_t)(hi << 4 | lo);
	}
	return true;
}
