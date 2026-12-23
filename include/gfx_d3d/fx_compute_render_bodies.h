// gfx_d3d/fx_compute_render_bodies.h (reconstructed): the bodies of what fx_compute_render.h names, over a device (rb_compute.h).
// File name descriptive.
#pragma once

#include <string.h>

#include "gfx_d3d/fx_compute_render.h"
#include "gfx_d3d/rb_draw3d_bodies.h"

namespace computesprite
{
using draw3d::View;

enum
{
	VI_SPRITES = 0x3B8,                    // which of the frames of particles, and of light maps for them, is the view's
	VI_SPRITE_LMAPS = 0x3BC,
	VI_DEPTH_FOR_SPRITES = 0x1F18,         // a render target

	CODE_CONSTANT_SPRITES = 0xCD,          // four integers
	GROUP_SIZE = 8,
	SAMPLER_2B2 = 0x2B2,
	SAMPLER_SPRITE_0 = 0xA2,
	SAMPLER_SPRITE_1 = 0xA1,

	OPTION_DEBUG_1 = 1,                    // what the shaders are told, by fx_compute_sprites_debug_draw
	OPTION_COMPUTE = 2,
	OPTION_DEBUG_4 = 4,
	OPTION_SHOW_LMAP = 8,
};

inline void SetSpriteConstant(char *state, unsigned int x, unsigned int y, unsigned int z, unsigned int w)
{
	const unsigned int values[4] = {x, y, z, w};
	memcpy(state + STATE_CODE_CONSTANTS + CODE_CONSTANT_SPRITES * 16, values, sizeof(values));
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + CODE_CONSTANT_SPRITES * 2);
}

// PS4: Sys_WaitWorkerCmdInternal
inline void WaitForWorkers(char *command) { jqFlush((unsigned long long *)(command + 0x10)); }

// The render thread's lock on the context is let go of while it waits for workers that may need it
struct ContextUnlock
{
	ScopedCriticalSection lock;
	ContextUnlock() { ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_RELEASE); }
	~ContextUnlock() { ScopedCriticalSection_Destruct(&lock); }
};

template <typename Device>
inline void SetSamplerAlways(char *state, unsigned int slot, unsigned short samplerState)
{
	sub_141D4A500(samplerState);
	Device::SetSampler(state, MTL_COMPUTE_SHADER, slot, samplerState);
}

// What a view's lights are, for a shader that lights particles
template <typename Device>
inline void SetLights(char *state, const char *viewInfo, unsigned int surface)
{
	RB_SetForwardLightingConstants(state, viewInfo);
	SetSamplerAlways<Device>(state, 2, SAMPLER_STATE_DEFAULT);
	SetSamplerAlways<Device>(state, 4, SAMPLER_2B2);
	const char *lights = View<const char *>(viewInfo, draw3d::VI_LIGHTS);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 12, lights + 0x860);
	compute::SetCodeSource(state, 0x51, nullptr, &unk_14A4FE020[surface].lightCull.image.texture);
	compute::SetCodeSource(state, 0x52, nullptr, &unk_14A4FE020[surface].probeCull.image.texture);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 15, lights + 0x890);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 16, lights + 0x8C0);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 11, lights + 0x830);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 23, compute::ShadowBuffer(View<const char *>(viewInfo, draw3d::VI_SHADOW_IMAGE_OWNER)));
	R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 14,
		*(const char *const *)(View<const char *>(viewInfo, draw3d::VI_SCENE_IMAGE_OWNER) + 0x20) + IMAGE_TEXTURE);
}

inline void SetLightConstants(char *state, const char *viewInfo)
{
	const char *lights = View<const char *>(viewInfo, draw3d::VI_LIGHTS);
	for (unsigned int i = 0; i < 3; i++)
		R_SetConstantBuffer(state, 9 + i, lights + 0x8E8 + i * sizeof(GfxBuffer));
}

