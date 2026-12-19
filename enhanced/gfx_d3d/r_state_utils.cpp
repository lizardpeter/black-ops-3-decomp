// gfx_d3d/r_state_utils.cpp, enhanced: the constant-buffer flush with the Map result checked
// (P0064 / B0053). Other functions in this translation unit stay the faithful src/ ones.

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/r_dvars.h"
#include "universal/dvar.h"

extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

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
		mapped.pData = nullptr;
		mapped.RowPitch = 0;
		mapped.DepthPitch = 0;
		const int hr = ComCall<int>(device, CTX_Map, buffer, 0u, (unsigned int)D3D11_MAP_WRITE_DISCARD, 0u, &mapped);
		if (hr >= 0 && mapped.pData != nullptr)
		{
			memcpy(mapped.pData, data, size);
			ComCall<void>(device, CTX_Unmap, buffer, 0u);
			*dirty = 0;
		}
	}
}

// 141DF1E00  gfx_d3d/r_state_utils.cpp
// P0064 (B0053): a failed Map (negative HRESULT or no mapped pointer) copies nothing, does not call Unmap and
// leaves the buffer's dirty byte set so the upload is tried again; successful uploads are the original's.
void R_FlushConstantBuffers(char *state)
{
	FlushConstantBuffers(state);
}

// 141DF1D00  gfx_d3d/r_state_utils.cpp (the template's second instantiation; the same flush)
void sub_141DF1D00(char *state)
{
	FlushConstantBuffers(state);
}

// ---- sampler states (P0065 / B0072) ----------------------------------------------------------------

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
	int quality = Dvar_GetInt(r_texFilterQuality);
	// P0065 (B0072): the table has rows 0..2; clamp so the index cannot read the stack.
	if (quality < 0)
		quality = 0;
	else if (quality > 2)
		quality = 2;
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
