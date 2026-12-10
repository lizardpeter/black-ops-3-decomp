// Meshes built at run time. Source path and function names from the PS4 builds (gfx_d3d/r_meshdata.cpp).

#include "gfx_d3d/r_meshdata.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"
#include "universal/sys_critsect.h"

enum
{
	BATCHED_QUAD_COUNT = 0x400,  // the quads R_InitBatchedQuadMesh writes indices for
};

// 141DC63A0  gfx_d3d/r_meshdata.cpp
// Maps the mesh's vertex buffer for writing and points the mesh's vertices at it: discarding the old contents
// when none of it is in use, keeping them otherwise. Map's result is not looked at (B0061).
void sub_141DC63A0(GfxMeshData *mesh)
{
	void *buffer = mesh->vb.buffer;
	const int used = mesh->vb.used;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, buffer, 0u,
		(unsigned int)(used != 0 ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD), 0u, &mapped);
	mesh->vb.verts = (char *)mapped.pData;
	ScopedCriticalSection_Destruct(&lock);
}

// 141DC64A0  gfx_d3d/r_meshdata.cpp
// Unmaps the mesh's vertex buffer when 141DC63A0 has mapped it.
void sub_141DC64A0(GfxMeshData *mesh)
{
	if (!mesh->vb.verts)
		return;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<void>(dx_context, CTX_Unmap, mesh->vb.buffer, 0u);
	ScopedCriticalSection_Destruct(&lock);
	mesh->vb.verts = nullptr;
}

// Copies the mesh's indices in use (no more than its buffer holds) into its index buffer. The caller holds the
// device context's lock.
static void UploadIndices(GfxMeshData *mesh, unsigned int mapType)
{
	const unsigned int total = mesh->totalIndexCount;
	unsigned int count = mesh->indexCount;
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, mesh->ib, 0u, mapType, 0u, &mapped);
	if (total < count)
		count = total;
	memcpy(mapped.pData, mesh->indices, count * 2);
	ComCall<void>(dx_context, CTX_Unmap, mesh->ib, 0u);
}

// 141DC6570  gfx_d3d/r_meshdata.cpp
// Uploads the mesh's indices: over the buffer's old contents (0), or keeping them (1).
void sub_141DC6570(GfxMeshData *mesh, unsigned char noOverwrite)
{
	UploadIndices(mesh, (unsigned int)noOverwrite + D3D11_MAP_WRITE_DISCARD);
}

// 141DC65F0  gfx_d3d/r_meshdata.cpp
// Uploads the mesh's indices and vertices, each when the mesh has that buffer and something in it. The vertices
// here are the mesh's own copy in memory (not the mapping 141DC63A0 makes).
void sub_141DC65F0(GfxMeshData *mesh, unsigned char noOverwrite)
{
	if (mesh->ib && mesh->indexCount)
		sub_141DC6570(mesh, noOverwrite);
	if (!mesh->vb.buffer || !mesh->vb.used)
		return;
	int bytes = mesh->vb.used;
	const int total = mesh->vb.total;
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, mesh->vb.buffer, 0u, (unsigned int)noOverwrite + D3D11_MAP_WRITE_DISCARD, 0u,
		&mapped);
	if (total < bytes)
		bytes = total;
	memcpy(mapped.pData, mesh->vb.verts, (size_t)(long long)bytes);
	ComCall<void>(dx_context, CTX_Unmap, mesh->vb.buffer, 0u);
}

// The four corners of a quad: white, facing the viewer, at depth 0.
static void SetQuadVerts(GfxQuadVertex *verts, float x, float y, float w, float h, float s0, float t0, float s1,
	float t1)
{
	const float corners[4][4] = {
		{x, y, s0, t0},
		{x + w, y, s1, t0},
		{x + w, y + h, s1, t1},
		{x, y + h, s0, t1},
	};
	for (int i = 0; i < 4; ++i)
	{
		verts[i].xyzw[0] = corners[i][0];
		verts[i].xyzw[1] = corners[i][1];
		verts[i].xyzw[2] = 0.0f;
		verts[i].xyzw[3] = 1.0f;
		verts[i].normal = 0x3FFE7F7F;
		verts[i].color = 0xFFFFFFFF;
		verts[i].texCoord[0] = corners[i][2];
		verts[i].texCoord[1] = corners[i][3];
	}
}

