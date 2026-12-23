// gfx_d3d/rb_lighting_bodies.h (reconstructed): the bodies of what rb_lighting.h names, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include "gfx_d3d/r_workercmds.h"
#include "gfx_d3d/rb_draw3d_bodies.h"
#include "gfx_d3d/rb_lighting.h"
#include "gfx_d3d/rb_sunshadow.h"

namespace lighting
{
enum
{
	LIGHTS_GLOBALS = 0x08,             // GfxBuffers; names from the PS4 build
	LIGHTS_CULL_CONSTANTS = 0x830,
	LIGHTS_CONSTANTS = 0x860,
	LIGHTS_DEBUG = 0x10E8,             // a pointer; its read-write view at +8
	COUNT_PROBES = 0,                  // ints in what the lights' data points to first
	COUNT_LIGHTS = 1,
	COUNT_TILES_X = 0x374 / 4,
	COUNT_TILES_Y = 0x378 / 4,
	COUNT_DECALS = 0x394 / 4,

	SAMPLER_A7 = 0xA7,
	SAMPLER_A9 = 0xA9,
};

inline const char *Lights(const char *viewInfo)
{
	return draw3d::View<const char *>(viewInfo, draw3d::VI_LIGHTS);
}

inline void *const *DebugView(const char *lights)
{
	return (void *const *)(*(const char *const *)(lights + LIGHTS_DEBUG) + 8);
}

template <typename Device>
inline void SetDeferredConstants(char *state, const char *viewInfo)
{
	const char *lights = Lights(viewInfo);
	R_SetConstantBuffer(state, 2, lights + LIGHTS_GLOBALS);
	Device::SetReadWriteView(state, 2, DebugView(lights));
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x0B, lights + LIGHTS_CULL_CONSTANTS);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x0C, lights + LIGHTS_CONSTANTS);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x0F, lights + 0x890);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x10, lights + 0x8C0);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x26, lights + 0x968);
	for (unsigned int i = 0; i < 3; i++)
		R_SetConstantBuffer(state, 9 + i, lights + 0x8E8 + i * sizeof(GfxBuffer));
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0x17, compute::ShadowBuffer(draw3d::View<const char *>(viewInfo, draw3d::VI_SHADOW_IMAGE_OWNER)));
	R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 0x0E,
		*(const char *const *)(draw3d::View<const char *>(viewInfo, draw3d::VI_SCENE_IMAGE_OWNER) + 0x20) + IMAGE_TEXTURE);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 14, SAMPLER_A9);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 13, SAMPLER_A7);
}

