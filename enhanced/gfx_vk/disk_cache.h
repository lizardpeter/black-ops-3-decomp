// gfx_vk/disk_cache.h: what the renderer keeps on disk from one start of the game to the next.
//
// Two files in <game folder>\cache:
// - vulkan_shaders.bin: the game's shaders as SPIR-V (dxbc_convert.h), added to as new ones are loaded.
// - vulkan_pipelines.bin: the driver's own compiled code (a VkPipelineCache), which only that driver and GPU can use.
// Nothing depends on them. Without them, or with any part of them damaged, old or not writable, shaders are converted and
// pipelines compiled as on the first start; they can be deleted at any time.
#pragma once

#include "dxbc_convert.h"

// What a converted shader is found by: its bytecode's hash of itself, and a checksum of the bytes as they are, so that bytecode
// changed without a new hash is another shader.
struct GfxVkShaderKey
{
	u8 hash[16];
	u64 checksum;
	u32 length;
};

struct GfxVkDiskCacheCounts
{
	u32 shadersKnown;              // in the file when it was opened
	u32 shadersLoaded;             // from it
	u32 shadersDamaged;            // found in it, but not as they were written
	u32 shadersWritten;
	u32 shadersDropped;            // new ones that could not be written
	u64 pipelineBytesLoaded, pipelineBytesWritten;
	u32 pipelineSaves;
};

// Once the device is there, before the first shader. Makes gfxVk.pipelineCache.
void GfxVkDiskCache_Open();
// Before the device goes: writes what is left to write. Without it (the game is killed, or ends in an error) the shaders and
// pipelines of the last minute may be missing the next time, nothing more.
void GfxVkDiskCache_Close();

// The next two from any thread; nothing is written on it, and the disk is only read for the shader asked for.
GfxVkShaderKey GfxVkDiskCache_Key(const void *bytecode, u32 length);
bool GfxVkDiskCache_LoadShader(const GfxVkShaderKey *key, DxbcShader *out);
// Takes over `shader`'s words, to write them soon.
void GfxVkDiskCache_KeepShader(const GfxVkShaderKey *key, DxbcShader *shader);
GfxVkDiskCacheCounts GfxVkDiskCache_Counts();
