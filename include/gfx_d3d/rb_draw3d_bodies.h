// gfx_d3d/rb_draw3d_bodies.h (reconstructed): the bodies of what rb_draw3d.h names, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include <string.h>

#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_compute.h"
#include "gfx_d3d/rb_draw3d.h"
#include "gfx_d3d/rb_lighting.h"
#include "gfx_d3d/rb_postfx.h"

extern const float unk_142EE41C0[4];          // clear colours: nothing
extern const float unk_142EE41F0[4];
extern const dvar_t *unk_1486BF5A8;
extern const dvar_t *unk_1486BF850;
extern const dvar_t *unk_1486BF7B0;           // the light culling for volumetric fog; and, 1486BF7A8, volumetric lights
extern const dvar_t *unk_1486BF790;           // 1: they are left out; 0: with their shadows
extern const dvar_t *unk_1486BF7D8;
extern const dvar_t *unk_1486BF780;
extern const dvar_t *unk_1486BF758;           // floats for the filter
extern const dvar_t *unk_1486BF768;
extern const dvar_t *unk_1486BF7C8;
extern const char *unk_1486EFDC0;             // materials
extern const char *unk_1486EFE70;
extern const char *unk_1486F0BA0;
extern const char *unk_1486F0BA8;
extern const char *unk_1486F0BB0;
extern const char *unk_1486F0B98;
extern const char *unk_1486F0BB8;
extern const ComputeShaderSetEntry *unk_1486F0BD8;  // compute shaders
extern const ComputeShaderSetEntry *unk_1486F0BE0;
extern const ComputeShaderSetEntry *unk_1486F0BE8;
extern const ComputeShaderSetEntry *unk_1486F0BF0;
extern const ComputeShaderSetEntry *unk_1486F0C00;
extern const ComputeShaderSetEntry *unk_1486F0C08;
extern const ComputeShaderSetEntry *unk_1486F0C10;
extern void *unk_1486EFA90;                   // images: in place of targets the view hasn't got

namespace draw3d
{
enum
{
	// GfxViewInfo
	VIEWINFO_SIZE = 0xD5F60,
	VI_TIME_RECT = 0x2C0,                  // 20 bytes, for the state's 0x22C4
	VI_NOT_JITTERED = 0x28C,               // a byte, the other way round
	VI_RECT = 0x290,
	VI_FILTER_VARIANT = 0x2D4,             // a byte
	VI_SHADOW_IMAGE_OWNER = 0x350,
	VI_SCENE_IMAGE_OWNER = 0x358,
	VI_ID = 0x398,
	VI_KEEP_RECT = 0x3A4,                  // 0: the rectangle is put back after the scene
	VI_LIGHTS = 0x3B0,
	VI_2D_COMMANDS = 0x1418,
	VI_DRAW_LISTS = 0x1428,                // 0x28 bytes each, the count at +0x10
	VI_INPUT = 0x1430,
	VI_SCENE_TARGET = 0xB0DAC,             // render targets: u16
	VI_DEPTH_TARGET = 0xB0DB0,
	VI_DEPTH_AFTER_OIT_TARGET = 0xB0DB2,
	VI_OIT_TARGET = 0xB0DBA,
	VI_TARGET_DD4 = 0xB0DD4,
	VI_SCENE_COPY_TARGET = 0xB0DDC,
	VI_OIT_DEPTH_TARGET = 0xB0DFC,
	VI_SCENE_COPY2_TARGET = 0xB0E66,
	VI_2D_PARTS = 0xB0E70,
	VI_TO_IMAGE = 0xB24C8,                 // a byte: the view is drawn into an image, not the screen
	VI_IMAGE_CONSTANT = 0xB24D4,
	VI_IMAGE = 0xB24D8,                    // GfxImage *: that one, and another it is then copied to by a function
	VI_IMAGE_COPY = 0xB24E0,
	VI_IMAGE_DONE = 0xB24E8,
	VI_COPY_TWICE = 0xB2624,               // bytes: copies of the scene to make, and when
	VI_COPY_COLOR = 0xB262C,
	VI_COPY_DEPTH = 0xB262D,
	VI_TRANSPARENT_FIRST = 0xB262E,
	VI_FOG_FLAGS = 0xB2634,
	VI_FOG_DISTANCE = 0xB2664,
	VI_HAS_OIT = 0xB2674,                  // a byte: order-independent transparency
	VI_VOLUMETRIC_LIGHTS = 0xB26F8,        // GfxVolumetricLights *

