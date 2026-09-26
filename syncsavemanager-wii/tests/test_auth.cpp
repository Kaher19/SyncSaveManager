// Host tests for source/net/auth.cpp against RFC 4231 and testdata/pair-vectors.txt (shared with Rust).
#include <fstream>
#include <map>
#include <string.h>

#include "net/auth.h"
#include "check.h"

int main(int argc, char** argv)
{
	uint8_t out[32];
	const char* jefe = "Jefe";
	const char* msg = "what do ya want for nothing?";
	hmacSha256((const uint8_t*)jefe, 4, (const uint8_t*)msg, strlen(msg), out);
	CHECK_EQ(toHex(out, 32), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"); // RFC 4231 case 2

	std::map<std::string, std::string> v;
	std::ifstream in(argc > 1 ? argv[1] : "../testdata/pair-vectors.txt");
	std::string k, val;
	while (in >> k >> std::ws && std::getline(in, val))
		if (k[0] != '#')
			v[k] = val;
	CHECK(v.size() >= 13);
	Key skW, skP, pkW, pkP, shared, s2, commit, secret, proof;
	Nonce nW, nP;
	CHECK(fromHex(v["sk_wii"], skW, 32) && fromHex(v["sk_pc"], skP, 32));
	CHECK(fromHex(v["nonce_wii"], nW, 16) && fromHex(v["nonce_pc"], nP, 16));
	x25519PublicKey(skW, pkW);
	x25519PublicKey(skP, pkP);
	CHECK_EQ(toHex(pkW, 32), v["pk_wii"]);
	CHECK_EQ(toHex(pkP, 32), v["pk_pc"]);
	pairShared(skW, pkP, shared);
	pairShared(skP, pkW, s2);
	CHECK(equal32(shared, s2));
	CHECK_EQ(toHex(shared, 32), v["shared"]);
	pairCommit(pkW, commit);
	CHECK_EQ(toHex(commit, 32), v["commit"]);
	pairSecret(shared, pkW, pkP, secret);
	CHECK_EQ(toHex(secret, 32), v["secret"]);
	CHECK_EQ(pairCode(shared, pkW, pkP), v["code"]);
	authProof(secret, true, v["console_id"], nW, nP, proof);
	CHECK_EQ(toHex(proof, 32), v["proof_pc"]);
	authProof(secret, false, v["console_id"], nW, nP, proof);
	CHECK_EQ(toHex(proof, 32), v["proof_wii"]);
	CHECK(!fromHex("AB", out, 1));
	return checkReport("test_auth");
}
