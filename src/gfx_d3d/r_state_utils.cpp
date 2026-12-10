// Flushing the state's constants to the device, and the device's sampler defaults. Source path from the PS4 builds
// (gfx_d3d/r_state_utils.cpp holds their R_FlushConstantBuffers<GfxDevice>); the sampler functions' file is assumed.

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_state.h"
#include "universal/dvar.h"

// The constant buffers' sizes: gfx_d3d/r_init.cpp's table (the buffers are made from it there).
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

enum
{
	SAMPLER_SLOTS = 16,
};

static void FlushConstantBuffers(char *state)
{
	for (unsigned int i = 0; i < CONSTANT_BUFFER_COUNT; i++)
	{
		char *dirty = state + STATE_CONSTANT_DIRTY + i;
		if (!*dirty)
			continue;
		void *device = *(void **)(state + STATE_DEVICE);
		const void *data = *(const void **)(state + STATE_CONSTANT_DATA + i * 8);
		void *buffer = dx_constantBuffers[i];
		unsigned int size = s_constantBufferSize[i];
		D3D11_MAPPED_SUBRESOURCE mapped;
		ComCall<int>(device, CTX_Map, buffer, 0u, (unsigned int)D3D11_MAP_WRITE_DISCARD, 0u, &mapped);
		memcpy(mapped.pData, data, size);
		ComCall<void>(device, CTX_Unmap, buffer, 0u);
		*dirty = 0;
	}
}

// 141DF1E00  gfx_d3d/r_state_utils.cpp
// Uploads every constant buffer whose CPU copy changed: map with discard, copy the buffer's whole size, unmap, clear
// the dirty byte. The map's result is not checked (B0053). Name from the PS4 builds' R_FlushConstantBuffers<GfxDevice>.
void R_FlushConstantBuffers(char *state)
{
	FlushConstantBuffers(state);
}

// 141DF1D00  gfx_d3d/r_state_utils.cpp
// Instruction for instruction the same as 141DF1E00 (the PS4 builds instantiate the template for two device types).
void sub_141DF1D00(char *state)
{
	FlushConstantBuffers(state);
}

// Makes sure the default sampler state exists, then puts it in slot 0 and clears slots 1-15.
static void DefaultSamplers(void **samplers)
{
	sub_141D4A500(SAMPLER_STATE_DEFAULT);
	samplers[0] = dx_samplerStates[SAMPLER_STATE_DEFAULT];
	for (int i = 1; i < SAMPLER_SLOTS; i++)
		samplers[i] = nullptr;
}

// 141DF0B10  gfx_d3d/r_state_utils.cpp
// Resets a device's pixel-shader samplers.
void sub_141DF0B10(void *device)
{
	void *samplers[SAMPLER_SLOTS];
	DefaultSamplers(samplers);
	ComCall<void>(device, CTX_PSSetSamplers, 0u, (unsigned int)SAMPLER_SLOTS, samplers);
}

// 141DF0BB0  gfx_d3d/r_state_utils.cpp
// The same for the vertex shader.
void sub_141DF0BB0(void *device)
{
	void *samplers[SAMPLER_SLOTS];
	DefaultSamplers(samplers);
	ComCall<void>(device, CTX_VSSetSamplers, 0u, (unsigned int)SAMPLER_SLOTS, samplers);
}

// 141DF0C50  gfx_d3d/r_state_utils.cpp
// The same for the domain shader.
void sub_141DF0C50(void *device)
{
	void *samplers[SAMPLER_SLOTS];
	DefaultSamplers(samplers);
	ComCall<void>(device, CTX_DSSetSamplers, 0u, (unsigned int)SAMPLER_SLOTS, samplers);
}

// 141DF1F00  gfx_d3d/r_state_utils.cpp
// The same for the compute shader.
void sub_141DF1F00(void *device)
{
	void *samplers[SAMPLER_SLOTS];
	DefaultSamplers(samplers);
	ComCall<void>(device, CTX_CSSetSamplers, 0u, (unsigned int)SAMPLER_SLOTS, samplers);
}

// What the game's sampler-state bits stand for (d3d11.h values), as 141D4A500 reads them.
static const unsigned int s_samplerFilter[16] = {
	// by (bits 0-2) * 2 + bit 4 (linear between mips)
	0x00, 0x01,  // 0: point, or point with linear mips
	0x00, 0x01,  // 1: the same
	0x15, 0x15,  // 2: linear
	0x55, 0x55,  // 3-6: anisotropic
	0x55, 0x55,
	0x55, 0x55,
	0x55, 0x55,
	0x95, 0x95,  // 7: linear comparison (shadow maps)
};
static const unsigned int s_samplerAnisotropy[3][8] = {
	// by r_texFilterQuality, then bits 0-2
	{0, 0, 0, 2, 2, 2, 2, 0},
	{0, 0, 0, 2, 4, 8, 16, 0},
	{0, 0, 0, 16, 16, 16, 16, 0},
};
static const unsigned int s_samplerAddress[4] = {1, 3, 4, 2};  // wrap, clamp, border, mirror
static const float s_samplerBorder[2][4] = {{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};

struct D3D11_SAMPLER_DESC
{
	unsigned int Filter;
	unsigned int AddressU;
	unsigned int AddressV;
	unsigned int AddressW;
	float MipLODBias;
	unsigned int MaxAnisotropy;
	unsigned int ComparisonFunc;
	float BorderColor[4];
	float MinLOD;
	float MaxLOD;
};

// 141D4A500  gfx_d3d/r_state_utils.cpp
// Makes the device's sampler state for one of the game's sampler-state values the first time it is used. Bits 0-2
// pick the filter and, with r_texFilterQuality, the anisotropy; bit 4 adds linear filtering between mips; bits
// 5-6, 7-8 and 9-10 the U, V and W address modes; bit 11 a white border instead of black; mips are used only when
// bit 3 or 4 is set. Comparisons are "greater" (the depth buffer is reversed). The quality dvar is not range
// checked (B0072), and what CreateSamplerState returns is not looked at.
void sub_141D4A500(unsigned short samplerState)
{
	void **made = &dx_samplerStates[samplerState];
	if (*made)
		return;
	const unsigned int bits = samplerState;
	const int quality = Dvar_GetInt(r_texFilterQuality);
	D3D11_SAMPLER_DESC desc;
	desc.MaxAnisotropy = s_samplerAnisotropy[quality][bits & 7];
	desc.Filter = s_samplerFilter[(bits & 7) * 2 + ((bits >> 4) & 1)];
	desc.AddressU = s_samplerAddress[(bits >> 5) & 3];
	desc.AddressV = s_samplerAddress[(bits >> 7) & 3];
	desc.AddressW = s_samplerAddress[(bits >> 9) & 3];
	const float *border = s_samplerBorder[(bits >> 11) & 1];
	desc.BorderColor[0] = border[0];
	desc.BorderColor[1] = border[1];
	desc.BorderColor[2] = border[2];
	desc.BorderColor[3] = border[3];
	desc.MinLOD = 0.0f;
	desc.MaxLOD = (bits & 0x18) ? 3.402823466e+38f : 0.0f;
	desc.MipLODBias = 0.0f;
	desc.ComparisonFunc = 5;
	ComCall<int>(dx_device, DEV_CreateSamplerState, &desc, made);
}
