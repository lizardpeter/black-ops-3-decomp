// gfx_d3d/rb_sunshadow_bodies.h (reconstructed): the bodies of rb_sunshadow.cpp's functions, over a device (rb_compute.h). File
// name descriptive.
#pragma once

#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_meshdata.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_compute.h"
#include "gfx_d3d/rb_sunshadow.h"

namespace sunshadow
{
enum
{
	VIEW_SHADOW_IMAGE_OWNER = 0x350,
	VIEW_SHADOW_TILES = 0x1664,        // int: along a side
	VIEW_SHADOW_FIRST_SLICE = 0x1668,  // int
	VIEW_SHADOW_CACHE = 0x1F10,
	VIEW_SHADOW_TARGET = 0x1F18,       // u16
	RT_SHADOW_COPY = 6,
};

template <typename Device>
inline void DispatchTiles(char *state, const GfxShadowTileList *tiles, unsigned int perElement)
{
	sub_141D7EC90(const_cast<GfxBuffer *>(&tiles->buffer), tiles->data, tiles->count / perElement * 4);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 1, &tiles->buffer);
	const unsigned int count = tiles->count;
	R_FlushConstantBuffers(state);
	Device::Dispatch(state, count, 1, 1);
}

template <typename Device>
inline void UpdateCache(char *state, const char *viewInfo, int index)
{
	const auto Cache = [&] { return *(const GfxShadowCache *const *)(viewInfo + VIEW_SHADOW_CACHE); };
	const GfxShadowCachePart *part = &Cache()->parts[index];
	const auto Target = [&] { return *(const unsigned short *)(viewInfo + VIEW_SHADOW_TARGET); };
	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, RT_SHADOW_COPY)->rwTextures[RT_COLOR0]);
	if (part->copiedCount > 0)
	{
		R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 0, &compute::PartsOf(state, Target())->textures[RT_DEPTH]);
		compute::SetShader<Device>(state, &unk_1486F0B38->variants[0]);
		for (int i = 0; i < part->copiedCount; i++)
			sub_141D6FB00(state, &part->copied[i], 1);
	}
	if (part->cleared.count)
	{
		compute::SetShader<Device>(state, &unk_1486F0B28->variants[0]);
		R_SetBuffer(state, MTL_COMPUTE_SHADER, 0, compute::ShadowBuffer(*(const char *const *)(viewInfo + VIEW_SHADOW_IMAGE_OWNER)));
		R_SetConstantBuffer(state, 4, &Cache()->constants);
		sub_141D6FB00(state, &part->cleared, 16);
	}
	Device::SetReadWriteView(state, 0, nullptr);

	// the tiles that were kept, drawn into the shadow map's own slice
	const int quads = part->quadCount;
	if (!quads)
		return;
	GfxMeshData *mesh = &unk_148704EF8[index];
	unsigned int first = R_BeginUpdateBatchedQuadMesh(mesh, quads);
	int size = *(const int *)(viewInfo + VIEW_SHADOW_TILES);
	const unsigned int start = first;
	GfxTileWalk walk;
	walk.size = size;
	walk.open = false;
	const GfxTileQuads out = {&size, &mesh, &first};
	sub_141D70190(&walk, part->tiles, &out);
	sub_141DC64A0(mesh);
	RB_SetRenderTargetSlice(state, Target(), (unsigned int)(*(const int *)(viewInfo + VIEW_SHADOW_FIRST_SLICE) + index));
	compute::SetCodeTargetPart(state, 0x10, RT_SHADOW_COPY, RT_COLOR0);
	compute::SetConstant(state, 0xBB, 0.0f, (float)(int)((unsigned int)size << 5), 0.0f, 0.0f);
	compute::SetConstant(state, 0xBC, 1.0f, 0.0f, 1.0f, 0.0f);
	if (*(const int *)(state + STATE_UNKNOWN_566C) != 2)
	{
		*(int *)(state + STATE_UNKNOWN_566C) = 2;
		((float *)(state + STATE_DEPTH_RANGE))[0] = 1.0f;
		((float *)(state + STATE_DEPTH_RANGE))[1] = 0.0f;
		if (void *device = *(void **)(state + STATE_DEVICE))
			sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), 1.0f, 0.0f);
	}
	R_DrawBatchedQuadMesh(state, unk_1486F0B88, mesh, quads, start);
	sub_141DEE0A0(state, RT_SHADOW_COPY, RT_COLOR0);
	RB_SetRenderTarget(state, 0);
	memset(state + 0x1D80, 0, 0x18);  // the blend, depth-stencil and rasterizer states, shaders and compute shader set last
	memset(state + 0x1DA0, 0, 0x38);
	*(int *)(state + 0x1DD8) = 0;
	*(int *)(state + 0x80FC) = 0;
	*(void **)(state + 0x4110) = nullptr;
}
}