template <typename Device>
inline void CullLights(char *state, const char *viewInfo)
{
	const draw3d::ContextLock lock;
	draw3d::BeginView(state, viewInfo);
	const GfxResolutionParts *scene = compute::PartsOf(state, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
	const float width = (float)scene->width, height = (float)scene->height;
	compute::SetConstant(state, 1, width, height, 1.0f / width, 1.0f / height);
	char *lights = const_cast<char *>(Lights(viewInfo));
	const GfxLightingTextures *textures = &unk_14A4FE020[draw3d::Surface(state)];
	sub_141D5B530(lights, 1);
	RB_SetDeferredLightingConstants(state, viewInfo);
	compute::SetCodeTargetPart(state, 0x32, draw3d::View<unsigned short>(viewInfo, draw3d::VI_TARGET_DD4), RT_DEPTH);
	Device::SetReadWriteView(state, 6, &textures->lightCull.rwTexture.view);
	Device::SetReadWriteView(state, 7, &textures->probeCull.rwTexture.view);
	Device::SetReadWriteView(state, 0, &textures->decalCull.rwTexture.view);
	Device::SetReadWriteView(state, 2, DebugView(lights));
	Device::SetBufferView(state, 0x0B, &((const GfxBuffer *)(lights + LIGHTS_CULL_CONSTANTS))->view);
	Device::BeginOverlap(state);  // the three write textures of their own
	const auto Cull = [&](const ComputeShaderSetEntry *shader, unsigned int what) {
		compute::SetShader<Device>(state, &shader->variants[0]);
		R_SetupComputeShaderArgs(state);
		const unsigned int *counts = *(const unsigned int *const *)lights;
		if (const unsigned int count = counts[what])  // a slice per 32 of them, 16 steps of depth each
			R_DispatchComputeShader(state, counts[COUNT_TILES_X], counts[COUNT_TILES_Y], ((count + 31) & ~31u) * 16 / 32);
	};
	Cull(unk_1486F0AC8, COUNT_LIGHTS);
	Cull(unk_1486F0AD0, COUNT_PROBES);
	Cull(unk_1486F0AD8, COUNT_DECALS);
	Device::EndOverlap(state);
	Device::SetReadWriteView(state, 2, nullptr);
	Device::SetReadWriteView(state, 7, nullptr);
	Device::SetReadWriteView(state, 6, nullptr);
	Device::SetReadWriteView(state, 0, nullptr);
}

// ---- deferred lighting ------------------------------------------------------------------------------------------
enum
{
	// GfxViewInfo; names from the PS4 build
	VI_SUN_SHADOW_SOURCE = 0x304,          // GFX_SUN_*
	VI_VIEW_INDEX = 0x39C,
	VI_3A0 = 0x3A0,                        // a byte: no ambient occlusion
	VI_PERMUTE_TILES = 0x3A1,              // a byte: light each tile with the shader for what is in it
	VI_POSTFX_INFO = 0x400,
	VI_SUN_SHADOW_CACHE = 0x1F10,
	VI_SUN_SHADOW_TARGET = 0x1F18,         // u16
	VI_FX_SHADOW_TARGET = 0x1F1A,          // u16
	VI_SPOT_SHADOW_COUNT = 0x1F24,
	VI_SPOT_SHADOWS = 0x1F28,              // pointers
	VI_RESOLVED_NORMAL_TARGET = 0xB0DDE,   // u16
	VI_TARGET_E2E = 0xB0E2E,               // u16
	VI_TARGETS_E58 = 0xB0E58,              // u16, for every other frame
	VI_FX_SHADOWS_MODE = 0xB2678,
	VI_PROBE_TEXTURES = 0xB2688,           // four textures: the array, x, y and z
	SPOT_SHADOW_SLICE = 0x0A,              // of a spot shadow: a short, -1 for none
	POSTFX_MOTION_VECTORS = 0x1D30,        // of the view's post effects: a byte

	DATA_WORKERS = 0xF6578,                // GfxWorkerData per view
	DATA_PERMUTE_EXTENTS = 0xF9620,        // GfxBuffer *: deferredPermute*Buffer
	DATA_PERMUTE_ACCUMULATE = 0xF9628,
	DATA_PERMUTE_TILING = 0xF9630,
	DATA_PERMUTE_INDIRECT = 0xF9638,
	DATA_FRAME = 0x8A364,                  // which frame this is

	GFX_SUN_NONE = 0,
	GFX_SUN_DYNAMIC_SPLITS = 3,
	SUN_SHADOW_SPLITS = 3,
	SUN_SHADOW_CACHE_CONSTANTS_SIZE = 0x90,

	RT_SPOT_SHADOWS = 7,
	RT_OMNI_SHADOWS = 8,
	RT_UBER_RESOLVE = 0x1F,
	RT_COLOR1 = RT_COLOR0 + 1,
	RT_COLOR2 = RT_COLOR0 + 2,

	STATE_22BC = 0x22BC,
	STATE_CODE_CONSTANT_D4 = 0xD4,
	SAMPLER_2A9 = 0x2A9,
	SAMPLER_2B2 = 0x2B2,
	PERMUTATION_COUNT = 64,
	INDIRECT_ARGUMENTS_SIZE = 12,          // three counts of groups
};

inline const GfxBuffer *DataBuffer(const char *data, unsigned int offset)
{
	return *(const GfxBuffer *const *)(data + offset);
}

inline unsigned int Frame(const char *state)
{
	return *(const unsigned int *)(*(const char *const *)(state + STATE_FRONTEND) + DATA_FRAME);
}

inline bool HasMotionVectors(const char *viewInfo)
{
	return draw3d::View<const char *>(viewInfo, VI_POSTFX_INFO)[POSTFX_MOTION_VECTORS] != 0;
}

template <typename Device>
inline void ClearBufferView(char *state, unsigned int slot)
{
	void *const none = nullptr;
	Device::SetBufferView(state, slot, &none);
}

// Not through the state's note of what is bound, which goes on saying what was there before (B0132)
template <typename Device>
inline void SetSamplerOnly(char *state, unsigned int slot, unsigned short samplerState)
{
	sub_141D4A500(samplerState);
	Device::SetSampler(state, MTL_COMPUTE_SHADER, slot, samplerState);
}

template <typename Device>
inline void SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbuffer)
{
	const auto SetTexture = [&](unsigned int index, const void *texture) { compute::SetCodeSource(state, index, nullptr, texture); };
	SetTexture(7, *(const char *const *)(unk_1486C3960 + 8) + IMAGE_TEXTURE);
	SetTexture(0x18, draw3d::View<const void *>(viewInfo, VI_PROBE_TEXTURES));
	for (unsigned int i = 0; i < 3; i++)
		SetTexture(0x35 + i, draw3d::View<const void *>(viewInfo, VI_PROBE_TEXTURES + 8 + i * 8));
	compute::SetCodeTargetPart(state, 0x2F, gbuffer, RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x30, gbuffer, RT_COLOR2);
	compute::SetCodeTargetPart(state, 0x31, gbuffer, RT_COLOR1);
	compute::SetCodeTargetPart(state, 0x32, gbuffer, RT_DEPTH);
	compute::SetCodeTargetPart(state, 3, draw3d::View<unsigned short>(viewInfo, VI_SUN_SHADOW_TARGET), RT_DEPTH);
	SetTexture(4, *(const char *const *)(draw3d::View<const char *>(viewInfo, draw3d::VI_SCENE_IMAGE_OWNER) + 0x20) + IMAGE_TEXTURE);
	compute::SetCodeTargetPart(state, 5, RT_SPOT_SHADOWS, RT_DEPTH);
	compute::SetCodeTargetPart(state, 6, RT_OMNI_SHADOWS, RT_DEPTH);
	const unsigned short fxShadows = draw3d::View<unsigned short>(viewInfo, VI_FX_SHADOW_TARGET);
	if (*(const unsigned short *)(state + STATE_RENDER_TARGET) != fxShadows)
	{
		if (draw3d::View<int>(viewInfo, VI_FX_SHADOWS_MODE) == 2)
			compute::SetCodeTargetPart(state, 0x57, fxShadows, RT_COLOR0);
		else
			compute::SetCodeSource(state, 0x57, unk_1486C3970, nullptr);
	}
	SetTexture(0x38, unk_1486EFAD8 + IMAGE_TEXTURE);
	SetTexture(0x39, unk_1486EFAE0 + IMAGE_TEXTURE);
	Device::SetReadWriteView(state, 0,
		&compute::PartsOf(state, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET))->rwTextures[RT_COLOR0]);
	SetSamplerOnly<Device>(state, 2, SAMPLER_STATE_DEFAULT);
	SetSamplerOnly<Device>(state, 4, SAMPLER_2B2);
	compute::SetCodeTargetPart(state, 0x55, sub_141D6DD20(state, viewInfo), RT_COLOR0);
	SetTexture(0x56, sub_141D6DDB0(state, viewInfo));
	if (!Dvar_GetBool(unk_1486BF848) || !HasMotionVectors(viewInfo))
		return;
	compute::SetCodeTargetPart(state, 0x63, draw3d::View<unsigned short>(viewInfo, VI_TARGET_E2E), RT_COLOR0);
	const unsigned short now = draw3d::View<unsigned short>(viewInfo, VI_TARGETS_E58 + (Frame(state) & 1) * 2);
	SetTexture(0x64, &compute::PartsOf(state, now)->textures[RT_COLOR0]);
	SetSamplerOnly<Device>(state, 1, SAMPLER_2A9);
}

