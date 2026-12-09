// The shader constant buffers. Source path from the PS4 builds (gfx_d3d/r_constantbuffers.cpp holds their
// R_SetConstantBuffer).

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_state.h"

// 141D7FFF0  gfx_d3d/r_constantbuffers.cpp
// Binds one constant buffer to the same slot of every shader stage: vertex, pixel, geometry, domain, hull, compute,
// in that order. A GfxSimpleBuffer starts with its ID3D11Buffer, so its address is the one-element array. Name from
// the PS4 builds' function of this shape (R_SetConstantBuffer(GfxCmdBufState*, unsigned int, GfxSimpleBuffer
// const*)). Nothing is cached: every call binds.
void R_SetConstantBuffer(char *state, unsigned int slot, const void *buffer)
{
	void *device = *(void **)(state + STATE_DEVICE);
	ComCall<void>(device, CTX_VSSetConstantBuffers, slot, 1u, buffer);
	ComCall<void>(device, CTX_PSSetConstantBuffers, slot, 1u, buffer);
	ComCall<void>(device, CTX_GSSetConstantBuffers, slot, 1u, buffer);
	ComCall<void>(device, CTX_DSSetConstantBuffers, slot, 1u, buffer);
	ComCall<void>(device, CTX_HSSetConstantBuffers, slot, 1u, buffer);
	ComCall<void>(device, CTX_CSSetConstantBuffers, slot, 1u, buffer);
}
