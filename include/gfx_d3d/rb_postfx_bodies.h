// gfx_d3d/rb_postfx_bodies.h (reconstructed): the bodies of rb_postfx.cpp's functions, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/rb_compute.h"
#include "gfx_d3d/rb_postfx.h"

namespace postfx
{
// What RB_SetForwardLightingConstants reads from the view (offsets into GfxViewInfo).
enum
{
	VIEW_LIGHT_DATA = 0x3B0,           // the view's light buffers: their constants at +8, code buffers after
	VIEW_SHADOW_IMAGE_OWNER = 0x350,   // a pointer whose +0x68 points at an object with an image pool handle
	VIEW_SCENE_IMAGE_OWNER = 0x358,    // a pointer whose +0x20 is an image
	VIEW_CODE_BUFFER_14 = 0x370,
	VIEW_DEPTH_TARGET = 0x1F18,        // u16 render target ids
	VIEW_SCENE_TARGET = 0x1F1A,
	VIEW_SCENE_TARGET_KIND = 0xB2678,  // 2: the scene target is read as colour 0
	VIEW_TEXTURES = 0xB2688,           // four textures for code textures 0x18 and 0x35-0x37
};

// A code texture as a texture (or nothing) rather than a render target.
inline void SetCodeTexture(char *state, int index, const void *texture)
{
	*(const void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(const void **)(state + STATE_CODE_TEXTURES + index * 8) = texture;
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * 12;
	*(unsigned char *)control = 0;
	*(int *)(control + 8) = -1;
}

// A code texture as part 0 of a render target.
inline void SetCodeTarget(char *state, int index, unsigned short renderTarget)
{
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * 12;
	*(unsigned short *)(control + 2) = renderTarget;
	*(unsigned char *)control = 1;
	*(unsigned char *)(control + 4) = 0;
	*(int *)(control + 8) = -1;
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
}

inline void SetCodeBuffer(char *state, int index, const void *buffer)
{
	*(const void **)(state + STATE_CODE_BUFFERS + index * 8) = buffer;
}

inline const char *ImageTexture(const char *image)
{
	return image + IMAGE_TEXTURE;
}

enum
{
	SAMPLER_FIXED_14 = 0xA9,  // linear, clamp
	SAMPLER_FIXED_13 = 0xA7,
	RT_FIXED_5 = 7,           // render target ids the function always reads
	RT_FIXED_6 = 8,
};

template <typename Device>
inline void SetForwardLightingConstants(char *state, const char *viewInfo)
{
	char *lights = *(char *const *)(viewInfo + VIEW_LIGHT_DATA);
	const unsigned long long surface = *(const unsigned int *)(state + STATE_TARGET_SURFACE) * 0xB48ull;
	sub_141D5B530(lights, 0);
	R_SetConstantBuffer(state, 2, lights + 8);

	SetCodeTexture(state, 7, ImageTexture(*(const char *const *)(unk_1486C3960 + 8)));
	SetCodeTexture(state, 0x18, *(const void *const *)(viewInfo + VIEW_TEXTURES));
	SetCodeTexture(state, 0x35, *(const void *const *)(viewInfo + VIEW_TEXTURES + 8));
	SetCodeTexture(state, 0x36, *(const void *const *)(viewInfo + VIEW_TEXTURES + 16));
	SetCodeTexture(state, 0x37, *(const void *const *)(viewInfo + VIEW_TEXTURES + 24));
	SetCodeTarget(state, 3, *(const unsigned short *)(viewInfo + VIEW_DEPTH_TARGET));
	SetCodeTarget(state, 5, RT_FIXED_5);
	SetCodeTarget(state, 6, RT_FIXED_6);

	const unsigned short scene = *(const unsigned short *)(viewInfo + VIEW_SCENE_TARGET);
	if (*(const unsigned short *)(state + STATE_RENDER_TARGET) != scene)
	{
		char *control = state + STATE_CODE_IMAGE_TARGETS + 0x57 * 12;
		if (*(const int *)(viewInfo + VIEW_SCENE_TARGET_KIND) == 2)
		{
			*(unsigned char *)control = 1;
			*(unsigned short *)(control + 2) = scene;
			*(unsigned char *)(control + 4) = 2;
			*(int *)(control + 8) = -1;
			*(void **)(state + STATE_CODE_IMAGES + 0x57 * 8) = nullptr;
			*(void **)(state + STATE_CODE_TEXTURES + 0x57 * 8) = nullptr;
		}
		else
		{
			*(void **)(state + STATE_CODE_TEXTURES + 0x57 * 8) = nullptr;
			*(void **)(state + STATE_CODE_IMAGES + 0x57 * 8) = unk_1486C3970;
			*(unsigned char *)control = 0;
			*(int *)(control + 8) = -1;
		}
	}

	SetCodeTexture(state, 0x38, ImageTexture(unk_1486EFAD8));
	SetCodeTexture(state, 0x39, ImageTexture(unk_1486EFAE0));
	SetCodeBuffer(state, 1, lights + 0x860);
	SetCodeTexture(state, 0x51, unk_14A4FE0D0 + surface);
	SetCodeTexture(state, 0x52, unk_14A4FE1E0 + surface);
	SetCodeTexture(state, 0x53, unk_14A4FE758 + surface);
	SetCodeBuffer(state, 20, lights + 0x998);
	sub_14156DE70(state);

	SetCodeBuffer(state, 3, lights + 0x8C0);
	SetCodeBuffer(state, 2, lights + 0x890);
	SetCodeBuffer(state, 4, lights + 0x830);
	SetCodeBuffer(state, 5, compute::ShadowBuffer(*(const char *const *)(viewInfo + VIEW_SHADOW_IMAGE_OWNER)));
	SetCodeTexture(state, 4, ImageTexture(*(const char *const *)(*(const char *const *)(viewInfo + VIEW_SCENE_IMAGE_OWNER) + 0x20)));
	SetCodeBuffer(state, 14, viewInfo + VIEW_CODE_BUFFER_14);

	sub_141D4A500(SAMPLER_FIXED_14);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 14, SAMPLER_FIXED_14);
	sub_141D4A500(SAMPLER_FIXED_13);
	compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 13, SAMPLER_FIXED_13);
	compute::SetSampler<Device>(state, MTL_PIXEL_SHADER, 14, SAMPLER_FIXED_14);
	compute::SetSampler<Device>(state, MTL_DOMAIN_SHADER, 14, SAMPLER_FIXED_14);
	compute::SetSampler<Device>(state, MTL_VERTEX_SHADER, 14, SAMPLER_FIXED_14);
	compute::SetSampler<Device>(state, MTL_PIXEL_SHADER, 13, SAMPLER_FIXED_13);
	compute::SetSampler<Device>(state, MTL_DOMAIN_SHADER, 13, SAMPLER_FIXED_13);
	compute::SetSampler<Device>(state, MTL_VERTEX_SHADER, 13, SAMPLER_FIXED_13);
}

