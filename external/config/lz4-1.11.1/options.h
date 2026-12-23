/* LZ4 inside the enhanced DLL: no C library headers, its names apart from the exe's older copy, and only the game's
 * memcpy, memset and memmove. The state for compressing is given by enhanced/lz4/lz4.cpp, never on the stack. */
#pragma once
#include <stddef.h>
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
void *memmove(void *dst, const void *src, size_t n);
#define LZ4_FREESTANDING 1
#define LZ4_memcpy(dst, src, n) memcpy(dst, src, n)
#define LZ4_memset(dst, c, n) memset(dst, c, n)
#define LZ4_memmove(dst, src, n) memmove(dst, src, n)
#define LZ4_compress_default lz4_compress_default
#define LZ4_compress_fast_extState lz4_compress_fast_extState
#define LZ4_decompress_safe lz4_decompress_safe
