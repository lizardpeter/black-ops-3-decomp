// lz4/lz4.cpp, enhanced (P0093): the game's LZ4 r131 is LZ4 1.11.1.
//
// The game calls two of its functions: fastfile blocks (DB_DecompressIOStream 1414A1610) and in-memory files
// (MemFile_*) go through LZ4_decompress_safe, and in-memory files are packed with LZ4_compress_default. The block format has
// not changed. The library itself is external/lz4-1.11.1, unmodified (external/config/lz4-1.11.1/options.h).
#include <stdlib.h>

extern "C" {
int lz4_compress_fast_extState(void *state, const char *src, char *dst, int srcSize, int dstCapacity, int acceleration);
int lz4_decompress_safe(const char *src, char *dst, int compressedSize, int dstCapacity);
int LZ4_sizeofState(void);
}

// 14009BB60  lz4/lz4.c
// The original has its 16 KB of state on the stack; here it is allocated. Without memory: 0, as when dst is too small.
extern "C" int LZ4_compress_default(const char *src, char *dst, int srcSize, int dstCapacity)
{
	void *const state = malloc((size_t)LZ4_sizeofState());
	if (state == nullptr)
		return 0;
	const int size = lz4_compress_fast_extState(state, src, dst, srcSize, dstCapacity, 1);
	free(state);
	return size;
}

// 14009BBB0  lz4/lz4.c
extern "C" int LZ4_decompress_safe(const char *src, char *dst, int compressedSize, int dstCapacity)
{
	return lz4_decompress_safe(src, dst, compressedSize, dstCapacity);
}
