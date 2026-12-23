// gfx_d3d/r_oit_bodies.h (reconstructed): the body of what r_oit.h names, over a device (rb_compute.h). File name descriptive.
#pragma once

#include "gfx_d3d/fx_compute_render.h"
#include "gfx_d3d/r_oit.h"
#include "gfx_d3d/rb_draw3d_bodies.h"
#include "gfx_d3d/rb_postfx_bodies.h"

namespace oit
{
using draw3d::View;

enum
{
	VI_MAIN_SCENE_SAVED = 0xB0DDA,         // a render target: the picture as it was before
	RT_OIT_0 = 0x2A,
	RT_OIT_1 = 0x2B,
	FIRST_UAV = 2,
	UAV_END = 8,

	SETTINGS_207C = 0x207C,                // bytes: the first alone turns the lighting from behind off
	SETTINGS_2084 = 0x2084,
	SETTINGS_6230 = 0x6230,
};

template <typename Device>
inline void Apply(char *state, const char *viewInfo)
{
	sub_141DC7F90(state);
	draw3d::BeginView(state, viewInfo);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
	const unsigned int variant = Dvar_GetUnsignedInt(fx_compute_sprites_debug_draw) >= 2 || Dvar_GetBool(fx_compute_sprites_show_lmap);
	const bool other = Dvar_GetInt(unk_1486BF190) != 0;
	const ComputeShaderSetEntry *shaders = other ? unk_1486F0430 : unk_1486F0428;
	if (Dvar_GetBool(fx_compute_sprites_shadow))
		shaders = other ? unk_1486F0440 : unk_1486F0438;
	const ComputeShader *shader = &shaders->variants[variant];
	const char *settings = View<const char *>(viewInfo, postfx::VIEW_EXPOSURE);
	const float behind = settings[SETTINGS_207C] && !settings[SETTINGS_6230] && !settings[SETTINGS_2084] ? 0.0f : 1.0f;
	backend::SetConstantIfNew(state, 0x33, Dvar_GetFloat(r_fx_backlighting_amount), behind, 0.0f, 0.0f);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, 0x13);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 1, 1);
	const auto Target = [&](unsigned int offset) { return View<unsigned short>(viewInfo, offset); };
	compute::SetCodeTargetPart(state, 0x10, Target(draw3d::VI_SCENE_TARGET), RT_DEPTH);
	FxComputeRender_Dispatch(state, viewInfo);

	compute::SetShader<Device>(state, shader);
	sub_141D457F0(state, Target(draw3d::VI_SCENE_TARGET), RT_COLOR0, Target(VI_MAIN_SCENE_SAVED), RT_COLOR0);
	compute::SetCodeTargetPart(state, 0x41, Target(VI_MAIN_SCENE_SAVED), RT_COLOR0);
	compute::SetCodeSource(state, 0x43, nullptr, &unk_15465FC80[1].image.texture);
	const GfxResolutionParts *scene = compute::PartsOf(state, Target(draw3d::VI_SCENE_TARGET));
	const unsigned int width = scene->width, height = scene->height;
	RB_SetRenderTarget(state, 0);
	sub_141DEEC00(state, Target(draw3d::VI_SCENE_TARGET));
	compute::SetCodeTargetPart(state, 0x42, Target(draw3d::VI_OIT_TARGET), RT_COLOR0);
	const auto Write = [&](unsigned int slot, unsigned short renderTarget) {
		Device::SetReadWriteView(state, slot, &compute::PartsOf(state, renderTarget)->rwTextures[RT_COLOR0]);
	};
	Write(2, RT_OIT_0);
	Write(3, RT_OIT_1);
	Write(4, Target(draw3d::VI_OIT_DEPTH_TARGET));
	Write(5, Target(draw3d::VI_SCENE_TARGET));
	Device::SetReadWriteView(state, 6, &unk_15465FC80[0].view);
	Write(7, Target(draw3d::VI_DEPTH_AFTER_OIT_TARGET));
	R_SetupComputeShaderArgs(state);
	R_DispatchComputeShader(state, width, height, 1);
	for (unsigned int slot = FIRST_UAV; slot < UAV_END; slot++)
		Device::SetReadWriteView(state, slot, nullptr);
	*(int *)(state + STATE_UAV_OVERLAP) = 0;
	R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
	Device::EndOverlap(state);
}
}