inline void SetSizeConstant(char *state, float width, float height)
{
	compute::SetConstant(state, 1, width, height, 1.0f / width, 1.0f / height);
}

// The G-buffer's depth is copied, and its normals; when the scene is lit by tiles, a compute shader copies the normals and works out
// the extents of what is in each tile, and smaller pictures for ambient occlusion with them.
template <typename Device>
inline void ResolveGBuffer(char *state, const char *data, const char *viewInfo, unsigned short gbuffer)
{
	using draw3d::View;
	{
		const draw3d::ContextLock lock;
		const unsigned short depthTarget = View<unsigned short>(viewInfo, draw3d::VI_DEPTH_TARGET);
		sub_141D457F0(state, View<unsigned short>(viewInfo, draw3d::VI_TARGET_DD4), RT_DEPTH, depthTarget, RT_DEPTH);
		compute::SetCodeTargetPart(state, 0x10, depthTarget, RT_DEPTH);
	}
	const auto Normal = [&] { return compute::PartsOf(state, View<unsigned short>(viewInfo, VI_RESOLVED_NORMAL_TARGET)); };
	if (!View<char>(viewInfo, VI_PERMUTE_TILES))
	{
		sub_141D457F0(state, gbuffer, RT_COLOR1, View<unsigned short>(viewInfo, VI_RESOLVED_NORMAL_TARGET), RT_COLOR0);
		RB_SetRenderTarget(state, gbuffer);
		return;
	}
	RB_SetRenderTarget(state, 0);
	const GfxLightingTextures *textures = &unk_14A4FE020[draw3d::Surface(state)];
	SetSizeConstant(state, (float)Normal()->width, (float)Normal()->height);
	Device::SetReadWriteView(state, 1, &Normal()->rwTextures[RT_COLOR0]);
	Device::SetReadWriteView(state, 2, &DataBuffer(data, DATA_PERMUTE_EXTENTS)->rwView);
	const unsigned int round = (Frame(state) + 2) % 3;
	const auto SetLevel = [&](unsigned int slot, unsigned int level) {
		Device::SetReadWriteView(state, slot, &textures->uberResolveRW[level][round].view);
	};
	SetLevel(3, 0);
	SetLevel(4, 1);
	SetLevel(5, 2);
	Device::SetReadWriteView(state, 6, &compute::PartsOf(state, RT_UBER_RESOLVE)->rwTextures[RT_COLOR0]);
	Device::SetBufferView(state, 0, &compute::PartsOf(state, gbuffer)->textures[RT_COLOR1]);
	Device::SetBufferView(state, 1, &compute::PartsOf(state, gbuffer)->textures[RT_DEPTH]);
	const unsigned int variant = View<unsigned char>(viewInfo, draw3d::VI_FILTER_VARIANT);
	compute::SetShader<Device>(state, &unk_1486F04A8->variants[variant]);
	R_SetupComputeShaderArgs(state);
	const GfxResolutionParts *normal = Normal();
	const unsigned int width = (unsigned short)(normal->width + 7) & ~7u, height = (unsigned short)(normal->height + 7) & ~7u;
	sub_141DED7F0(state, width, height, 1);

	Device::SetReadWriteView(state, 6, nullptr);
	Device::SetBufferView(state, 2, &compute::PartsOf(state, RT_UBER_RESOLVE)->textures[RT_COLOR0]);
	SetLevel(2, 3);
	SetLevel(3, 4);
	SetLevel(4, 5);
	compute::SetShader<Device>(state, &unk_1486F04B0->variants[variant]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, width / 8, height / 8, 1);
	for (unsigned int slot = 0; slot < 3; slot++)
		ClearBufferView<Device>(state, slot);
	static const unsigned int slots[] = {1, 2, 1, 2, 3, 4, 5};
	for (const unsigned int slot : slots)
		Device::SetReadWriteView(state, slot, nullptr);
	RB_SetRenderTarget(state, gbuffer);
}

