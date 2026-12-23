// gfx_d3d/rb_antialias_bodies.h (reconstructed): the bodies of what rb_antialias.h names, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include <math.h>

#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/rb_antialias.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_compute.h"

namespace antialias
{
enum
{
	// GfxViewInfo: render targets, u16. Names from the PS4 build's GfxViewRenderControl
	VI_MAIN_SCENE_DEPTH = 0xB0DB0,
	VI_SMAA_EDGES = 0xB0E30,
	VI_SMAA_TEMPORAL = 0xB0E32,            // two
	VI_SMAA_TEMPORAL_LUMA = 0xB0E36,       // four
	VI_SMAA_FILMIC = 0xB0E3E,              // two
	VI_MAIN_SCENE_LUMA = 0xB0E4C,
	VI_LINEAR_SRC = 0xB0E52,
	VI_LINEAR_DST = 0xB0E54,
	VI_MOTION_VECTORS = 0xB0E58,           // two

	FRONTEND_FRAME_COUNT = 0x8A364,
	FRONTEND_FRAME_TIME = 0x8A368,         // a float, seconds

	STATE_RESOLUTION_HISTORY = 0x1D44,     // four: STATE_TARGET_SURFACE as it was in earlier frames

	AA_SMAA_T2X = 3,                       // what 141D634D0 returns: 1 is FXAA, 2 to 5 SMAA. Names from the menu's texts
	AA_FILMIC_1X = 4,
	AA_FILMIC_T2X = 5,

	FXAA_MOST = 0x1000,                    // a side's pixels: larger pictures are left as they are
	SAMPLER_542 = 0x542,
	SECOND_ARGUMENTS = 0xC,
	UAV_FILMIC_WORK_QUEUE = 6,
	SMAA_TEX_PARTS = 4,
};

inline unsigned short Target(const char *viewInfo, unsigned int offset, unsigned int index = 0)
{
	return *(const unsigned short *)(viewInfo + offset + index * 2ull);
}

// A render target's parts as an earlier frame had them
inline const GfxResolutionParts *PartsOfEarlier(const char *state, unsigned int renderTarget, unsigned int history)
{
	const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	return &target->resolutions[target->isSceneSized ? *(const unsigned int *)(state + STATE_RESOLUTION_HISTORY + history * 4ull) : 0];
}

template <typename Device>
inline void ClearView(char *state, unsigned int slot)
{
	void *const none = nullptr;
	Device::SetBufferView(state, slot, &none);
}

template <typename Device>
inline void FXAA(char *state, const char *viewInfo)
{
	static const unsigned int noneYet = 0;
	const unsigned short luma = Target(viewInfo, VI_MAIN_SCENE_LUMA), scene = Target(viewInfo, VI_LINEAR_DST);
	const unsigned int width = compute::PartsOf(state, scene)->width, height = compute::PartsOf(state, scene)->height;
	if (width > FXAA_MOST || height > FXAA_MOST)
		return;
	RB_SetRenderTarget(state, 0);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_542);

	// which pixels are on an edge
	Device::SetBufferView(state, 0, &compute::PartsOf(state, scene)->textures[RT_COLOR0]);
	Device::SetBufferView(state, 1, &compute::PartsOf(state, luma)->textures[RT_COLOR0]);
	Device::SetReadWriteView(state, 0, &g_fxaaWorkQueueHBuffer.rwView, &noneYet);
	Device::SetReadWriteView(state, 1, &g_fxaaWorkQueueVBuffer.rwView, &noneYet);
	const float contrastThreshold = Dvar_GetFloat(r_fxaaContrastThreshold);
	const float subpixelRemoval = Dvar_GetFloat(r_fxaaSubpixelRemoval);
	compute::SetConstant(state, 0x33, 1.0f / (float)width, 1.0f / (float)height, contrastThreshold, subpixelRemoval);
	compute::SetShader<Device>(state, &unk_1486EFEF8->variants[0]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, width, height, 1);
	ClearView<Device>(state, 0);
	ClearView<Device>(state, 1);

