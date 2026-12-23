// effectscore/fx_lens_flares_manager_bodies.h (reconstructed): the bodies of the lens flares' functions on the Direct3D boundary, over
// a device (gfx_d3d/rb_compute.h) that can also draw. File name descriptive.
//
//   static void SetIndexBuffer(char *state, void *buffer);                               16-bit indices
//   static void DrawIndexed(void *device, unsigned int count, unsigned int instances, unsigned int first, int baseVertex, unsigned int firstInstance);
#pragma once

#include "effectscore/fx_lens_flares_manager.h"
#include "gfx_d3d/r_state.h"
#include "universal/dvar.h"

namespace lensflares
{
enum
{
	CODE_TEXTURE_A = 0x1A,  // the code textures the query shader reads: the volumetric lights alpha (the PS4
	CODE_TEXTURE_B = 0x10,  // build's 0x18) and the scene depth before transparencies
	CODE_CONSTANT_LENS_FLARE = 0x43,
	CODE_IMAGE_TARGET_SIZE = 12,
	RT_DEPTH = 0,
	RT_COLOR0 = 2,
	VERTDECL_POS_COLOR = 6,
	UAV_SLOT_TOTAL_ALPHA = 6,
	UAV_SLOT_PIXEL_COUNT = 7,
};

inline char *CodeImageTarget(char *state, int index)
{
	return state + STATE_CODE_IMAGE_TARGETS + index * CODE_IMAGE_TARGET_SIZE;
}

// Points a code texture at one of the view's render targets instead of an image.
inline void SetCodeImageTarget(char *state, int index, unsigned short renderTarget, unsigned char part)
{
	char *target = CodeImageTarget(state, index);
	*(unsigned short *)(target + 2) = renderTarget;
	*(unsigned char *)target = 1;
	*(unsigned char *)(target + 4) = part;
	*(int *)(target + 8) = -1;
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
}

inline float *CodeConstant(char *state, int index)
{
	return (float *)(state + STATE_CODE_CONSTANTS + index * 16);
}

inline void CodeConstantWritten(char *state, int index)
{
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + index * 2);
}

template <typename Device>
inline void DrawQuery(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh,
	unsigned int instanceId, unsigned int sourceIndex)
{
	struct
	{
		void *buffer;
		unsigned char isTexture;
		char pad[7];
	} uavs[2];
	uavs[0].buffer = g_totalAlphaBuffer;
	uavs[0].isTexture = 0;
	uavs[1].buffer = g_pixelCountBuffer;
	uavs[1].isTexture = 0;
	R_SetPixelShaderUAVs(state, UAV_SLOT_TOTAL_ALPHA, 2, (const char *)uavs, (unsigned int *)unk_1430FACB0);

	SetCodeImageTarget(state, CODE_TEXTURE_A, *(const unsigned short *)(viewInfo + VIEW_VOLUMETRIC_LIGHTS_ALPHA),
		RT_COLOR0);
	SetCodeImageTarget(state, CODE_TEXTURE_B, *(const unsigned short *)(viewInfo + VIEW_MAIN_SCENE_DEPTH_BEFORE_OIT),
		RT_DEPTH);
	float *constant = CodeConstant(state, CODE_CONSTANT_LENS_FLARE);
	constant[1] = Dvar_GetBool(unk_1486BF690) ? 0.0f : 1.0f;
	constant[2] = 0.0f;
	constant[3] = 0.0f;
	constant[0] = (float)(long long)sourceIndex;
	CodeConstantWritten(state, CODE_CONSTANT_LENS_FLARE);

	const char *technique =
		*(const char *const *)(*(const char *const *)(*material + MATERIAL_TECHNIQUE_SET) + TECHNIQUE_SET_TECHNIQUES
			+ TECHNIQUE_UNLIT * 8);
	if (!technique)
		return;
	*(const char **)(state + STATE_MATERIAL) = *material;
	*(unsigned char *)(state + STATE_TECHNIQUE_TYPE) = TECHNIQUE_UNLIT;
	*(const char **)(state + STATE_TECHNIQUE) = technique;
	*(int *)(state + STATE_VERTEX_TYPE) = VERTDECL_POS_COLOR;
	R_Set3D(state);
	if (*(unsigned char *)(state + STATE_VIEWPORT_CHANGED))
		R_FlushViewportAndScissorUnconditional(state);
	R_SetupTechniqueDraw(state);

	void *ib = mesh->ib;
	if (*(void **)(state + STATE_INDEX_BUFFER) != ib)
	{
		*(void **)(state + STATE_INDEX_BUFFER) = ib;
		Device::SetIndexBuffer(state, ib);
	}
	sub_141D45060(state, mesh->vb.buffer, 0, (int)mesh->vertSize);
	const unsigned int indexCount = mesh->indexCount;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141DF1D00(state);
	Device::DrawIndexed(device, indexCount, 1, 0, 0, instanceId);

	*(void **)(state + STATE_CODE_IMAGES + CODE_TEXTURE_A * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + CODE_TEXTURE_A * 8) = nullptr;
	*(unsigned char *)CodeImageTarget(state, CODE_TEXTURE_A) = 0;
	*(int *)(CodeImageTarget(state, CODE_TEXTURE_A) + 8) = -1;
	R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
}