// The six indices of quad n's two triangles.
static void SetQuadIndices(unsigned short *indices, unsigned short n)
{
	const unsigned short base = (unsigned short)(n * 4);
	indices[0] = (unsigned short)(base + 3);
	indices[1] = base;
	indices[2] = (unsigned short)(base + 2);
	indices[3] = (unsigned short)(base + 2);
	indices[4] = base;
	indices[5] = (unsigned short)(base + 1);
}

// Uploads the mesh's indices under the device context's lock.
static void LockAndUploadIndices(GfxMeshData *mesh)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	UploadIndices(mesh, D3D11_MAP_WRITE_DISCARD);
	ScopedCriticalSection_Destruct(&lock);
}

// 141DC66A0  gfx_d3d/r_meshdata.cpp
// Makes the mesh one quad at (x, y) of size (w, h) with texture coordinates (s0, t0)-(s1, t1): the vertices are
// written straight into the mapped vertex buffer, the indices into memory and then uploaded. The PS4 builds'
// function also takes the colour; here it is always white.
void R_SetQuadMesh(GfxMeshData *quadMesh, float x, float y, float w, float h, float s0, float t0, float s1, float t1)
{
	sub_141DC63A0(quadMesh);
	SetQuadIndices(quadMesh->indices, 0);
	SetQuadVerts((GfxQuadVertex *)quadMesh->vb.verts, x, y, w, h, s0, t0, s1, t1);
	sub_141DC64A0(quadMesh);
	quadMesh->indexCount = 6;
	quadMesh->vb.used = 4 * sizeof(GfxQuadVertex);
	LockAndUploadIndices(quadMesh);
}

// 141DC6A50  gfx_d3d/r_meshdata.cpp
// Writes and uploads the indices of 0x400 quads and marks all their vertices in use. The vertex buffer is mapped
// and unmapped around writing the indices, though nothing is written to it. The PS4 builds' function takes the
// quad count.
void R_InitBatchedQuadMesh(GfxMeshData *mesh)
{
	sub_141DC63A0(mesh);
	unsigned short *indices = mesh->indices;
	for (unsigned short quad = 0; quad < BATCHED_QUAD_COUNT; ++quad)
		SetQuadIndices(indices + quad * 6, quad);
	sub_141DC64A0(mesh);
	mesh->indexCount = BATCHED_QUAD_COUNT * 6;
	mesh->vb.used = BATCHED_QUAD_COUNT * 4 * sizeof(GfxQuadVertex);
	LockAndUploadIndices(mesh);
}

// Takes room for vertCount vertices at the end of the mesh's mapped vertices. False when the buffer is not mapped
// or the room is not there. (The PS4 builds' R_ReserveMeshVerts, inlined in the exe.)
static bool ReserveMeshVerts(GfxMeshData *mesh, int vertCount, unsigned int *baseVertex)
{
	const int bytes = (int)((unsigned int)vertCount * mesh->vertSize);
	if (!mesh->vb.verts || mesh->vb.used + bytes > mesh->vb.total)
		return false;
	const int start = __sync_fetch_and_add(&mesh->vb.used, bytes);
	if (start + bytes > mesh->vb.total)
	{
		__sync_fetch_and_add(&mesh->vb.used, -bytes);
		return false;
	}
	*baseVertex = (unsigned int)start / mesh->vertSize;
	return true;
}

// 141DC6C60  gfx_d3d/r_meshdata.cpp
// Maps the mesh's vertices and takes room for quadCount quads, starting the mesh again from empty (unmapping and
// mapping again, which discards the buffer) when the room is not there. Returns the first quad's index; when
// even the empty mesh cannot hold them, whatever was in memory (B0062).
unsigned int R_BeginUpdateBatchedQuadMesh(GfxMeshData *mesh, int quadCount)
{
	unsigned int baseVertex;
	sub_141DC63A0(mesh);
	if (!ReserveMeshVerts(mesh, quadCount * 4, &baseVertex))
	{
		sub_141DC64A0(mesh);
		mesh->vb.used = 0;
		mesh->indexCount = 0;
		sub_141DC63A0(mesh);
		ReserveMeshVerts(mesh, quadCount * 4, &baseVertex);
	}
	return baseVertex >> 2;
}