	// the frontend's data
	DATA_OBJECT_BUFFER_COUNT = 0x96374,
	DATA_OBJECTS = 0x96378,
	DATA_VIEW_COUNT = 0xF656C,
	DATA_VIEWS = 0xF6570,
	DATA_IMAGE_COMMANDS = 0xF9360,         // 2D that goes to images: the commands, the images and how many
	DATA_IMAGE_TARGETS = 0xF93E0,
	DATA_IMAGE_COUNT = 0xF9460,
	DATA_COUNTERS = 0xF965C,
	DATA_COUNTERS_SIZE = 0xE8,

	STATE_VIEW_TIME = 0x22C4,
	STATE_VIEW_22D4 = 0x22D4,
	STATE_VIEW_22F8 = 0x22F8,

	RT_VOLUMETRIC_DEPTH = 0x25,            // a smaller depth buffer to light in, and the same with what OIT drew
	RT_VOLUMETRIC_DEPTH_AFTER_OIT = 0x26,
	RT_27 = 0x27,
	RT_VOLUMETRIC = 0x28,
	RT_VOLUMETRIC_FILTERED = 0x29,

	LIGHTS_VOLUMETRIC_SPOT = 1,            // GfxVolumetricLights::kinds
	LIGHTS_VOLUMETRIC_CULLED = 2,
	LIGHTS_VOLUMETRIC_FOG = 4,
	LIGHTS_VOLUMETRIC_16 = 16,

	SAMPLER_A1 = 0xA1,
	SAMPLER_A2 = 0xA2,
};

// Names descriptive
struct GfxVolumetricLights
{
	const void *data;
	GfxBuffer buffer;                      // +0x08
	int count;                             // +0x30
	unsigned int kinds;                    // +0x34 LIGHTS_VOLUMETRIC_*
};
static_assert(offsetof(GfxVolumetricLights, count) == 0x30, "GfxVolumetricLights");

template <typename T>
inline T View(const char *viewInfo, unsigned int offset)
{
	return *(const T *)(viewInfo + offset);
}

inline const GfxVolumetricLights *VolumetricLights(const char *viewInfo)
{
	return View<const GfxVolumetricLights *>(viewInfo, VI_VOLUMETRIC_LIGHTS);
}

struct ContextLock
{
	ScopedCriticalSection lock;
	ContextLock() { ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL); }
	~ContextLock() { ScopedCriticalSection_Destruct(&lock); }
};

inline unsigned int Surface(const char *state)
{
	return *(const unsigned int *)(state + STATE_TARGET_SURFACE);
}

inline void Clear(char *state, unsigned char which, const float *color)
{
	R_ClearScreenInternal(state, which, color, 0.0f, 0, nullptr);
}

// ---- volumetric lights ------------------------------------------------------------------------------------------
// 141D4C3F0 and 141D4C090 make a smaller copy of the depth buffer
inline void SetDepthCopyConstants(char *state, unsigned short depthTarget)
{
	const GfxResolutionParts *to = compute::PartsOf(state, RT_VOLUMETRIC_DEPTH), *from = compute::PartsOf(state, depthTarget);
	compute::SetConstant(state, 0x43, 1.0f / (float)from->width, 1.0f / (float)from->height, (float)to->width, (float)to->height);
}

