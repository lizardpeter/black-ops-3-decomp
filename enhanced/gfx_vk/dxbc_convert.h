// gfx_vk/dxbc_convert.h: turns the game's compiled Direct3D shaders into SPIR-V, once, ahead of use.
//
// In: a DXBC container as the fastfiles hold it (Shader Model 5; pixel, vertex, geometry and compute programs: the
// game's fastfiles so far have no others). Out: SPIR-V 1.6 for Vulkan 1.3, with its registers at the bindings of
// gfx_device.h, and the list of those bindings. docs/vulkan.md, "Shaders", says how each part is carried over.
#pragma once

#include "gfx_device.h"

// Shaders converted earlier are kept on disk (disk_cache.h) and used only while this is the same. Raise it with every change
// of what comes out for any shader; tests/vulkan/test_convert.py fails when that was forgotten.
enum { DXBC_CONVERTER_VERSION = 1 };

struct DxbcShader
{
	GfxVkStage stage;
	u32 *spirv;                    // GfxVkPlatform_Free
	u32 wordCount;
	u32 bindingCount;
	GfxVkShaderBinding bindings[GFXVK_BINDINGS];
	// Registers between stages (a register is a location): which are there, and which are carried as integers. A
	// pixel shader's must agree with the vertex shader's it is drawn with.
	u32 inputs, integerInputs;
	u32 outputs, integerOutputs;
	const char *error;             // why it failed, or null
	u32 errorDetail;               // the opcode or value it failed on
};

bool Dxbc_Convert(const void *container, u32 size, DxbcShader *out);

// A vertex shader's inputs, from its container: the register (so the location) of the one with a name and index, or -1; and
// how many the vertex buffers must give, not counting the ones the hardware makes (vertex id, ...).
int Dxbc_InputRegister(const void *container, u32 size, const char *name, u32 index);
u32 Dxbc_InputCount(const void *container, u32 size);

// How much of the constant buffer in each slot a shader can read, in bytes (GfxVkShader::constantSizes): what its container
// declares. A buffer it indexes by a register is GFXVK_CONSTANTS_ALL.
void Dxbc_ConstantSizes(const void *container, u32 size, u16 *sizes);