// Runs what a worker recorded, once it is done, or draws now
template <typename Draw>
inline void RunRecorded(char *state, char *data, const char *viewInfo, unsigned int which, Draw draw)
{
	GfxWorkerData *workers = (GfxWorkerData *)(data + DATA_WORKERS) + draw3d::View<int>(viewInfo, VI_VIEW_INDEX);
	which = (unsigned char)which;
	if (workers->cmdBufValid[which])
	{
		jqFlush(&workers->cmdBufBatchGroup[which]);
		sub_141D4AA40(nullptr, (const GfxWorkerJob *)&workers->cmdBuf[which], state);
	}
	else
		draw();
}

template <typename Draw>
inline void RunRecordedLocked(char *state, char *data, const char *viewInfo, unsigned int which, Draw draw)
{
	RunRecorded(state, data, viewInfo, which, [&] {
		const draw3d::ContextLock lock;
		sub_141D4A9C0(state);
		draw();
	});
}

inline void DrawShadowMaps(char *state, char *data, const char *view)
{
	char *viewInfo = const_cast<char *>(view);
	RB_SpotShadowMaps_Static(state, data, viewInfo);
	RunRecordedLocked(state, data, viewInfo, CMDBUF_VIEWMODEL_SHADOW, [&] { R_DrawViewmodelShadowMaps(viewInfo, state); });
	if (draw3d::View<int>(viewInfo, VI_SUN_SHADOW_SOURCE) == GFX_SUN_DYNAMIC_SPLITS)
		for (unsigned int i = 0; i < SUN_SHADOW_SPLITS; i++)
			RunRecorded(state, data, viewInfo, CMDBUF_SUN_SHADOW + i, [&] {  // the lock isn't taken again for these
				sub_141D4A9C0(state);
				R_DrawSunShadowMap(viewInfo, i, state);
			});
	for (unsigned int i = 0; i < draw3d::View<unsigned int>(viewInfo, VI_SPOT_SHADOW_COUNT); i++)
		if (*(const short *)(draw3d::View<const char *>(viewInfo, VI_SPOT_SHADOWS + i * 8) + SPOT_SHADOW_SLICE) != -1)
			RunRecordedLocked(state, data, viewInfo, CMDBUF_SPOT_SHADOW + i, [&] { R_DrawSpotShadowMap(viewInfo, i, state); });
	*(int *)(state + STATE_SCISSOR_WANTED) = 0;
	state[STATE_VIEWPORT_CHANGED] = 1;
	if (draw3d::View<int>(viewInfo, VI_SUN_SHADOW_SOURCE) != GFX_SUN_NONE && draw3d::View<int>(viewInfo, VI_FX_SHADOWS_MODE) &&
		!draw3d::View<char>(viewInfo, draw3d::VI_TO_IMAGE))
		for (unsigned int i = 0; i < SUN_SHADOW_SPLITS; i++)
			RunRecordedLocked(state, data, viewInfo, CMDBUF_FX_SHADOW + i, [&] { R_DrawFxShadowMap(viewInfo, i, state); });
}

