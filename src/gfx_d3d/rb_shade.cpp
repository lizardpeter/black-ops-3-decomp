// Drawing what the back end has gathered in `tess`. Source path from the PS4 builds (gfx_d3d/rb_shade.cpp, where
// this code is inline in RB_EndTessSurface).

#include "gfx_d3d/rb_shade.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"
#include "universal/sys_critsect.h"

// Appends the tess vertices to the dynamic vertex buffer and returns the offset they went to (the engine's
// R_SetVertexData, inline in the exe). The buffer is discarded when nothing in it is in use. Nothing checks that
// the vertices fit (B0065), and the copy is skipped only when buffer start + offset is null.
static int SetTessVertexData()
{
	const int vertexCount = *(const int *)(tess + TESS_VERTEX_COUNT);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	const int bytes = vertexCount * TESS_VERTEX_SIZE;
	void *buffer = gfxBuf_dynamicVertexBuffer.buffer;
	const unsigned int mapType =
		gfxBuf_dynamicVertexBuffer.used != 0 ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
	const long long offset = gfxBuf_dynamicVertexBuffer.used;
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, buffer, 0u, mapType, 0u, &mapped);
	char *dest = (char *)mapped.pData + offset;
	if (dest)
		memcpy(dest, tess, (size_t)(long long)bytes);
	ComCall<void>(dx_context, CTX_Unmap, buffer, 0u);
	const int start = gfxBuf_dynamicVertexBuffer.used;
	gfxBuf_dynamicVertexBuffer.used = gfxBuf_dynamicVertexBuffer.used + bytes;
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

// 141D6BAA0  gfx_d3d/rb_shade.cpp
// Draws the triangles gathered in tess, and empties it: the indices go to the end of the dynamic index buffer, or to its start
// when they don't fit after what is there, and the vertices with the draw. Every 2D command, and much of the 3D passes, ends
// here. Name from the PS4 builds.
void RB_EndTessSurface(char *state)
{
	GfxDrawPrimArgs args;
	args.instanceCount = 0;
	args.baseInstance = 0;
	R_FlushViewportAndScissorUnconditional(state);
	args.vertexCount = *(const int *)(tess + TESS_VERTEX_COUNT);
	args.primType = *(const int *)(tess + TESS_PRIM_TYPE);
	const int indexCount = *(const int *)(tess + TESS_INDEX_COUNT);
	args.triCount = indexCount / 3;
	GfxIndexBufferState *ib = &unk_14A32C1E0;
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		if (ib->used + indexCount > ib->total)
			ib->used = 0;
		args.baseIndex = ib->used;
		void *buffer = ib->buffer;
		D3D11_MAPPED_SUBRESOURCE mapped;
		ComCall<int>(dx_context, CTX_Map, buffer, 0u,
		             (unsigned int)(ib->used != 0 ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD), 0u, &mapped);
		char *dest = (char *)mapped.pData + (long long)(args.baseIndex * 2);
		if (dest)
			memcpy(dest, tess + TESS_INDICES, (size_t)(long long)(indexCount * 2));
		ComCall<void>(dx_context, CTX_Unmap, buffer, 0u);
		if (*(void **)(state + STATE_INDEX_BUFFER) != buffer)
		{
			*(void **)(state + STATE_INDEX_BUFFER) = buffer;
			ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetIndexBuffer, buffer, (unsigned int)DXGI_FORMAT_R16_UINT, 0u);
		}
		if (dest)
			ib->used += indexCount;
		ScopedCriticalSection_Destruct(&lock);
	}
	R_DrawTessTechnique(state, &args);
	*(int *)(tess + TESS_INDEX_COUNT) = 0;
	*(int *)(tess + TESS_VERTEX_COUNT) = 0;
}