template <typename Device>
inline void DispatchLmapGen(char *state, const char *viewInfo)
{
	{
		const ContextUnlock unlock;
		WaitForWorkers(fx_drawWorkerCmd);
		WaitForWorkers(fx_draw_shadowingWorkerCmd);
	}
	sub_141DC7F90(state);                  // and never ended, but for the flag (B0133)
	*(int *)(state + STATE_UAV_OVERLAP) = 0;
	FxComputeSpriteLmapFrame *frame = &unk_149F95B40[View<unsigned int>(viewInfo, VI_SPRITE_LMAPS)];
	const unsigned int count = frame->count;
	if (!count)
		return;
	void *context = *(void **)(state + STATE_DEVICE);
	void *to;
	{
		const draw3d::ContextLock lock;
		to = sub_141D7EDA0(&frame->buffer, context);
	}
	memcpy(to, frame->infos, (unsigned long long)frame->count * sizeof(frame->infos[0]));
	{
		const draw3d::ContextLock lock;
		Device::Unmap(state, frame->buffer.buffer);
	}
	const unsigned int surface = draw3d::Surface(state);
	draw3d::BeginView(state, viewInfo);
	const GfxResolutionParts *scene = compute::PartsOf(state, View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
	const float width = (float)scene->width, height = (float)scene->height;
	compute::SetConstant(state, 1, width, height, 1.0f / width, 1.0f / height);
	SetSpriteConstant(state, 0, 0, count, 0);
	compute::SetShader<Device>(state, &unk_1486F0B70->variants[0]);
	SetLights<Device>(state, viewInfo, surface);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 4, &frame->buffer);
	SetLightConstants(state, viewInfo);
	compute::SetCodeSource(state, 0x4B, &unk_147C8D700[1], nullptr);
	Device::SetReadWriteView(state, 3, &unk_147C8D6E0[1].view);
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, GROUP_SIZE, GROUP_SIZE, count);
	Device::SetReadWriteView(state, 3, nullptr);
	frame->count = 0;
}

inline unsigned int Options()
{
	unsigned int options = 0;
	switch (Dvar_GetUnsignedInt(fx_compute_sprites_debug_draw))
	{
	case 0:
		options = OPTION_COMPUTE;
		break;
	case 2:
		options = OPTION_DEBUG_1;
		break;
	case 3:
		options = OPTION_DEBUG_1 | OPTION_COMPUTE | OPTION_DEBUG_4;
		break;
	case 4:
		options = OPTION_DEBUG_1 | OPTION_DEBUG_4;
		break;
	}
	return Dvar_GetBool(fx_compute_sprites_show_lmap) ? options | OPTION_SHOW_LMAP : options;
}

// Copies the particles to their buffers, in the order they are to be drawn in
template <typename Device>
inline void Upload(char *state, FxComputeSpriteFrame *frame, unsigned int count)
{
	void *context = *(void **)(state + STATE_DEVICE);
	char *positions, *data, *extra;
	{
		const draw3d::ContextLock lock;
		positions = (char *)sub_141D7EDA0(&frame->positionBuffer, context);
		data = (char *)sub_141D7EDA0(&frame->dataBuffer, context);
		extra = (char *)sub_141D7EDA0(&frame->extraBuffer, context);
	}
	for (unsigned int i = 0; i < count; i++)
	{
		const unsigned int from = frame->order[i];
		memcpy(positions + i * sizeof(frame->positions[0]), frame->positions[from], sizeof(frame->positions[0]));
		memcpy(data + i * sizeof(frame->data[0]), frame->data[from], sizeof(frame->data[0]));
		memcpy(extra + i * sizeof(frame->extra[0]), frame->extra[from], sizeof(frame->extra[0]));
	}
	const draw3d::ContextLock lock;
	Device::Unmap(state, frame->positionBuffer.buffer);
	Device::Unmap(state, frame->dataBuffer.buffer);
	Device::Unmap(state, frame->extraBuffer.buffer);
}

