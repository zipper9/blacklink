/*
Written in 2019 by David Blackman and Sebastiano Vigna (vigna@acm.org)

To the extent possible under law, the author has dedicated all copyright
and related and neighboring rights to this software to the public domain
worldwide. This software is distributed without any warranty.

See <http://creativecommons.org/publicdomain/zero/1.0/>.

Original source is available at:

https://prng.di.unimi.it/
*/

#include "stdinc.h"
#include "Random.h"
#include "Locks.h"

#ifdef HAVE_OPENSSL
#include <openssl/rand.h>
#else
#include "TimeUtil.h"
#endif

static Util::Xoshiro128pp randState;
static FastCriticalSection csRandState;

// No locking!
void Util::initRand()
{
	randState.randomize();
}

uint32_t Util::rand()
{
	LOCK(csRandState);
	return randState.getValue();
}

#ifdef HAVE_OPENSSL
#if defined(__GNUC__) && __GNUC__ * 100 + __GNUC_MINOR__ >= 405
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#endif

void Util::randBytes(void* buf, size_t size, bool secure)
{
#ifdef HAVE_OPENSSL
	if (secure)
	{
		RAND_pseudo_bytes((unsigned char*) buf, size);
		return;
	}
#endif
	LOCK(csRandState);
	for (size_t i = 0; i < size; ++i)
		((uint8_t *) buf)[i] = (uint8_t) (randState.getValue() >> 11);
}

void Util::Xoshiro128pp::randomize()
{
#ifdef HAVE_OPENSSL
	for (;;)
	{
		RAND_pseudo_bytes((unsigned char*) state, sizeof(state));
		uint32_t check = 0;
		for (int i = 0; i < STATE_SIZE; i++)
			check |= state[i];
		if (check)
			break;
	}
	initialized = true;
#else
	uint32_t seed = 0;
	while (seed == 0)
		seed = (uint32_t) time(nullptr) ^ (uint32_t) Util::getHighResTimestamp();
	setSeed(seed);
#endif
}

void Util::Xoshiro128pp::setSeed(uint32_t seed)
{
	if (!seed) seed = 42;
	state[0] = seed;
	for (int i = 1; i < STATE_SIZE; ++i)
		state[i] = 69069 * state[i-1];
	initialized = true;
}

static inline uint32_t rotl(uint32_t x, int k)
{
	return (x << k) | (x >> (32 - k));
}

uint32_t Util::Xoshiro128pp::getValue()
{
	if (!initialized) randomize();
	const uint32_t result = rotl(state[0] + state[3], 7) + state[0];
	const uint32_t t = state[1] << 9;
	state[2] ^= state[0];
	state[3] ^= state[1];
	state[1] ^= state[2];
	state[0] ^= state[3];
	state[2] ^= t;
	state[3] = rotl(state[3], 11);
	return result;
}