// The state as for the world: the whole range of depth, and not the gun's (141DF18A0, which the exe has inline here)
inline void SetWorldMode(char *state)
{
	*(int *)(state + STATE_22BC) = 1;
	if (*(const int *)(state + SOURCE_VIEW_MODEL_MODE) != 2)
	{
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 2);
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 4);
		*(int *)(state + SOURCE_VIEW_MODEL_MODE) = 2;
	}
	sub_141D4A810(state, 2);
	compute::SetConstant(state, STATE_CODE_CONSTANT_D4, 0.0f, 0.0f, 0.0f, 0.0f);
	*(int *)(state + SOURCE_CAMERA_MODE) = 0;
}

// Into the view's rectangle of the scene's target, and then nothing to draw into, with the lights' constants
inline void BeginLighting(char *state, const char *viewInfo)
{
	for (unsigned int matrix = 0; matrix < 3; matrix++)
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + matrix * 2);
	RB_SetRenderTarget(state, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
	draw3d::BeginView(state, viewInfo);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
}

// Sorts the tiles by which shader they need: how many of each there are, and where in one list of tiles each kind's start. The last
// pass writes the counts for the GPU to start the lighting with.
template <typename Device>
inline void ClassifyTiles(char *state, const char *data, const char *viewInfo, unsigned short gbuffer, unsigned int variant,
	const GfxLightingTextures *textures)
{
	Device::SetReadWriteView(state, 6, &DataBuffer(data, DATA_PERMUTE_ACCUMULATE)->rwView);
	compute::SetShader<Device>(state, &unk_1486F0468->variants[variant]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, 1, 1, 1);

	Device::SetReadWriteView(state, 5, &DataBuffer(data, DATA_PERMUTE_TILING)->rwView);
	Device::SetBufferView(state, 0x18, &DataBuffer(data, DATA_PERMUTE_EXTENTS)->view);
	Device::SetReadWriteView(state, 7, &textures->tileClassBuffer.rwView);
	const bool sun = draw3d::View<int>(viewInfo, VI_SUN_SHADOW_SOURCE) != GFX_SUN_NONE;
	compute::SetShader<Device>(state, &(sun ? unk_1486F0478 : unk_1486F0488)->variants[variant]);
	R_SetupComputeShaderArgs(state);
	const GfxResolutionParts *parts = compute::PartsOf(state, gbuffer);
	sub_141DED7F0(state, (unsigned short)(parts->width + 7) >> 3, (unsigned short)(parts->height + 7) >> 3, 1);
	Device::SetReadWriteView(state, 6, nullptr);
	Device::SetReadWriteView(state, 5, nullptr);
	Device::SetReadWriteView(state, 7, nullptr);

	Device::SetBufferView(state, 0x19, &DataBuffer(data, DATA_PERMUTE_ACCUMULATE)->view);
	Device::SetReadWriteView(state, 5, &DataBuffer(data, DATA_PERMUTE_INDIRECT)->rwView);
	compute::SetShader<Device>(state, &unk_1486F0490->variants[variant]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, 1, 1, 1);
	Device::SetReadWriteView(state, 5, nullptr);
	ClearBufferView<Device>(state, 0x18);
	Device::SetReadWriteView(state, 5, nullptr);
	Device::SetReadWriteView(state, 0, nullptr);
	sub_141DEE0A0(state, gbuffer, RT_DEPTH);
}

