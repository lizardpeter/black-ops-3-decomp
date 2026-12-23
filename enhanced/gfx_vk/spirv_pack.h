// gfx_vk/spirv_pack.h: makes SPIR-V small for the disk (disk_cache.cpp). The game's shaders are about 270 MB of it, and a
// tenth of that packed.
#pragma once

#include "vk_device.h"

enum { SPIRV_PACK_WORDS = 1 << 24 };  // the longest program taken: 64 MB, a hundred times the game's longest

// The most a program of so many words can take packed.
u64 Spirv_PackBound(u32 wordCount);
// Into `out`, which has room for Spirv_PackBound. The size, or 0 when memory ran out or the words aren't whole instructions.
u32 Spirv_Pack(const u32 *words, u32 wordCount, u8 *out);
// A checksum of some bytes, carried on from another's. It is there to find damage, not to stand up to someone making a file.
u64 Spirv_Checksum(const void *data, u64 size, u64 from);
// Exactly `wordCount` words, or false. Any bytes at all may be given: nothing outside the two buffers is touched.
bool Spirv_Unpack(const u8 *packed, u32 size, u32 *words, u32 wordCount);
