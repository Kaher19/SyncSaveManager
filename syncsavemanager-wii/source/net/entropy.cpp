#include "net/entropy.h"

#include <ogc/timesupp.h>

#include "drivers/Mutex.h"
#include "sync/sha256.h"

static Mutex mutex;
static Sha256 pool;
static uint64_t counter = 0;

void entropyAdd(const void* data, size_t n)
{
	MutexLock guard(mutex);
	pool.update(data, n);
}

void entropyStir()
{
	u64 t = gettime();
	entropyAdd(&t, sizeof(t));
}

void entropyBytes(uint8_t* out, size_t n)
{
	entropyStir();
	MutexLock guard(mutex);
	while (n > 0)
	{
		counter++;
		Sha256 h = pool; // output = H(pool state ‖ counter); the pool moves on too
		h.update(&counter, sizeof(counter));
		pool.update(&counter, sizeof(counter));
		uint8_t block[32];
		h.finish(block);
		size_t take = n < 32 ? n : 32;
		for (size_t i = 0; i < take; i++)
			*out++ = block[i];
		n -= take;
	}
}