// 141DC6D10  gfx_d3d/r_meshdata.cpp
// Writes one quad of a batched quad mesh into the mapped vertices.
void R_UpdateBatchedQuadMesh(GfxMeshData *mesh, int quad, float x, float y, float w, float h, float s0, float t0,
	float s1, float t1)
{
	SetQuadVerts((GfxQuadVertex *)mesh->vb.verts + (long long)(quad * 4), x, y, w, h, s0, t0, s1, t1);
}

// Makes the material's unlit technique current and sets everything a quad mesh draw needs except the draw itself:
// 2D projection, viewport, render states, shaders and their arguments, input layout, index buffer and the one
// vertex stream. False, with nothing done, when the material has no unlit technique.
static bool SetupQuadMeshDraw(char *state, const char *material, const GfxMeshData *quadMesh)
{
	const char *techniqueSet = *(const char *const *)(material + MATERIAL_TECHNIQUE_SET);
	const char *technique = *(const char *const *)(techniqueSet + TECHNIQUE_SET_TECHNIQUES + TECHNIQUE_UNLIT * 8);
	if (!technique)
		return false;
	*(const char **)(state + STATE_TECHNIQUE) = technique;
	*(const char **)(state + STATE_MATERIAL) = material;
	*(unsigned char *)(state + STATE_TECHNIQUE_TYPE) = TECHNIQUE_UNLIT;
	*(int *)(state + STATE_VERTEX_TYPE) = 0;
	RB_Set2D(state);
	if (*(unsigned char *)(state + STATE_VIEWPORT_CHANGED))
		R_FlushViewportAndScissorUnconditional(state);

	technique = *(const char **)(state + STATE_TECHNIQUE);
	const char *drawMethod = technique + TECHNIQUE_DRAW_METHODS
		+ (unsigned long long)*(unsigned char *)(state + STATE_DRAW_METHOD_TYPE) * TECHNIQUE_DRAW_METHOD_SIZE;
	*(const char **)(state + STATE_PIPELINE) = drawMethod;
	const char *stateMap = *(const char *const *)(technique + TECHNIQUE_STATE_MAP);
	R_SetStateInternal(state, *(void *const *)(stateMap + STATE_MAP_BLEND_STATE),
		*(void *const *)(stateMap + STATE_MAP_DEPTH_STENCIL_STATE),
		*(void *const *)(stateMap + STATE_MAP_RASTERIZER_STATE), *(const unsigned char *)(stateMap + STATE_MAP_STENCIL_REF));
	R_SetShaderPipeline(state, drawMethod);
	R_SetupDrawMethodArgs(state, *(const unsigned char *)(drawMethod + PIPELINE_ARGUMENT_COUNT),
		*(void *const *)(drawMethod + PIPELINE_ARGUMENTS));
	R_UpdateVertexDecl(state);

	void *ib = quadMesh->ib;
	if (*(void **)(state + STATE_INDEX_BUFFER) != ib)
	{
		*(void **)(state + STATE_INDEX_BUFFER) = ib;
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetIndexBuffer, ib, DXGI_FORMAT_R16_UINT, 0);
	}
	sub_141D45060(state, quadMesh->vb.buffer, 0, (int)quadMesh->vertSize);
	return true;
}

// 141DC6900  gfx_d3d/r_meshdata.cpp
// Draws a mesh of one quad (two triangles) with the material's unlit technique.
void R_DrawQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh)
{
	if (!SetupQuadMeshDraw(state, material, quadMesh))
		return;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141DF1D00(state);
	ComCall<void>(device, CTX_DrawIndexedInstanced, 6, 1, 0, 0, 0);
}

// 141DC6E30  gfx_d3d/r_meshdata.cpp
// Draws quadCount quads of a batched quad mesh, from quad firstQuad on, with the material's unlit technique.
void R_DrawBatchedQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh, int quadCount,
	int firstQuad)
{
	if (!SetupQuadMeshDraw(state, material, quadMesh))
		return;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141DF1D00(state);
	ComCall<void>(device, CTX_DrawIndexedInstanced, quadCount * 6, 1, firstQuad * 6, 0, 0);
}