template <typename Device>
inline void RenderVolumetricLights(char *state, const char *viewInfo, unsigned char mode)
{
	const unsigned short sceneTarget = View<unsigned short>(viewInfo, VI_SCENE_TARGET);
	const unsigned short depthTarget = View<unsigned short>(viewInfo, VI_DEPTH_TARGET);
	const bool hasOIT = View<char>(viewInfo, VI_HAS_OIT) != 0;
	const GfxLightingTextures *textures = &unk_14A4FE020[Surface(state)];
	Device::SetReadWriteView(state, 0, nullptr);
	const GfxImage *volume = &unk_14FEB3190[Surface(state)].image;
	const unsigned int kinds = VolumetricLights(viewInfo)->kinds;
	compute::Forget(state);
	RB_SetRenderTarget(state, RT_VOLUMETRIC);
	RB_Set2D(state);
	Clear(state, CLEAR_COLOR, unk_142EE41C0);
	RB_SetForwardLightingConstants(state, viewInfo);
	*(const void **)(state + STATE_CODE_BUFFERS + 12 * 8) = &VolumetricLights(viewInfo)->buffer;
	compute::SetCodeTargetPart(state, 0x10, depthTarget, RT_DEPTH);
	compute::SetCodeTargetPart(state, 0x0E, RT_VOLUMETRIC_DEPTH, RT_COLOR0);
	compute::SetCodeSource(state, 0x52, nullptr, &textures->volumetricProbeCull.texture);
	compute::SetCodeSource(state, 0x1A, nullptr, &textures->volumetricSpotLightCull.texture);
	compute::SetCodeSource(state, 0x1B, nullptr, &textures->volumetricOmniLightCull.texture);
	compute::SetCodeTargetPart(state, 0x1C, hasOIT ? RT_VOLUMETRIC_DEPTH_AFTER_OIT : RT_VOLUMETRIC_DEPTH, RT_COLOR0);
	if (hasOIT)
	{
		compute::SetCodeTargetPart(state, 0x1D, 0x2A, RT_COLOR0);
		compute::SetCodeTargetPart(state, 0x1E, 0x2B, RT_COLOR0);
	}
	else
	{
		compute::SetCodeSource(state, 0x1D, unk_1486EFA90, nullptr);
		compute::SetCodeSource(state, 0x1E, unk_1486EFA88, nullptr);
	}
	compute::SetCodeTargetPart(state, 0x1F, RT_27, RT_COLOR0);
	if (hasOIT)
		compute::SetCodeTargetPart(state, 0x20, View<unsigned short>(viewInfo, VI_OIT_DEPTH_TARGET), RT_COLOR0);
	else
		compute::SetCodeSource(state, 0x20, unk_1486EFA88, nullptr);
	compute::SetCodeSource(state, 0x0B, volume, nullptr);
	RB_VolumetricLightSetConstants(state, nullptr, viewInfo, sceneTarget, RT_VOLUMETRIC);
	if (!mode)
	{
		sub_141D50930(state, unk_1486F0BA0, RT_VOLUMETRIC, 0.0f, 0.0f, 1.0f, 1.0f);
	}
	else
	{
		if (kinds & (LIGHTS_VOLUMETRIC_SPOT | LIGHTS_VOLUMETRIC_FOG | LIGHTS_VOLUMETRIC_16))
			sub_141D50930(state, Dvar_GetBool(unk_1486BF7D8) ? unk_1486F0BB0 : unk_1486F0BA8, RT_VOLUMETRIC, 0.0f, 0.0f, 1.0f, 1.0f);
		if (kinds & LIGHTS_VOLUMETRIC_CULLED)
			sub_141D50930(state, Dvar_GetBool(unk_1486BF780) ? unk_1486F0BB8 : unk_1486F0B98, RT_VOLUMETRIC, 0.0f, 0.0f, 1.0f, 1.0f);
	}
	if (backend::TessIndexCount())
		RB_EndTessSurface(state);
	RB_SetRenderTarget(state, 0);
}

inline bool HasVolumetricLights(const char *viewInfo)
{
	return Dvar_GetBool(unk_1486BF7A8) && VolumetricLights(viewInfo) && VolumetricLights(viewInfo)->count;
}

template <typename Device>
inline void DownsampleDepthAfterOIT(char *state, char *data, const char *viewInfo)
{
	if (!Dvar_GetBool(unk_1486BF7A8) || View<char>(viewInfo, VI_TO_IMAGE) || !VolumetricLights(viewInfo) || !VolumetricLights(viewInfo)->count)
		return;
	const ContextLock lock;
	sub_141DF1770(state, data, View<void *>(viewInfo, VI_INPUT));
	RB_SetRenderTarget(state, 0);
	const bool hasOIT = View<char>(viewInfo, VI_HAS_OIT) != 0;
	const unsigned short depthTarget = View<unsigned short>(viewInfo, hasOIT ? VI_DEPTH_AFTER_OIT_TARGET : VI_DEPTH_TARGET);
	compute::Forget(state);
	compute::SetCodeTargetPart(state, 0x10, depthTarget, hasOIT ? RT_COLOR0 : RT_DEPTH);
	compute::SetShader<Device>(state, &unk_1486F0BE8->variants[0]);
	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, RT_VOLUMETRIC_DEPTH_AFTER_OIT)->rwTextures[RT_COLOR0]);
	SetDepthCopyConstants(state, depthTarget);
	compute::SetConstant(state, 0x3A, 4.0f, 0.0f, 0.0f, 0.0f);
	sub_141D4A500(SAMPLER_A1);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_A1);
	R_SetupComputeShaderArgs(state);
	const GfxResolutionParts *to = compute::PartsOf(state, RT_VOLUMETRIC_DEPTH_AFTER_OIT);
	sub_141DED7F0(state, to->width, to->height, 1);
	Device::SetReadWriteView(state, 0, nullptr);
}

