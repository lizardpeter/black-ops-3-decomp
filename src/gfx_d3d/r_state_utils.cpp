// Flushing the state's constants to the device, and the device's sampler defaults. Source path from the PS4 builds
// (gfx_d3d/r_state_utils.cpp holds their R_FlushConstantBuffers<GfxDevice>); the sampler functions' file is assumed.

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"

// The constant buffers' sizes: gfx_d3d/r_init.cpp's table (the buffers are made from it there).
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

enum
{
	D3D11_MAP_WRITE_DISCARD = 4,
	SAMPLER_SLOTS = 16,
};

struct D3D11_MAPPED_SUBRESOURCE
{
	void *pData;
	unsigned int RowPitch;
	unsigned int DepthPitch;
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
