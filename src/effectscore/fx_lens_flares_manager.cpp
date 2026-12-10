// Lens flares: the visibility queries drawn each frame. Source path, class and function names from the PS4 builds
// (effectscore/fx_lens_flares_manager.cpp). Only the two functions on the Direct3D boundary are rebuilt so far.

#include "effectscore/fx_lens_flares_manager.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_state.h"
#include "universal/dvar.h"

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

static char *CodeImageTarget(char *state, int index)
{
	return state + STATE_CODE_IMAGE_TARGETS + index * CODE_IMAGE_TARGET_SIZE;
}

// Points a code texture at one of the view's render targets instead of an image.
static void SetCodeImageTarget(char *state, int index, unsigned short renderTarget, unsigned char part)
{
	char *target = CodeImageTarget(state, index);
	*(unsigned short *)(target + 2) = renderTarget;
	*(unsigned char *)target = 1;
	*(unsigned char *)(target + 4) = part;
	*(int *)(target + 8) = -1;
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
}

static float *CodeConstant(char *state, int index)
{
	return (float *)(state + STATE_CODE_CONSTANTS + index * 16);
}

static void CodeConstantWritten(char *state, int index)
{
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + index * 2);
}

// 141582210  effectscore/fx_lens_flares_manager.cpp
// Draws one lens flare's visibility query: the query mesh with the material's unlit technique, counting into the
// two query buffers (pixel-shader UAV slots 6 and 7) while reading the volumetric-lights alpha and the scene depth
// before transparencies. Code constant 0x43 holds the source index, and 0 or 1 by a dvar the PS4 build does not
// have. Index count from the mesh, one instance, starting at the caller's instance id. Nothing is drawn when the
// material has no unlit technique, and then the code textures and UAVs are left as set (B0070).
void DrawMesh(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh,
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
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetIndexBuffer, ib, DXGI_FORMAT_R16_UINT, 0);
	}
	sub_141D45060(state, mesh->vb.buffer, 0, (int)mesh->vertSize);
	const unsigned int indexCount = mesh->indexCount;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141DF1D00(state);
	ComCall<void>(device, CTX_DrawIndexedInstanced, indexCount, 1u, 0u, 0, instanceId);

	*(void **)(state + STATE_CODE_IMAGES + CODE_TEXTURE_A * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + CODE_TEXTURE_A * 8) = nullptr;
	*(unsigned char *)CodeImageTarget(state, CODE_TEXTURE_A) = 0;
	*(int *)(CodeImageTarget(state, CODE_TEXTURE_A) + 8) = -1;
	R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
}

// 1415824A0  effectscore/fx_lens_flares_manager.cpp
// Clears the two query buffers with a 1x1x1 compute pass, then draws the visibility query of each lens flare
// instance the view asks for. The PS4 build's function also takes the local client.
void FxLensFlaresManager::KickOffVisibilityQueries(const char *viewInfo, char *state)
{
	char *manager = (char *)this;
	*(void **)(manager + LENS_FLARES_QUERY_RENDERING_MATERIAL) = *(void **)(manager + LENS_FLARES_QUERY_MATERIAL);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CSSetUnorderedAccessViews, UAV_SLOT_TOTAL_ALPHA, 1u,
		(void **)(g_totalAlphaBuffer + 8), nullptr);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CSSetUnorderedAccessViews, UAV_SLOT_PIXEL_COUNT, 1u,
		(void **)(g_pixelCountBuffer + 8), nullptr);

	void **shader = (void **)(unk_1486EFEF0 + 0x10);
	if (*(void ***)(state + STATE_COMPUTE_SHADER) != shader)
	{
		*(void ***)(state + STATE_COMPUTE_SHADER) = shader;
		*(unsigned char *)(state + STATE_SHADER_CHANGED + MTL_COMPUTE_SHADER) = 1;
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CSSetShader, shader ? *shader : nullptr, nullptr, 0u);
	}

	float *constant = CodeConstant(state, CODE_CONSTANT_LENS_FLARE);
	constant[0] = *(const float *)(viewInfo + VIEW_LENS_FLARE_CONSTANT);
	constant[1] = 0.0f;
	constant[3] = 0.0f;
	constant[2] = 0.0f;
	CodeConstantWritten(state, CODE_CONSTANT_LENS_FLARE);
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, 1, 1, 1);

	void *none = nullptr;
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CSSetUnorderedAccessViews, UAV_SLOT_PIXEL_COUNT, 1u, &none,
		nullptr);
	none = nullptr;
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CSSetUnorderedAccessViews, UAV_SLOT_TOTAL_ALPHA, 1u, &none,
		nullptr);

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