template <typename Device>
inline void DeferredLighting(char *state, char *data, const char *viewInfo)
{
	using draw3d::View;
	const draw3d::ContextLock lock;
	const unsigned short gbuffer = View<unsigned short>(viewInfo, draw3d::VI_TARGET_DD4);
	const auto Draw = [&](int list) { RB_DrawCommandBuffer(state, data, viewInfo, (unsigned char)list, nullptr, R_DrawGBuffer, nullptr, list); };
	Draw(0);
	Draw(2);
	RB_DrawDepthPrepassCommandBuffer(state, viewInfo, 3);
	Draw(3);
	sub_141D4A9C0(state);
	if (void *view = unk_15465FD88)
	{
		const unsigned int zeros[4] = {};
		Device::ClearReadWriteView(view, zeros);
	}
	if (View<int>(viewInfo, VI_SUN_SHADOW_SOURCE) == GFX_SUN_DYNAMIC_SPLITS)
	{
		GfxShadowCache *cache = View<GfxShadowCache *>(viewInfo, VI_SUN_SHADOW_CACHE);
		sub_141D7EC90(&cache->constants, cache->unknown00, SUN_SHADOW_CACHE_CONSTANTS_SIZE);
		R_SetConstantBuffer(state, 4, &cache->constants);
		for (int i = 0; i < SUN_SHADOW_SPLITS; i++)
			RB_SunShadowCacheUpdate(state, data, nullptr, viewInfo, i);
	}
	sub_141D5BF40(state, data, viewInfo, gbuffer);
	DrawShadowMaps(state, data, viewInfo);
	Draw(1);
	Draw(4);
	Draw(5);
	sub_141D4A9C0(state);
	sub_141D5C6B0(state, data, viewInfo);
	SetWorldMode(state);
	draw3d::BeginView(state, viewInfo);
	draw3d::SetViewRect(state, viewInfo);
	*(int *)(state + STATE_SCISSOR_WANTED) = 0;
	sub_141DEE880(state);
	const int occlusion = Dvar_GetInt(unk_1486BF5A0);
	if (!View<char>(viewInfo, VI_3A0) && !View<char>(viewInfo, draw3d::VI_TO_IMAGE) && occlusion >= 2 && occlusion <= 5)
	{
		RB_SSAO(state, data, viewInfo);
	}
	else
	{
		RB_SetRenderTarget(state, sub_141D6DD20(state, viewInfo));
		const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
		draw3d::Clear(state, CLEAR_COLOR, white);
	}

	const draw3d::ContextLock lightingLock;
	const unsigned int variant = View<unsigned char>(viewInfo, draw3d::VI_FILTER_VARIANT);
	char *lights = View<char *>(viewInfo, draw3d::VI_LIGHTS);
	const GfxLightingTextures *textures = &unk_14A4FE020[draw3d::Surface(state)];
	const bool showBlends = Dvar_GetBool(r_debugShowProbeBlends);
	const bool byTile = View<char>(viewInfo, VI_PERMUTE_TILES) && !showBlends;
	sub_141D5B530(lights, 1);
	const GfxResolutionParts *size = compute::PartsOf(state, View<unsigned short>(viewInfo, draw3d::VI_TARGET_DD4));
	const float width = (float)size->width, height = (float)size->height;
	if (byTile)
	{
		BeginLighting(state, viewInfo);
		R_SetConstantBuffer(state, 2, lights + LIGHTS_GLOBALS);
		RB_SetRenderTarget(state, 0);
		RB_SetTexturesForDeferred(state, viewInfo, gbuffer);
		RB_SetDeferredLightingConstants(state, viewInfo);
		SetSizeConstant(state, width, height);
		ClassifyTiles<Device>(state, data, viewInfo, gbuffer, variant, textures);
	}

	BeginLighting(state, viewInfo);
	const GfxResolutionParts *scene = compute::PartsOf(state, View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
	R_SetConstantBuffer(state, 2, lights + LIGHTS_GLOBALS);
	RB_SetRenderTarget(state, 0);
	SetSizeConstant(state, width, height);
	const bool more = Dvar_GetBool(unk_1486BF850);
	const bool moving = Dvar_GetBool(unk_1486BF848) && HasMotionVectors(viewInfo);
	// What the scene is cleared to, for next time: the lights' data is with the GPU already (B0131)
	float clearColor[4];
	R_GetClearColor(clearColor);
	memcpy(*(char **)lights + 0x10, clearColor, sizeof(clearColor));
	RB_SetTexturesForDeferred(state, viewInfo, gbuffer);
	RB_SetDeferredLightingConstants(state, viewInfo);
	if (byTile)
	{
		Device::SetBufferView(state, 0x19, &DataBuffer(data, DATA_PERMUTE_TILING)->view);
		Device::SetBufferView(state, 0x18, &DataBuffer(data, DATA_PERMUTE_EXTENTS)->view);
		Device::SetBufferView(state, 0x1A, &textures->tileClassBuffer.view);
		Device::SetReadWriteView(state, 0, &scene->rwTextures[RT_COLOR0]);
		Device::BeginOverlap(state);  // no tile is in two of the lists
		for (unsigned int i = 0; i < PERMUTATION_COUNT; i++)
		{
			compute::SetShader<Device>(state, &unk_1486F04C8[moving ? 2 : more ? 1 : 0][i]->variants[variant]);
			R_SetupComputeShaderArgs(state);
			const GfxBuffer *arguments = DataBuffer(data, DATA_PERMUTE_INDIRECT);
			R_FlushConstantBuffers(state);
			Device::DispatchIndirect(state, arguments->buffer, i * INDIRECT_ARGUMENTS_SIZE);
		}
		Device::EndOverlap(state);
		ClearBufferView<Device>(state, 0x19);
		ClearBufferView<Device>(state, 0x18);
		ClearBufferView<Device>(state, 0x1A);
	}
	else
	{
		const GfxResolutionParts *parts = compute::PartsOf(state, gbuffer);
		const unsigned int pixelsWide = parts->width, pixelsHigh = parts->height;
		const ComputeShaderSetEntry *shader = showBlends ? unk_1486F0C50 : moving ? unk_1486F0460 : more ? unk_1486F0458 : unk_1486F0448;
		compute::SetShader<Device>(state, &shader->variants[variant]);
		Device::SetReadWriteView(state, 0, &scene->rwTextures[RT_COLOR0]);
		R_SetupComputeShaderArgs(state);
		sub_141DED7F0(state, pixelsWide, pixelsHigh, 1);
	}
	Device::SetReadWriteView(state, 0, nullptr);
	sub_141DEE0A0(state, gbuffer, RT_COLOR0);
	sub_141DEE0A0(state, gbuffer, RT_COLOR2);
	sub_141DEE0A0(state, gbuffer, RT_COLOR1);
	sub_141DEE0A0(state, gbuffer, RT_DEPTH);
	Device::SetReadWriteView(state, 0, nullptr);
	RB_SetRenderTarget(state, View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
}
}