template <typename Device>
inline void KickOffQueries(char *manager, const char *viewInfo, char *state)
{
	*(void **)(manager + LENS_FLARES_QUERY_RENDERING_MATERIAL) = *(void **)(manager + LENS_FLARES_QUERY_MATERIAL);
	Device::SetReadWriteView(state, UAV_SLOT_TOTAL_ALPHA, (void *const *)(g_totalAlphaBuffer + 8));
	Device::SetReadWriteView(state, UAV_SLOT_PIXEL_COUNT, (void *const *)(g_pixelCountBuffer + 8));

	void **shader = (void **)(unk_1486EFEF0 + 0x10);
	if (*(void ***)(state + STATE_COMPUTE_SHADER) != shader)
	{
		*(void ***)(state + STATE_COMPUTE_SHADER) = shader;
		*(unsigned char *)(state + STATE_SHADER_CHANGED + MTL_COMPUTE_SHADER) = 1;
		Device::SetShader(state, shader ? *shader : nullptr);
	}

	float *constant = CodeConstant(state, CODE_CONSTANT_LENS_FLARE);
	constant[0] = *(const float *)(viewInfo + VIEW_LENS_FLARE_CONSTANT);
	constant[1] = 0.0f;
	constant[3] = 0.0f;
	constant[2] = 0.0f;
	CodeConstantWritten(state, CODE_CONSTANT_LENS_FLARE);
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, 1, 1, 1);

	Device::SetReadWriteView(state, UAV_SLOT_PIXEL_COUNT, nullptr);
	Device::SetReadWriteView(state, UAV_SLOT_TOTAL_ALPHA, nullptr);

	for (unsigned int i = 0; i < *(const unsigned int *)(viewInfo + VIEW_LENS_FLARE_SOURCE_COUNT); ++i)
	{
		const char *material = *(const char **)(manager + LENS_FLARES_QUERY_RENDERING_MATERIAL);
		const char *source = viewInfo + VIEW_LENS_FLARE_SOURCES + i * VIEW_LENS_FLARE_SOURCE_SIZE;
		const GfxMeshData *mesh = (const GfxMeshData *)(manager + LENS_FLARES_QUERY_MESH);
		if (source[0xC])
			DrawMesh(state, viewInfo, &material, mesh, *(const unsigned int *)(source + 4),
				*(const unsigned int *)source);
		if (source[0xD])
			DrawMesh(state, viewInfo, &material, mesh, *(const unsigned int *)(source + 8),
				*(const unsigned int *)source);
	}
}
}
