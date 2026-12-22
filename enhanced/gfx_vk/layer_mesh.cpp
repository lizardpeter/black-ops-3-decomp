// Meshes made at run time and the draws of the 2D passes, on Vulkan: the functions of r_meshdata.cpp and rb_shade.cpp that
// call the device (layer.h).
//
// Direct3D maps a buffer through the immediate context, so the original takes the context's lock around each of these
// (B0063). Here a mapped buffer is memory: nothing is locked, and there is nothing to unmap.

#include "layer.h"

#include <string.h>

namespace gfxvk
{
enum
{
	BATCHED_QUAD_COUNT = 0x400,
};

static char *MapBuffer(void *buffer, bool discard)
{
	GfxBufferObject *object = GfxObject_As<GfxBufferObject>(buffer);
	return object ? (char *)GfxBufferObject_Map(object, discard) : nullptr;
}

void sub_141DC63A0(GfxMeshData *mesh)
{
	mesh->vb.verts = MapBuffer(mesh->vb.buffer, mesh->vb.used == 0);
}

void sub_141DC64A0(GfxMeshData *mesh)
{
	mesh->vb.verts = nullptr;
}

static void UploadIndices(GfxMeshData *mesh, bool discard)
{
	const unsigned int count = mesh->totalIndexCount < mesh->indexCount ? mesh->totalIndexCount : mesh->indexCount;
	if (char *to = MapBuffer(mesh->ib, discard))
		memcpy(to, mesh->indices, count * 2ull);
}

void sub_141DC6570(GfxMeshData *mesh, unsigned char noOverwrite)
{
	UploadIndices(mesh, !noOverwrite);
}

void sub_141DC65F0(GfxMeshData *mesh, unsigned char noOverwrite)
{
	if (mesh->ib && mesh->indexCount)
		UploadIndices(mesh, !noOverwrite);
	if (!mesh->vb.buffer || !mesh->vb.used)
		return;
	const int bytes = mesh->vb.total < mesh->vb.used ? mesh->vb.total : mesh->vb.used;
	if (char *to = MapBuffer(mesh->vb.buffer, !noOverwrite))
		memcpy(to, mesh->vb.verts, (size_t)bytes);
}

static void SetQuadIndices(unsigned short *indices, unsigned int quad)
{
	static const unsigned char corners[6] = {3, 0, 2, 2, 0, 1};
	for (int i = 0; i < 6; i++)
		indices[i] = (unsigned short)(quad * 4 + corners[i]);
}

void R_SetQuadMesh(GfxMeshData *quadMesh, float x, float y, float w, float h, float s0, float t0, float s1, float t1)
{
	gfxvk::sub_141DC63A0(quadMesh);
	SetQuadIndices(quadMesh->indices, 0);
	if (quadMesh->vb.verts)
		R_UpdateBatchedQuadMesh(quadMesh, 0, x, y, w, h, s0, t0, s1, t1);  // the same four corners
	gfxvk::sub_141DC64A0(quadMesh);
	quadMesh->indexCount = 6;
	quadMesh->vb.used = 4 * sizeof(GfxQuadVertex);
	UploadIndices(quadMesh, true);
}

void R_InitBatchedQuadMesh(GfxMeshData *mesh)
{
	for (unsigned int quad = 0; quad < BATCHED_QUAD_COUNT; ++quad)
		SetQuadIndices(mesh->indices + quad * 6, quad);
	mesh->vb.verts = nullptr;
	mesh->indexCount = BATCHED_QUAD_COUNT * 6;
	mesh->vb.used = BATCHED_QUAD_COUNT * 4 * sizeof(GfxQuadVertex);
	UploadIndices(mesh, true);
}

static bool SetupQuadMeshDraw(char *state, const char *material, const GfxMeshData *quadMesh)
{
	const char *techniqueSet = *(const char *const *)(material + MATERIAL_TECHNIQUE_SET);
	const char *const technique = *(const char *const *)(techniqueSet + TECHNIQUE_SET_TECHNIQUES + TECHNIQUE_UNLIT * 8);
	if (!technique)
		return false;
	*(const char **)(state + STATE_TECHNIQUE) = technique;
	*(const char **)(state + STATE_MATERIAL) = material;
	*(unsigned char *)(state + STATE_TECHNIQUE_TYPE) = TECHNIQUE_UNLIT;
	*(int *)(state + STATE_VERTEX_TYPE) = 0;
	RB_Set2D(state);
	if (state[STATE_VIEWPORT_CHANGED])
		gfxvk::R_FlushViewportAndScissorUnconditional(state);
	SetupTechniqueDraw(state);
	SetIndexBuffer(state, quadMesh->ib);
	SetStreams(state, quadMesh->vb.buffer, 0, (int)quadMesh->vertSize, nullptr, 0, nullptr, 0);
	gfxvk::sub_141DF1D00(state);
	return true;
}

void R_DrawQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh)
{
	if (!SetupQuadMeshDraw(state, material, quadMesh))
		return;
	if (GfxContext *context = Context(state))
		context->DrawIndexed(6, 1, 0, 0, 0);
}

