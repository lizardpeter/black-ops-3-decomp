// Drawing what the back end has gathered in `tess`. Source path from the PS4 builds (gfx_d3d/rb_shade.cpp, where
// this code is inline in RB_EndTessSurface).

#include "gfx_d3d/rb_shade.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"
#include "universal/sys_critsect.h"

// Appends the tess vertices to the dynamic vertex buffer and returns the offset they went to (the engine's
// R_SetVertexData, inline in the exe). The buffer is discarded when nothing in it is in use. P0061 (B0065): the
// buffer starts over at 0 when the vertices would not fit, and nothing is copied when Map fails.
static int SetTessVertexData()
{
	const int vertexCount = *(const int *)(tess + TESS_VERTEX_COUNT);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	const long long bytes = (long long)vertexCount * TESS_VERTEX_SIZE;
	void *buffer = gfxBuf_dynamicVertexBuffer.buffer;
	// P0061 (B0065): the vertices must fit the dynamic vertex buffer; the PS4 build starts the buffer over at 0
	// when they do not (a negative count is refused the same way).
	if (bytes < 0 || (long long)gfxBuf_dynamicVertexBuffer.used + bytes > gfxBuf_dynamicVertexBuffer.total)
		gfxBuf_dynamicVertexBuffer.used = 0;
	const int used = gfxBuf_dynamicVertexBuffer.used;
	const unsigned int mapType = used != 0 ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
	const long long offset = used;
	D3D11_MAPPED_SUBRESOURCE mapped;
	mapped.pData = nullptr;
	mapped.RowPitch = 0;
	mapped.DepthPitch = 0;
	const int hr = ComCall<int>(dx_context, CTX_Map, buffer, 0u, mapType, 0u, &mapped);
	if (hr >= 0 && mapped.pData != nullptr)
		memcpy((char *)mapped.pData + offset, tess, (size_t)bytes);
	ComCall<void>(dx_context, CTX_Unmap, buffer, 0u);
	const int start = used;
	if (hr >= 0)
		gfxBuf_dynamicVertexBuffer.used = used + (int)bytes;
	ScopedCriticalSection_Destruct(&lock);
	return start;
}

// 141D6B7F0  gfx_d3d/rb_shade.cpp
// Uploads the tess vertices and draws them with the state's technique: render states, shaders, arguments, input
// layout, the dynamic vertex buffer as the one stream, then an indexed draw of the caller's triangles from the
// index buffer already set. Name from the engine's earlier games, which have this function in this file with the
// same steps (vertex data, technique set-up, stream, R_DrawIndexedPrimitive); the PS4 builds have it inline in
// RB_EndTessSurface.
void R_DrawTessTechnique(char *state, const GfxDrawPrimArgs *args)
{
	const int start = SetTessVertexData();
	R_SetupTechniqueDraw(state);
	sub_141D45060(state, gfxBuf_dynamicVertexBuffer.buffer, start, TESS_VERTEX_SIZE);

	// the PS4 builds' R_DrawIndexedPrimitive(GfxCmdBufState*, GfxDrawPrimArgs const*), inline
	const int triCount = args->triCount;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141DF1D00(state);
	const int indexCount = (args->primType != 0 ? 3 : 4) * triCount;
	int instanceCount = args->instanceCount;
	const int baseIndex = args->baseIndex;
	int baseInstance;
	if (instanceCount)
	{
		baseInstance = args->baseInstance;
	}
	else
	{
		baseInstance = 0;
		instanceCount = 1;
	}
	ComCall<void>(device, CTX_DrawIndexedInstanced, indexCount, instanceCount, baseIndex, 0, baseInstance);
}