	// how many groups they take
	Device::SetReadWriteView(state, 2, &g_fxaaIndirectBuffer.rwView);
	compute::SetShader<Device>(state, &unk_1486EFF00->variants[0]);
	sub_141DED7F0(state, 1, 1, 1);
	for (unsigned int slot = 0; slot < 3; slot++)
		Device::SetReadWriteView(state, slot, nullptr);

	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, scene)->rwTextures[RT_COLOR0]);
	Device::SetBufferView(state, 0, &compute::PartsOf(state, luma)->textures[RT_COLOR0]);
	const bool debug = Dvar_GetBool(r_fxaaDebug);
	Device::SetBufferView(state, 1, &g_fxaaWorkQueueHBuffer.view);
	compute::SetShader<Device>(state, &(debug ? unk_1486EFF18 : unk_1486EFF08)->variants[0]);
	R_FlushConstantBuffers(state);
	Device::DispatchIndirect(state, g_fxaaIndirectBuffer.buffer, 0);
	Device::SetBufferView(state, 1, &g_fxaaWorkQueueVBuffer.view);
	compute::SetShader<Device>(state, &(debug ? unk_1486EFF20 : unk_1486EFF10)->variants[0]);
	R_FlushConstantBuffers(state);
	Device::DispatchIndirect(state, g_fxaaIndirectBuffer.buffer, SECOND_ARGUMENTS);
	Device::SetReadWriteView(state, 0, nullptr);
}

template <typename Device>
inline bool SMAAEdges(char *state, const char *viewInfo)
{
	static const unsigned int noneYet = 0;
	const unsigned short edges = Target(viewInfo, VI_SMAA_EDGES), to = Target(viewInfo, VI_LINEAR_DST);
	const GfxResolutionParts *from = compute::PartsOf(state, Target(viewInfo, VI_LINEAR_SRC));
	const unsigned int width = from->width, height = from->height;
	RB_SetRenderTarget(state, 0);
	sub_141DF2D80(unk_1486EFB20, SMAA_TEX_PARTS, unk_148B56C00[unk_148C0EF84]);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_542);
	compute::SetConstant(state, 1, (float)width, (float)height, 1.0f / (float)width, 1.0f / (float)height);

	// the edges, and which pixels are on one
	Device::SetReadWriteView(state, 4, &g_smaaMorphologicalWorkQueueHBuffer.rwView, &noneYet);
	Device::SetReadWriteView(state, 5, &g_smaaMorphologicalWorkQueueVBuffer.rwView, &noneYet);
	Device::SetBufferView(state, 1, &compute::PartsOf(state, Target(viewInfo, VI_MAIN_SCENE_LUMA))->textures[RT_COLOR0]);
	Device::SetBufferView(state, 2, &compute::PartsOf(state, to)->textures[RT_COLOR0]);
	Device::SetBufferView(state, 3, &compute::PartsOf(state, Target(viewInfo, VI_MAIN_SCENE_DEPTH))->textures[RT_DEPTH]);
	Device::SetReadWriteView(state, 1, &compute::PartsOf(state, edges)->rwTextures[RT_COLOR0]);
	compute::SetShader<Device>(state, &unk_1486EFD38->variants[0]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, width, height, 1);
	for (unsigned int slot = 1; slot < 4; slot++)
		ClearView<Device>(state, slot);
	Device::SetReadWriteView(state, 1, nullptr);

	// how many groups they take
	Device::SetReadWriteView(state, 0, &g_smaaIndirectBuffer.rwView);
	compute::SetShader<Device>(state, &unk_1486EFD58->variants[0]);
	sub_141DED7F0(state, 1, 1, 1);
	Device::SetReadWriteView(state, 0, nullptr);

	Device::SetReadWriteView(state, 2, &compute::PartsOf(state, to)->rwTextures[RT_COLOR0]);
	Device::SetBufferView(state, 4, &compute::PartsOf(state, edges)->textures[RT_COLOR0]);
	Device::SetBufferView(state, 0, (void *const *)(unk_1486EFB20 + IMAGE_TEXTURE));
	compute::SetShader<Device>(state, &unk_1486EFD40->variants[0]);
	R_SetupComputeShaderArgs(state);
	R_FlushConstantBuffers(state);
	Device::DispatchIndirect(state, g_smaaIndirectBuffer.buffer, 0);
	compute::SetShader<Device>(state, &unk_1486EFD48->variants[0]);
	R_SetupComputeShaderArgs(state);
	R_FlushConstantBuffers(state);
	Device::DispatchIndirect(state, g_smaaIndirectBuffer.buffer, SECOND_ARGUMENTS);
	Device::SetReadWriteView(state, 2, nullptr);
	ClearView<Device>(state, 4);
	ClearView<Device>(state, 0);
	Device::SetReadWriteView(state, 4, nullptr);
	Device::SetReadWriteView(state, 5, nullptr);
	return true;
}