// ---- exposure ---------------------------------------------------------------------------------------------------
enum
{
	VIEW_ID = 0x398,
	VIEW_EXPOSURE = 0x400,             // the view's exposure settings
	VIEW_HISTOGRAM_TARGET = 0xB0DFA,   // u16
	VIEW_TO_IMAGE = 0xB24C8,
	LIGHTS_EXPOSURES = 0x10F0,         // per view, the exposure so far: starts with a read-write view
	LIGHTS_EXPOSURE_OUT = 0x1108,      // where this frame's goes; its read-write view at +8

	EXPOSURE_VALUE = 0x1D44,           // floats; names from the PS4 build
	EXPOSURE_LINEAR = 0x1D4C,
	EXPOSURE_EV_COMPENSATION = 0x1D50,
	EXPOSURE_EV_MIN = 0x1D54,
	EXPOSURE_EV_MAX = 0x1D58,
	EXPOSURE_EYE_WEIGHT = 0x1D5C,
	EXPOSURE_ADAPT = 0x1D60,           // a byte
};

template <typename Device>
inline void AdaptExposure(char *state, const char *viewInfo)
{
	const auto Lights = [&] { return *(const char *const *)(viewInfo + VIEW_LIGHT_DATA); };
	const unsigned int which = viewInfo[VIEW_TO_IMAGE] ? 2 : *(const unsigned int *)(viewInfo + VIEW_ID);
	void *const *exposure = *(void *const *const *)(Lights() + LIGHTS_EXPOSURES + which * 8ull);
	Device::BeginShared(*exposure);
	const char *settings = *(const char *const *)(viewInfo + VIEW_EXPOSURE);
	const auto Setting = [&](unsigned int offset) { return *(const float *)(settings + offset); };
	compute::SetConstant(state, 0x33, Setting(EXPOSURE_EV_MIN), Setting(EXPOSURE_EV_MAX), Setting(EXPOSURE_EV_COMPENSATION), Setting(EXPOSURE_EYE_WEIGHT));
	compute::SetConstant(state, 0x34, Setting(EXPOSURE_VALUE), Setting(EXPOSURE_LINEAR), settings[EXPOSURE_ADAPT] ? 1.0f : 0.0f,
		(float)((int)((Lights() - unk_14A503FA0) / FRONTEND_BUFFER_STRIDE) + 1));
	RB_SetRenderTarget(state, 0);
	const unsigned short histogram = *(const unsigned short *)(viewInfo + VIEW_HISTOGRAM_TARGET);
	Device::SetReadWriteView(state, 0, &compute::PartsOf(state, histogram)->rwTextures[RT_COLOR0]);
	Device::SetReadWriteView(state, 1, exposure);
	Device::SetReadWriteView(state, 2, (void *const *)(*(const char *const *)(Lights() + LIGHTS_EXPOSURE_OUT) + 8));
	compute::SetShader<Device>(state, &unk_1486F0AF8->variants[0]);
	R_SetupComputeShaderArgs(state);
	sub_141DED7F0(state, 1, 1, 1);
	Device::SetReadWriteView(state, 0, nullptr);
	Device::SetReadWriteView(state, 1, nullptr);  // the third stays (B0127)
	Device::EndShared(*exposure);
}
}
