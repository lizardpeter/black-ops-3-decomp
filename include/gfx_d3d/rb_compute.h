// gfx_d3d/rb_compute.h (reconstructed): what the compute passes share. The exe has all of it inline in each of them. File and
// most names descriptive.
//
// A pass's body is a template over the calls it makes to the device: Direct3DCompute (rb_compute_d3d.h) or VulkanCompute
// (enhanced/gfx_vk/layer_compute.h).
//
//   static void SetReadWriteView(char *state, unsigned int slot, void *const *view, const unsigned int *initialCount = nullptr);
//                                                                                        null: nothing; and its counter as it is
//   static void Unmap(char *state, void *buffer);                                        of 141D7EDA0
//   static void SetShader(char *state, void *shader);
//   static void SetSampler(char *state, MaterialShaderType type, unsigned int slot, unsigned short samplerState);
//   static void SetBufferView(char *state, unsigned int slot, void *const *view);        to read, whatever the state says is there
//   static void BeginOverlap(char *state), EndOverlap(char *state);                      what is run between them needn't wait
//   static void SetScissor(char *state, const int *rect);                                x, y, width, height
//   static void Dispatch(char *state, unsigned int x, unsigned int y, unsigned int z);   groups
//   static void DispatchIndirect(char *state, void *arguments, unsigned int offset);     the groups are in the buffer (not a GfxBuffer)
//   static void ClearReadWriteView(void *view, const unsigned int *values);              on the game's own context
//   static void BeginShared(void *view), EndShared(void *view);                          what it is of is one for all the GPUs
//   static void FinishRecording(void *context, void **commandList);                      of a worker
//   FIXED                                                                                1: without the original's mistakes, as the
//                                                                                        enhanced build wants a pass
#pragma once

#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_material.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"

struct MaterialShaderArgument;

namespace compute
{
enum
{
	CODE_IMAGE_CONTROL_SIZE = 12,
	STATE_ARGUMENTS_CHANGED = 0x1DE2,   // a byte
};

// A code texture as an image, as a view (a pointer to one), or as part of a render target
inline void SetCodeSource(char *state, unsigned int index, const void *image, const void *view)
{
	*(const void **)(state + STATE_CODE_IMAGES + index * 8ull) = image;
	*(const void **)(state + STATE_CODE_TEXTURES + index * 8ull) = view;
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * (unsigned long long)CODE_IMAGE_CONTROL_SIZE;
	control[0] = 0;
	*(int *)(control + 8) = -1;
}

inline void SetCodeTargetPart(char *state, unsigned int index, unsigned short renderTarget, unsigned char part)
{
	SetCodeSource(state, index, nullptr, nullptr);
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * (unsigned long long)CODE_IMAGE_CONTROL_SIZE;
	control[0] = 1;
	*(unsigned short *)(control + 2) = renderTarget;
	control[4] = (char)part;
}

inline void SetConstant(char *state, unsigned int index, float x, float y, float z, float w)
{
	float *constant = (float *)(state + STATE_CODE_CONSTANTS + index * 16ull);
	constant[0] = x;
	constant[1] = y;
	constant[2] = z;
	constant[3] = w;
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + index * 2ull);
}

// The parts of a render target in the resolution the state draws in
inline const GfxResolutionParts *PartsOf(const char *state, unsigned int renderTarget)
{
	const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	return &target->resolutions[target->isSceneSized ? *(const unsigned int *)(state + STATE_TARGET_SURFACE) : 0];
}

// The buffer of a shadow map: the image pool's entry says which of two. The handle is checked against the entry's generation, but a
// mismatch then reads through a null entry (B0074).
inline const char *ShadowBuffer(const char *imageOwner)
{
	const char *owner = *(const char *const *)(imageOwner + 0x68);
	const unsigned int handle = *(const unsigned int *)owner;
	const char *entry = unk_15489DFD0 + (unsigned long long)(handle & 0x3FFF) * 0x38;
	if (((handle >> 14) ^ *(const unsigned int *)entry) & 0xF)
		entry = nullptr;
	return *(const volatile int *)(entry + 0x20) >= 3 ? owner + 0x60 : *(const char *const *)(owner + 0x88) + 0x10;
}

// Sets a compute shader's sampler whatever the state says is there. The original doesn't note it, and the state goes on saying what was
// there before (B0132).
template <typename Device>
inline void SetSamplerAlways(char *state, unsigned int slot, unsigned short samplerState)
{
	if (Device::FIXED)
		*(unsigned short *)(state + STATE_SAMPLERS + MTL_COMPUTE_SHADER * 0x20 + slot * 2) = samplerState;
	sub_141D4A500(samplerState);
	Device::SetSampler(state, MTL_COMPUTE_SHADER, slot, samplerState);
}

// Neither a material nor a compute shader is set
inline void Forget(char *state)
{
	*(void **)(state + STATE_MATERIAL) = nullptr;
	*(void **)(state + STATE_COMPUTE_SHADER) = nullptr;
}

template <typename Device>
inline void SetShader(char *state, const ComputeShader *shader)
{
	if (*(const ComputeShader *const *)(state + STATE_COMPUTE_SHADER) == shader)
		return;
	*(const ComputeShader **)(state + STATE_COMPUTE_SHADER) = shader;
	state[STATE_ARGUMENTS_CHANGED] = 1;
	Device::SetShader(state, shader ? shader->shader : nullptr);
}

template <typename Device>
inline void SetSampler(char *state, MaterialShaderType type, unsigned int slot, unsigned short samplerState)
{
	unsigned short *cached = (unsigned short *)(state + STATE_SAMPLERS + type * 0x20 + slot * 2);
	if (*cached == samplerState)
		return;
	*cached = samplerState;
	sub_141D4A500(samplerState);
	Device::SetSampler(state, type, slot, samplerState);
}
}