// A target group as RB_SetRenderTargetCombo reads it
struct TargetGroup
{
	unsigned short depth;
	unsigned short unknown02[3];
	struct
	{
		unsigned short renderTarget;
		unsigned char part;
	} colors[RENDER_TARGET_COLOR_MAX];      // +0x08
	unsigned int count;                    // +0x28

	void Add(unsigned short renderTarget)
	{
		colors[count].renderTarget = renderTarget;
		colors[count].part = RT_COLOR0;
		count++;
	}
};
static_assert(sizeof(TargetGroup) == 0x2C && offsetof(TargetGroup, count) == TARGET_GROUP_COUNT, "TargetGroup");

struct ReadWriteBinding                    // as R_SetPixelShaderUAVs reads one
{
	const void *resource;
	bool isTexture;
};

template <typename Device>
inline void SMAAResolve(char *state, char *viewInfo)
{
	const unsigned int frame = *(const unsigned int *)(*(const char *const *)(state + STATE_FRONTEND) + FRONTEND_FRAME_COUNT);
	const unsigned int now = frame & 1, before = (frame - 1) & 1;
	const int technique = sub_141D634D0();
	const unsigned short from = Target(viewInfo, VI_LINEAR_SRC), to = Target(viewInfo, VI_LINEAR_DST);
	const unsigned short filmic = Target(viewInfo, VI_SMAA_FILMIC, now);
	const unsigned int width = compute::PartsOf(state, from)->width, height = compute::PartsOf(state, from)->height;
	const auto Earlier = [&](unsigned int offset, unsigned int index, unsigned int history) {
		return &PartsOfEarlier(state, Target(viewInfo, offset, index), history)->textures[RT_COLOR0];
	};
	const void *motion = Earlier(VI_MOTION_VECTORS, now, 0);
	if (technique == AA_FILMIC_1X || technique == AA_FILMIC_T2X)
	{
		// blended with the frames before it, in a pixel shader that says which pixels are left to do
		const bool twice = technique == AA_FILMIC_T2X;
		const unsigned short scene = twice ? filmic : from, luma = Target(viewInfo, VI_SMAA_TEMPORAL_LUMA, (frame - 1) & 3);
		TargetGroup group = {};
		group.Add(scene);
		group.Add(luma);
		RB_ClearRenderTargetForMultiGpu(state, scene);
		RB_ClearRenderTargetForMultiGpu(state, luma);
		if (twice)
		{
			ReadWriteBinding queue = {};
			queue.resource = &g_smaaFilmicWorkQueueBuffer;
			queue.isTexture = false;
			group.Add(from);
			R_SetPixelShaderUAVs(state, UAV_FILMIC_WORK_QUEUE, 1, (const char *)&queue, nullptr);
		}
		RB_SetRenderTargetCombo(state, (const char *)&group);
		RB_Set2D(state);
		float offsets[2][4] = {};
		const bool quincunx = Dvar_GetBool(r_smaaQuincunx);
		if (quincunx)
		{
			offsets[0][2] = offsets[1][0] = 0.5f / (float)width;
			offsets[0][3] = offsets[1][1] = 0.5f / (float)height;
		}
		const float *offset = offsets[quincunx ? *(const unsigned int *)(backEndData + FRONTEND_FRAME_COUNT) & 1 : 0];
		backend::SetConstantIfNew(state, 0x33, offset[0], offset[1], offset[2], offset[3]);
		compute::SetCodeTargetPart(state, 0x0A, to, RT_COLOR0);
		compute::SetCodeSource(state, 0x1A, nullptr, Earlier(VI_SMAA_TEMPORAL, before, 1));
		compute::SetCodeSource(state, 0x1B, nullptr, Earlier(VI_SMAA_TEMPORAL_LUMA, (frame - 2) & 3, 1));
		compute::SetCodeSource(state, 0x1C, nullptr, Earlier(VI_SMAA_TEMPORAL_LUMA, (frame + 1) & 3, 2));
		compute::SetCodeSource(state, 0x1D, nullptr, Earlier(VI_SMAA_TEMPORAL_LUMA, frame & 3, 3));
		compute::SetCodeSource(state, 0x1E, nullptr, motion);
		compute::SetCodeSource(state, 0x1F, nullptr, Earlier(VI_MOTION_VECTORS, before, 1));
		compute::SetCodeSource(state, 0x20, nullptr, Earlier(VI_SMAA_FILMIC, before, 1));
		compute::SetCodeSource(state, 0x21, nullptr, &compute::PartsOf(state, Target(viewInfo, VI_MAIN_SCENE_DEPTH))->textures[RT_DEPTH]);
		sub_141D50790(state, twice ? unk_1486EFD28 : unk_1486EFD10, scene);
		RB_EndTessSurface(state);
		RB_SetRenderTarget(state, 0);
		const unsigned int keep = 0xFFFFFFFF;
		Device::SetReadWriteView(state, UAV_FILMIC_WORK_QUEUE, &g_smaaFilmicWorkQueueBuffer.rwView, &keep);
		RB_FxLinearPingPong(viewInfo, twice ? scene : 0);
	}
	const float time = -(*(const float *)(*(const char *const *)(state + STATE_FRONTEND) + FRONTEND_FRAME_TIME) * 1000.0f);
	const float fast = expf(time / 125.0f), slow = expf(time / 600.0f);
	backend::SetConstantIfNew(state, 0x34, fast, slow, 0.0f, 0.0f);
	if (technique == AA_FILMIC_T2X)
	{
		compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_542);
		Device::SetReadWriteView(state, 0, &g_smaaIndirectBuffer.rwView);
		compute::SetShader<Device>(state, &unk_1486EFD60->variants[0]);
		sub_141DED7F0(state, 1, 1, 1);
		Device::SetReadWriteView(state, 0, nullptr);
		Device::SetBufferView(state, 6, &compute::PartsOf(state, from)->textures[RT_COLOR0]);
		Device::SetReadWriteView(state, 3, &compute::PartsOf(state, filmic)->rwTextures[RT_COLOR0]);
		compute::SetShader<Device>(state, &unk_1486EFD50->variants[0]);
		R_SetupComputeShaderArgs(state);
		R_FlushConstantBuffers(state);
		Device::DispatchIndirect(state, g_smaaIndirectBuffer.buffer, 0);
		ClearView<Device>(state, 6);
		Device::SetReadWriteView(state, 3, nullptr);
		Device::SetReadWriteView(state, UAV_FILMIC_WORK_QUEUE, nullptr);
		R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
	}
	else if (technique == AA_SMAA_T2X)
	{
		const unsigned short scene = Target(viewInfo, VI_LINEAR_DST);
		RB_SetRenderTarget(state, filmic);
		RB_Set2D(state);
		compute::SetCodeTargetPart(state, 0x0A, scene, RT_COLOR0);
		compute::SetCodeSource(state, 0x1A, nullptr, motion);
		compute::SetCodeSource(state, 0x1B, nullptr, Earlier(VI_SMAA_FILMIC, before, 1));
		compute::SetCodeSource(state, 0x1C, nullptr, &compute::PartsOf(state, Target(viewInfo, VI_MAIN_SCENE_DEPTH))->textures[RT_DEPTH]);
		sub_141D50790(state, unk_1486EFD18, filmic);
		RB_EndTessSurface(state);
		RB_FxLinearPingPong(viewInfo, filmic);
	}
	sub_141DEE880(state);
}
}