template <typename Device>
inline void PrepareVolumetricLighting(char *state, char *data, const char *viewInfo)
{
	const bool wanted = (Dvar_GetBool(unk_1486BF7B0) && !(View<unsigned int>(viewInfo, VI_FOG_FLAGS) & 0x30000) &&
		View<float>(viewInfo, VI_FOG_DISTANCE) > 0.0f) || HasVolumetricLights(viewInfo);
	if (View<char>(viewInfo, VI_TO_IMAGE) || !wanted)
		return;
	const ContextLock lock;
	sub_141DF1770(state, data, View<void *>(viewInfo, VI_INPUT));
	const unsigned short depthTarget = View<unsigned short>(viewInfo, VI_DEPTH_TARGET);
	compute::Forget(state);
	SetDepthCopyConstants(state, depthTarget);
	compute::SetCodeTargetPart(state, 0x10, depthTarget, RT_DEPTH);
	compute::SetShader<Device>(state, &unk_1486F0BF0->variants[0]);
	const GfxResolutionParts *small = compute::PartsOf(state, RT_VOLUMETRIC_DEPTH);
	Device::SetReadWriteView(state, 0, &small->rwTextures[RT_COLOR0]);
	Device::SetReadWriteView(state, 1, &compute::PartsOf(state, RT_27)->rwTextures[RT_COLOR0]);
	compute::SetConstant(state, 0x3A, 4.0f, 0.0f, 0.0f, 0.0f);
	sub_141D4A500(SAMPLER_A1);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_A1);
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, small->width, small->height, 1);
	Device::SetReadWriteView(state, 0, nullptr);
	Device::SetReadWriteView(state, 1, nullptr);
	if (!HasVolumetricLights(viewInfo) || !View<char>(viewInfo, VI_HAS_OIT))
		return;

	// which lights reach which part of the view, in depth; then the light in each part of it
	Device::SetReadWriteView(state, 0, nullptr);
	const unsigned int surface = Surface(state);
	const GfxLightingTextures *textures = &unk_14A4FE020[surface];
	const GfxImageAndView *volume = &unk_14FEB3190[surface];
	const unsigned int kinds = VolumetricLights(viewInfo)->kinds;
	const char *lights = View<const char *>(viewInfo, VI_LIGHTS);
	const auto Dispatch = [&](unsigned int slices) {
		R_SetupComputeShaderArgs(state);
		const char *tiles = *(const char *const *)lights;
		R_DispatchComputeShader(state, *(const unsigned int *)(tiles + 0x374), *(const unsigned int *)(tiles + 0x378), slices);
	};
	if (kinds & LIGHTS_VOLUMETRIC_CULLED)
	{
		compute::SetShader<Device>(state, &unk_1486F0C08->variants[0]);
		compute::SetCodeSource(state, 0x51, nullptr, &textures->lightCull.image.texture);
		R_SetBuffer(state, MTL_COMPUTE_SHADER, 0, lights + 0x1148);
		R_SetBuffer(state, MTL_COMPUTE_SHADER, 1, lights + 0x1178);
		Device::SetReadWriteView(state, 0, &textures->volumetricSpotLightCullRW.view);
		Device::SetReadWriteView(state, 1, &textures->volumetricOmniLightCullRW.view);
		Dispatch(16);
		Device::SetReadWriteView(state, 0, nullptr);  // and the second stays (B0126)
	}
	if (!(kinds & LIGHTS_VOLUMETRIC_FOG))
		return;
	compute::SetShader<Device>(state, &unk_1486F0C10->variants[0]);
	compute::SetCodeSource(state, 0x52, nullptr, &textures->probeCull.image.texture);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 0, lights + 0x1118);
	Device::SetReadWriteView(state, 0, &textures->volumetricProbeCullRW.view);
	Dispatch(256);
	Device::SetReadWriteView(state, 0, nullptr);

	compute::Forget(state);
	RB_SetRenderTarget(state, RT_VOLUMETRIC);
	RB_Set2D(state);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
	compute::SetShader<Device>(state, &unk_1486F0C00->variants[0]);
	RB_SetForwardLightingConstants(state, viewInfo);
	RB_VolumetricLightSetConstants(state, nullptr, viewInfo, View<unsigned short>(viewInfo, VI_SCENE_TARGET), RT_VOLUMETRIC);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 12, lights + 0x860);
	compute::SetCodeSource(state, 0x52, nullptr, &textures->volumetricProbeCull.texture);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 15, lights + 0x890);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 16, lights + 0x8C0);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 11, lights + 0x830);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 23, compute::ShadowBuffer(View<const char *>(viewInfo, VI_SHADOW_IMAGE_OWNER)));
	R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 14, *(const char *const *)(View<const char *>(viewInfo, VI_SCENE_IMAGE_OWNER) + 0x20) + IMAGE_TEXTURE);
	for (unsigned int i = 0; i < 3; i++)
		R_SetConstantBuffer(state, 9 + i, lights + 0x8E8 + i * sizeof(GfxBuffer));
	compute::SetCodeTargetPart(state, 0x0E, RT_VOLUMETRIC_DEPTH, RT_COLOR0);
	Device::SetReadWriteView(state, 0, &volume->rwTexture.view);
	sub_141D4A500(SAMPLER_A2);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 4, SAMPLER_A2);
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, volume->image.width, volume->image.height, volume->image.depth >> 3);
	Device::SetReadWriteView(state, 0, nullptr);
}

