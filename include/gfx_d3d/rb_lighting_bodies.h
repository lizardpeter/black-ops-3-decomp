// gfx_d3d/rb_lighting_bodies.h (reconstructed): the bodies of what rb_lighting.h names, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include "gfx_d3d/rb_draw3d_bodies.h"
#include "gfx_d3d/rb_lighting.h"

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
}