void R_DrawBatchedQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh, int quadCount, int firstQuad)
{
	if (!SetupQuadMeshDraw(state, material, quadMesh))
		return;
	if (GfxContext *context = Context(state))
		context->DrawIndexed((u32)quadCount * 6, 1, (u32)firstQuad * 6, 0, 0);
}

// The tess vertices go to the end of the dynamic vertex buffer, or to its start when they don't fit after what is there.
// Starting over gives the buffer new memory, where the enhanced Direct3D version relies on Map to (P0070).
static int SetTessVertexData()
{
	GfxVertexBufferState *vb = &gfxBuf_dynamicVertexBuffer;
	const long long bytes = (long long)*(const int *)(tess + TESS_VERTEX_COUNT) * TESS_VERTEX_SIZE;
	if (bytes < 0 || vb->used + bytes > vb->total)
		vb->used = 0;
	const int start = vb->used;
	char *to = bytes >= 0 && bytes <= vb->total ? MapBuffer(vb->buffer, start == 0) : nullptr;
	if (to)
	{
		memcpy(to + start, tess, (size_t)bytes);
		vb->used = start + (int)bytes;
	}
	return start;
}

void R_DrawTessTechnique(char *state, const GfxDrawPrimArgs *args)
{
	const int start = SetTessVertexData();
	SetupTechniqueDraw(state);
	SetStreams(state, gfxBuf_dynamicVertexBuffer.buffer, start, TESS_VERTEX_SIZE, nullptr, 0, nullptr, 0);
	gfxvk::sub_141DF1D00(state);
	const int indexCount = (args->primType != 0 ? 3 : 4) * args->triCount;
	const bool instanced = args->instanceCount != 0;
	if (GfxContext *context = Context(state))
		context->DrawIndexed((u32)indexCount, instanced ? (u32)args->instanceCount : 1, (u32)args->baseIndex, 0,
			instanced ? (u32)args->baseInstance : 0);
}

void RB_EndTessSurface(char *state)
{
	gfxvk::R_FlushViewportAndScissorUnconditional(state);
	GfxIndexBufferState *ib = &unk_14A32C1E0;
	const int count = *(const int *)(tess + TESS_INDEX_COUNT);
	if (count < 0 || (long long)ib->used + count > ib->total)
		ib->used = 0;
	char *to = count >= 0 && count <= ib->total ? MapBuffer(ib->buffer, ib->used == 0) : nullptr;
	if (to)
	{
		memcpy(to + ib->used * 2ll, tess + TESS_INDICES, count * 2ull);
		SetIndexBuffer(state, ib->buffer);
		const GfxDrawPrimArgs args = {*(const int *)(tess + TESS_VERTEX_COUNT), count / 3, ib->used, 0, 0,
			*(const int *)(tess + TESS_PRIM_TYPE)};
		ib->used += count;
		gfxvk::R_DrawTessTechnique(state, &args);
	}
	*(int *)(tess + TESS_INDEX_COUNT) = 0;
	*(int *)(tess + TESS_VERTEX_COUNT) = 0;
}
}