template <typename Device>
inline void ApplyVolumetricLights(char *state, char *data, const char *viewInfo)
{
	if (!Dvar_GetBool(unk_1486BF7A8) || View<char>(viewInfo, VI_TO_IMAGE) || !VolumetricLights(viewInfo) || !View<char>(viewInfo, VI_HAS_OIT) ||
		!VolumetricLights(viewInfo)->count)
		return;
	const ContextLock lock;
	sub_141DF1770(state, data, View<void *>(viewInfo, VI_INPUT));
	const unsigned short depth = View<char>(viewInfo, VI_HAS_OIT) ? RT_VOLUMETRIC_DEPTH_AFTER_OIT : RT_VOLUMETRIC_DEPTH;
	Device::SetReadWriteView(state, 0, nullptr);
	const unsigned int kinds = VolumetricLights(viewInfo)->kinds;
	if (Dvar_GetInt(unk_1486BF790) != 1 && View<char>(viewInfo, VI_HAS_OIT))
		RB_RenderDownsampledDepthForVolumetricsAfterOIT(state, data, viewInfo);
	if (Dvar_GetInt(unk_1486BF790) == 1)
		return;
	RB_RenderVolumetricLights(state, data, viewInfo, Dvar_GetInt(unk_1486BF790) == 0);
	if (!(kinds & (LIGHTS_VOLUMETRIC_SPOT | LIGHTS_VOLUMETRIC_CULLED | LIGHTS_VOLUMETRIC_FOG)))
		return;

	// blurred one way and then the other
	const GfxResolutionParts *light = compute::PartsOf(state, RT_VOLUMETRIC);
	const unsigned short width = light->width, height = light->height;
	compute::Forget(state);
	compute::SetCodeTargetPart(state, 0x0B, RT_VOLUMETRIC, RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x0E, RT_VOLUMETRIC_DEPTH, RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x1A, depth, RT_COLOR0);
	const float z = Dvar_GetFloat(unk_1486BF758), y = Dvar_GetFloat(unk_1486BF768), x = Dvar_GetFloat(unk_1486BF7C8);
	compute::SetConstant(state, 0x3D, x, y, z, 0.0f);
	const unsigned int variant = View<unsigned char>(viewInfo, VI_FILTER_VARIANT);
	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, RT_VOLUMETRIC_FILTERED)->rwTextures[RT_COLOR0]);
	compute::SetShader<Device>(state, &unk_1486F0BD8->variants[variant]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, width, height, 1);
	sub_141DEE0A0(state, RT_VOLUMETRIC, RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x0B, RT_VOLUMETRIC_FILTERED, RT_COLOR0);
	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, RT_VOLUMETRIC)->rwTextures[RT_COLOR0]);
	compute::SetShader<Device>(state, &unk_1486F0BE0->variants[variant]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, width, height, 1);
	Device::SetReadWriteView(state, 0, nullptr);
}

// ---- a scene ----------------------------------------------------------------------------------------------------
inline void BeginView(char *state, const char *viewInfo)
{
	memcpy(state + STATE_VIEW_TIME, viewInfo + VI_TIME_RECT, 16);
	*(int *)(state + STATE_VIEW_22D4) = View<int>(viewInfo, VI_TIME_RECT + 16);
	*(const char **)(state + SOURCE_VIEW_INFO) = viewInfo;
	*(int *)(state + STATE_VIEWPORT_X) = 0;
	R_Set3D(state);
	*(int *)(state + STATE_VIEW_22F8) = 0;
	const bool temporalSuperSampling = !View<char>(viewInfo, VI_NOT_JITTERED);
	R_SetGameTime(state, temporalSuperSampling, *(const float *)(state + STATE_VIEW_TIME + 4));
	R_SetSubpixelOffset(state, temporalSuperSampling);
}

inline void SetViewRect(char *state, const char *viewInfo)
{
	const int *rect = (const int *)(viewInfo + VI_RECT);
	backend::SetViewport(state, rect[0], rect[1], rect[2], rect[3]);
}

