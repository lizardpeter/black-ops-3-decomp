// xxhash/xxhash.cpp, enhanced (P0097): the game's XXH32 and XXH64 are xxHash 0.8.4's.
//
// The algorithms are fixed, so every hash is the same; the game keeps some in its files and compares them.
#include <stddef.h>

extern "C" {
unsigned int xxh084_XXH32(const void *input, size_t length, unsigned int seed);
unsigned long long xxh084_XXH64(const void *input, size_t length, unsigned long long seed);
}

// 1400BE9A0  libs/xxhash/xxhash.cpp
unsigned int XXH32(const void *input, size_t length, unsigned int seed)
{
	return xxh084_XXH32(input, length, seed);
}

// 1400BEAF0  libs/xxhash/xxhash.cpp
unsigned long long XXH64(const void *input, size_t length, unsigned long long seed)
{
	return xxh084_XXH64(input, length, seed);
}