template <typename Device>
inline void DispatchSprites(char *state, const char *viewInfo)
{
	{
		const ContextUnlock unlock;
		WaitForWorkers(fx_drawWorkerCmd);
		WaitForWorkers(fx_draw_shadowingWorkerCmd);
		WaitForWorkers(fx_compute_render_sortWorkerCmd);
	}
	FxComputeSpriteFrame *frame = &unk_14A025C60[View<unsigned int>(viewInfo, VI_SPRITES)];
	const unsigned int count = frame->count;
	Upload<Device>(state, frame, count);
	const unsigned int width = *(const unsigned int *)(state + STATE_VIEWPORT_WIDTH), height = *(const unsigned int *)(state + STATE_VIEWPORT_HEIGHT);
	const unsigned int tilesWide = (width + 31) >> 5, tilesHigh = (height + 31) >> 5;
	const unsigned int options = Options();
	RB_SetRenderTarget(state, 0);
	const unsigned int surface = draw3d::Surface(state);
	const GfxSpriteCullTextures *cull = &unk_14FB97CE0[surface];
	const unsigned int variant = options != 0;
	const ComputeShader *cullShader = &unk_1486F0B40->variants[variant];
	const ComputeShader *lightShader = &(Dvar_GetBool(fx_compute_sprites_shadow) ? unk_1486F0B68 : unk_1486F0B60)->variants[variant];
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_SPRITE_0);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 1, SAMPLER_SPRITE_1);

	SetSpriteConstant(state, count, options, 0, 0);
	compute::SetShader<Device>(state, &unk_1486F0B50->variants[variant]);
	R_SetupComputeShaderArgs(state);
	Device::SetReadWriteView(state, 1, &cull->depthRoughAsUint);
	Device::SetReadWriteView(state, 2, &cull->roughRough.rwTexture.view);
	R_DispatchComputeShader(state, tilesWide, tilesHigh, 1);
	Device::SetReadWriteView(state, 1, nullptr);
	Device::SetReadWriteView(state, 2, nullptr);

	// the light on each particle
	SetSpriteConstant(state, count, options, 0, 0);
	compute::SetShader<Device>(state, lightShader);
	SetLights<Device>(state, viewInfo, surface);
	SetLightConstants(state, viewInfo);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 1, &frame->positionBuffer);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 2, &frame->dataBuffer);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 3, &frame->extraBuffer);
	Device::SetReadWriteView(state, 4, &frame->litBuffer.rwView);
	Device::SetReadWriteView(state, 3, &unk_147C8D6E0[0].view);
	R_SetupComputeShaderArgs(state);
	if (count)
		R_DispatchComputeShader(state, GROUP_SIZE, GROUP_SIZE, count);
	Device::SetReadWriteView(state, 3, nullptr);
	Device::SetReadWriteView(state, 4, nullptr);

	// how far the picture reaches in each tile
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_SPRITE_0);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 1, SAMPLER_SPRITE_1);
	SetSpriteConstant(state, count, options, 0, 0);
	compute::SetShader<Device>(state, &unk_1486F0B48->variants[variant]);
	R_SetupComputeShaderArgs(state);
	Device::SetReadWriteView(state, 1, &cull->depthRoughAsUint);
	R_DispatchComputeShader(state, width >> 1, height >> 1, 1);
	Device::SetReadWriteView(state, 1, nullptr);

	// which particles reach each tile, a bit for each
	SetSpriteConstant(state, count, options, 0, 0);
	compute::SetShader<Device>(state, cullShader);
	Device::SetReadWriteView(state, 0, &cull->rough.rwTexture.view);
	Device::SetReadWriteView(state, 2, &cull->roughRough.rwTexture.view);
	compute::SetCodeSource(state, 0x46, &cull->depthRough.image, nullptr);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 10, &frame->positionBuffer);
	R_SetupComputeShaderArgs(state);
	if (count)
		R_DispatchComputeShader(state, tilesWide, tilesHigh, (count + 31) >> 5);
	Device::SetReadWriteView(state, 0, nullptr);
	Device::SetReadWriteView(state, 2, nullptr);

	// what the shader that draws them reads
	SetSpriteConstant(state, count, options, 0, 0);
	Device::SetReadWriteView(state, 4, nullptr);
	compute::SetCodeSource(state, 0x44, &cull->rough.image, nullptr);
	compute::SetCodeSource(state, 0x45, &cull->roughRough.image, nullptr);
	sub_14156DE70(state);
	compute::SetCodeSource(state, 0x4B, &unk_147C8D700[0], nullptr);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 1, &frame->positionBuffer);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 2, &frame->litBuffer);
	R_SetBuffer(state, MTL_COMPUTE_SHADER, 3, &frame->extraBuffer);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_SPRITE_0);
	compute::SetCodeTargetPart(state, 3, View<unsigned short>(viewInfo, VI_DEPTH_FOR_SPRITES), RT_DEPTH);
}
}