inline void UploadScene(char *data, const char *viewInfo)
{
	const auto At = [&](unsigned int offset) { return *(void **)(data + offset); };
	const auto Count = [&](unsigned int offset, int most) { const int count = *(const int *)(data + offset); return (unsigned int)(count < most ? count : most); };
	const int any = 0x7FFFFFFF;
	sub_141D7EC90((GfxBuffer *)At(0xF9548), At(0xF9540), Count(0xF9550, any) * 0x40);
	sub_141D7EC90((GfxBuffer *)At(0xF9530), At(0xF9528), Count(0xF9538, any) * 0x18);
	sub_141D7EC90((GfxBuffer *)At(0xF9568), At(0xF9560), Count(0xF9570, 0x100) * 0x40);
	sub_141D7EC90((GfxBuffer *)At(0xF9580), At(0xF9578), Count(0xF9588, 0x800) * 200);
	sub_141D7EC90((GfxBuffer *)At(DATA_OBJECTS + 8), At(DATA_OBJECTS), Count(DATA_OBJECT_BUFFER_COUNT, 0x800) * 0x180);
	sub_141D7EC90((GfxBuffer *)At(0xF9618), At(0xF9610), 0x140);
	if (const GfxVolumetricLights *lights = VolumetricLights(viewInfo))
		sub_141D7EC90(const_cast<GfxBuffer *>(&lights->buffer), lights->data, (unsigned int)lights->count * 0xD0);
	sub_141D7EC90((GfxBuffer *)At(0xF9598), At(0xF9590), 0xF0);
	sub_141D7EC90((GfxBuffer *)At(0xF95A8), At(0xF95A0), 0xF0);
	GfxBuffer *last = (GfxBuffer *)At(0x8A350);
	if (last && At(0x8A358))
		sub_141D7EC90(last, At(0x8A358), (unsigned int)last->size);
}

// Whether this view is the one that draws the 2D that goes to images: every view into an image does, and the screen's when no view
// of the same number goes into one.
inline bool DrawsImages(const char *data, const char *viewInfo)
{
	if (View<char>(viewInfo, VI_TO_IMAGE))
		return true;
	const char *views = *(const char *const *)(data + DATA_VIEWS);
	for (unsigned int i = 0; i < *(const unsigned int *)(data + DATA_VIEW_COUNT); i++)
		if (View<int>(views + i * (unsigned long long)VIEWINFO_SIZE, VI_ID) == View<int>(viewInfo, VI_ID) &&
			View<char>(views + i * (unsigned long long)VIEWINFO_SIZE, VI_TO_IMAGE))
			return false;
	return true;
}

inline void CopyScene(char *state, const char *viewInfo, unsigned int to, unsigned char part)
{
	sub_141D457F0(state, View<unsigned short>(viewInfo, VI_SCENE_TARGET), part, View<unsigned short>(viewInfo, to), part);
}

inline void CopySceneAgain(char *state, const char *viewInfo)
{
	if (View<char>(viewInfo, VI_COPY_TWICE) && *(const int *)(View<const char *>(viewInfo, VI_DRAW_LISTS) + 0x1C8))
		CopyScene(state, viewInfo, VI_SCENE_COPY2_TARGET, RT_DEPTH);
}

// Puts the finished view in the image it is for, and from there in another
template <typename Device>
inline void FinishImage(char *state, const char *viewInfo)
{
	const GfxImage *image = View<const GfxImage *>(viewInfo, VI_IMAGE);
	if (!image)
		return;
	const unsigned short sceneTarget = View<unsigned short>(viewInfo, VI_SCENE_TARGET);
	RB_PostFxFromTable(state, viewInfo, 4);
	BeginView(state, viewInfo);
	SetViewRect(state, viewInfo);
	RB_SetImageRenderTarget(state, (const char *)image);
	RB_Set2D(state);
	SetViewRect(state, viewInfo);
	Device::SetScissor(state, (const int *)(viewInfo + VI_RECT));
	sub_141D4A790(*(void **)(state + STATE_DEVICE), (const int *)(viewInfo + VI_RECT), *(const float *)(state + STATE_DEPTH_RANGE),
		*(const float *)(state + STATE_DEPTH_RANGE + 4));
	backend::SetConstantIfNew(state, 0xBB, 1.0f, 0.0f, 0.0f, 0.0f);
	backend::SetConstantIfNew(state, 0xBC, View<float>(viewInfo, VI_IMAGE_CONSTANT), 0.0f, 0.0f, 0.0f);
	compute::SetCodeTargetPart(state, 0x1A, sceneTarget, RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x1B, sceneTarget, RT_DEPTH);
	RB_FullScreenFilter(state, unk_1486EFDC0);
	void *copy = View<void *>(viewInfo, VI_IMAGE_COPY);
	if (!copy)
		return;
	const GfxImage *to = (const GfxImage *)copy;
	image = View<const GfxImage *>(viewInfo, VI_IMAGE);
	const bool crop = to->width != image->width || to->height != image->height;
	const bool convert = image->format != DXGI_FORMAT_R8G8B8A8_UNORM && image->format != to->format;
	compute::SetCodeSource(state, 8, image, nullptr);
	R_Resolve(state, image->width, image->height, to, crop, convert);
	if (void (*done)(void *) = View<void (*)(void *)>(viewInfo, VI_IMAGE_DONE))
		done(copy);
}

inline void FinishScreen(char *state, char *viewInfo)
{
	if (Dvar_GetBool(unk_1486BF5A8))
	{
		compute::SetCodeTargetPart(state, 0x10, View<unsigned short>(viewInfo, VI_DEPTH_TARGET), RT_DEPTH);
		const unsigned short other = View<unsigned short>(viewInfo, VI_TARGET_DD4);
		compute::SetCodeTargetPart(state, 0x2F, other, RT_COLOR0);
		compute::SetCodeTargetPart(state, 0x30, other, RT_COLOR0 + 2);
		compute::SetCodeTargetPart(state, 0x31, other, RT_COLOR0 + 1);
		compute::SetCodeTargetPart(state, 0x55, sub_141D6DD20(state, viewInfo), RT_COLOR0);
		compute::SetCodeSource(state, 0x56, nullptr, sub_141D6DDB0(state, viewInfo));
		backend::SetConstantIfNew(state, 0x33, Dvar_GetBool(unk_1486BF850) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
		const unsigned short sceneTarget = View<unsigned short>(viewInfo, VI_SCENE_TARGET);
		RB_SetRenderTarget(state, sceneTarget);
		RB_Set2D(state);
		sub_141D50790(state, unk_1486EFE70, View<unsigned short>(viewInfo, VI_SCENE_TARGET));
		RB_EndTessSurface(state);
	}
	RB_PostFxChain(state, viewInfo);
	sub_141D4DAB0(state, viewInfo, word_1486F0DA4);
	sub_141E0A690(state, View<const char *>(viewInfo, VI_2D_COMMANDS), viewInfo + VI_2D_PARTS, 1, RT_UI_PARTS);
}

template <typename Device>
inline void StandardDrawCommands(char *state, char *data, char *viewInfo)
{
	const bool toImage = View<char>(viewInfo, VI_TO_IMAGE) != 0;
	const bool drawsImages = DrawsImages(data, viewInfo);
	Dvar_GetBool(r_asyncCompute);
	memset(data + DATA_COUNTERS, 0, DATA_COUNTERS_SIZE);
	UploadScene(data, viewInfo);
	const bool keepRect = View<int>(viewInfo, VI_KEEP_RECT) != 0;
	int rect[4];
	memcpy(rect, viewInfo + VI_RECT, sizeof(rect));
	void *input = View<void *>(viewInfo, VI_INPUT);
	sub_141DF1770(state, data, input);
	if (drawsImages)
	{
		for (unsigned int i = 0; i < *(const unsigned int *)(data + DATA_IMAGE_COUNT); i++)
		{
			const void *commands = ((const void *const *)(data + DATA_IMAGE_COMMANDS))[i];
			const ContextLock lock;
			sub_141DF1770(state, data, input);
			if (RB_SetImageRenderTarget(state, ((const char *const *)(data + DATA_IMAGE_TARGETS))[i]))
			{
				RB_Set2D(state);
				sub_141D59AE0(state, commands, -1);
			}
		}
	}
	if (!toImage)
	{
		const ContextLock lock;
		sub_141E0A690(state, View<const char *>(viewInfo, VI_2D_COMMANDS), viewInfo + VI_2D_PARTS, 0, RT_UI_PARTS);
	}
	sub_141D4D750(state, data, viewInfo);
	{
		const ContextLock lock;
		sub_141DF1770(state, data, View<void *>(viewInfo, VI_INPUT));
		RB_SetRenderTarget(state, View<unsigned short>(viewInfo, VI_SCENE_TARGET));
		float color[4];
		if (View<char>(viewInfo, VI_TO_IMAGE))
			Clear(state, CLEAR_DEPTH | CLEAR_STENCIL | CLEAR_COLOR, unk_142EE41F0);
		else if (R_GetClearColor(color))
			Clear(state, CLEAR_DEPTH | CLEAR_STENCIL, color);
		if (View<char>(viewInfo, VI_HAS_OIT))
		{
			static const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
			RB_SetRenderTarget(state, View<unsigned short>(viewInfo, VI_OIT_TARGET));
			Clear(state, CLEAR_COLOR, black);
		}
	}
	RB_GpuCullLights(state, viewInfo);
	{
		const ContextLock lock;
		const unsigned short other = View<unsigned short>(viewInfo, VI_TARGET_DD4);
		if (other == 0x16)
			RB_ClearRenderTargetForMultiGpu(state, 0x64);
		else if (other == 0x17)
			RB_ClearRenderTargetForMultiGpu(state, 0x65);
		RB_SetRenderTarget(state, other);
		Clear(state, CLEAR_COLOR | CLEAR_COLOR1, unk_142EE41C0);
		BeginView(state, viewInfo);
		if (state[STATE_VIEWPORT_CHANGED])
			R_FlushViewportAndScissorUnconditional(state);
	}
	RB_DrawDepthPrepassCommandBuffer(state, viewInfo, 0);
	RB_DrawDepthPrepassCommandBuffer(state, viewInfo, 2);
	RB_DeferredLighting(state, data, viewInfo);
	if (!toImage)
	{
		const ContextLock lock;
		const unsigned short depthTarget = View<unsigned short>(viewInfo, VI_DEPTH_TARGET);
		sub_141D457F0(state, View<unsigned short>(viewInfo, VI_SCENE_TARGET), RT_DEPTH, depthTarget, RT_DEPTH);
		compute::SetCodeTargetPart(state, 0x10, depthTarget, RT_DEPTH);
	}
	RB_SSSBlur(state, data, viewInfo);
	const auto Draw = [&](int list, GfxDrawListFunction *function, int with = -1) {
		return RB_DrawCommandBuffer(state, data, viewInfo, (unsigned char)list, nullptr, function, nullptr, with < 0 ? list : with);
	};
	Draw(0x0C, R_DrawLit, 0x0E);
	Draw(7, R_DrawLit);
	Draw(8, R_DrawLit);
	sub_141D4A9C0(state);
	{
		const ContextLock lock;
		sub_141DF1770(state, data, View<void *>(viewInfo, VI_INPUT));
		BeginView(state, viewInfo);
		SetViewRect(state, viewInfo);
		FxComputeRender_DispatchLmapGen(state, viewInfo);
		RB_SetRenderTarget(state, View<unsigned short>(viewInfo, VI_SCENE_TARGET));
	}
	if (!View<char>(viewInfo, VI_TRANSPARENT_FIRST))
	{
		Draw(0x12, R_DrawEmissiveFX);
		sub_141D4A9C0(state);
		if (View<char>(viewInfo, VI_COPY_COLOR))
			CopyScene(state, viewInfo, VI_SCENE_COPY_TARGET, RT_COLOR0);
		if (View<char>(viewInfo, VI_COPY_DEPTH))
			CopyScene(state, viewInfo, VI_SCENE_COPY_TARGET, RT_DEPTH);
		CopySceneAgain(state, viewInfo);
		const int drawn = Draw(9, R_DrawLit);
		if ((int)((unsigned int)drawn + (unsigned int)Draw(10, R_DrawLit)) > 0)
			sub_141D4A9C0(state);
		Draw(0x14, R_DrawEmissiveFX);
		sub_141D4A9C0(state);
		sub_141D4DCA0(state, data, viewInfo);
	}
	else
	{
		Draw(9, R_DrawLit);
		sub_141D4A9C0(state);
		sub_141D4DCA0(state, data, viewInfo);
		CopyScene(state, viewInfo, VI_SCENE_COPY_TARGET, RT_DEPTH);
		CopyScene(state, viewInfo, VI_SCENE_COPY_TARGET, RT_COLOR0);
		CopySceneAgain(state, viewInfo);
		Draw(10, R_DrawLit);
		Draw(0x14, R_DrawEmissiveFX);
		sub_141D4A9C0(state);
		CopyScene(state, viewInfo, VI_SCENE_COPY_TARGET, RT_DEPTH);
		Draw(0x12, R_DrawEmissiveFX);
		sub_141D4A9C0(state);
	}
	RB_ApplyVolumetricLights(state, data, viewInfo);
	sub_141D4D3C0(state, data, viewInfo);
	Draw(0x15, R_DrawEmissiveFX);
	sub_141D4A9C0(state);
	RB_PostFxFromTable(state, viewInfo, 1);
	RB_DrawDepthPrepassCommandBuffer(state, viewInfo, 1);
	Draw(0x16, R_DrawViewModelTrans);
	sub_141D4A9C0(state);
	sub_141D4B0A0(state, data);
	const ContextLock lock;
	if (toImage)
	{
		FinishImage<Device>(state, viewInfo);
		RB_EndSceneRendering(state, View<void *>(viewInfo, VI_INPUT), viewInfo);
		return;
	}
	RB_EndSceneRendering(state, View<void *>(viewInfo, VI_INPUT), viewInfo);
	FinishScreen(state, viewInfo);
	if (!keepRect)
		memcpy(viewInfo + VI_RECT, rect, sizeof(rect));
}
}
