// gfx_d3d/rb_postfx_bodies.h (reconstructed): the bodies of rb_postfx.cpp's functions, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include <math.h>
#include <string.h>

#include "gfx_d3d/r_dvars.h"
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

// ---- colour grading ---------------------------------------------------------------------------------------------
// The view's film settings (its post effects + 0x24); names from the PS4 build. vkL are brightnesses in rising order, vkRGB the colours
// at them, and vkM how far a curve between two of them has its middle point.
struct GfxFilm
{
	float vkTT, vkTS;                      // colour temperature, saturation
	float vkTC[4];                         // what is multiplied with: a colour, and stops of exposure
	float vkTO[3];                         // what is added
	float vkRGB0[3], vkL0, vkM0;           // +0x24
	float vkRGB1[3], vkL1, vkM1;
	float vkRGB2[3], vkL2;                 // +0x4C the middle
	float vkRGB3[3], vkL3, vkM3;
	float vkRGB4[3], vkL4, vkM4;
	float vkRM;                            // +0x84
	unsigned short lutA, lutB, lutC, lutD;
	float lutBlendWeights[4];              // +0x90
};
static_assert(offsetof(GfxFilm, vkRM) == 0x84 && offsetof(GfxFilm, lutBlendWeights) == 0x90, "GfxFilm");

enum
{
	POSTFX_FILM = 0x24,                // of the view's post effects; names from the PS4 build
	POSTFX_LUT_INDICES = 0x18B4,       // idxLUT: four u16
	POSTFX_LUT_WEIGHTS = 0x18BC,       // mixLUT: four floats
	POSTFX_VCOLOR = 0x18CC,            // activeVCOLORGPU: four of 17 vec4 each, then one
	VCOLOR_COUNT = 4,
	VCOLOR_SIZE = 0x110,
	VCOLOR_CONSTANTS = 15,             // of the 17
	VIEW_LUT_SCRIPT_INDEX = 0xB2630,   // a short; -1: none

	WORLD_LUT_MATERIAL = 0x530,        // GfxWorld; names from the PS4 build
	WORLD_LUT_MATERIAL_ALT = 0x538,
	WORLD_LUT_BOX_COUNTS = 0x1B80,     // ints 0x10 apart: nGfxModOverVLUT, nGfxBoxOverVLUT, nGfxBoxBaseVLUT, in some order
	MATERIAL_TEXTURE_TABLE = 0x280,

	CONSTANT_FILM = 0x33,              // code constants
	CONSTANT_LUT_INDICES = 0x41,
	CONSTANT_LUT_WEIGHTS = 0x42,
	CONSTANT_VCOLOR = 0x43,
	CONSTANT_VCOLOR_MIX = 0x7F,
	SAMPLER_LUT = 0xA2,
	LUT_SIZE = 32,                     // texels along a side of each table
};

inline float Lesser(float a, float b) { return a < b ? a : b; }
inline float Greater(float a, float b) { return a > b ? a : b; }

inline float LinearFromSRGB(float x)
{
	return 0.04045f >= x ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
}

// The film settings as the shader wants them: a matrix for colour, then curves of four pairs of straight pieces
template <typename Device>
inline void SetFilmConstants(char *state, const GfxFilm *film)
{
	float matrix[4][4];
	colorTempMatrix(matrix[0], film->vkTT);
	const float kept = film->vkTS + 1.0f, grey = 1.0f - kept;
	const float luminance[3] = {grey * 0.2126f, grey * 0.7152f, grey * 0.0722f};
	// saturation[2][3] is never set. It is multiplied by the nothing in the next matrix's last row, so it matters only when what was in
	// that memory reads as an infinity or not a number, or a product with it does: then the whole matrix isn't a number (B0130)
	float saturation[4][4], colored[4][4];
	for (unsigned int row = 0; row < 3; row++)
		for (unsigned int column = 0; column < 3; column++)
			saturation[row][column] = row == column ? luminance[row] + kept : luminance[row];
	saturation[0][3] = 0.0f;
	saturation[1][3] = 0.0f;
	if (Device::FIXED)
		saturation[2][3] = 0.0f;
	saturation[3][0] = saturation[3][1] = saturation[3][2] = 0.0f;
	saturation[3][3] = 1.0f;
	MatrixMultiply44(matrix[0], saturation[0], colored[0]);
	const float exposure = powf(2.0f, film->vkTC[3]);
	float scale[4][4] = {};
	for (unsigned int i = 0; i < 3; i++)
		scale[i][i] = LinearFromSRGB(film->vkTC[i]) * exposure;
	MatrixMultiply44(colored[0], scale[0], matrix[0]);
	for (unsigned int i = 0; i < 3; i++)
		compute::SetConstant(state, CONSTANT_FILM + i, matrix[0][i], matrix[1][i], matrix[2][i], matrix[3][i] + film->vkTO[i]);

	// Nine brightnesses, each at least a little (1/8192) from the next: the five there are and one between each two
	const float gap = 1.0f / 8192.0f, l2 = film->vkL2;
	float l3 = Greater(l2 + gap, film->vkL3), l1 = Lesser(l2 - gap, film->vkL1);
	const float lZ = Greater(l2 + gap, (l3 - l2) * film->vkM3 + l2), lY = Lesser(l2 - gap, (l2 - l1) * film->vkM1 + l1);
	l3 = Greater(lZ + gap, l3);
	l1 = Lesser(lY - gap, l1);
	float l0 = Lesser(l1 - gap, film->vkL0), l4 = Greater(l3 + gap, film->vkL4);
	const float lX = Lesser(l1 - gap, (l1 - l0) * film->vkM0 + l0), lW = Greater(l3 + gap, (l4 - l3) * film->vkM4 + l3);
	l0 = Lesser(lX - gap, l0);
	l4 = Greater(lW + gap, l4);
	const float levels[9] = {l0, lX, l1, lY, l2, lZ, l3, lW, l4};
	float slopes[8], starts[8];
	for (unsigned int i = 0; i < 8; i++)
	{
		slopes[i] = 1.0f / (levels[i + 1] - levels[i]);
		starts[i] = -levels[i] * slopes[i];
	}
	for (unsigned int half = 0; half < 2; half++)
	{
		const float *slope = slopes + half * 4, *start = starts + half * 4;
		compute::SetConstant(state, CONSTANT_FILM + 3 + half * 2, slope[0], slope[1], slope[2], slope[3]);
		compute::SetConstant(state, CONSTANT_FILM + 4 + half * 2, start[0], start[1], start[2], start[3]);
	}
	// how much each piece adds to each colour
	compute::SetConstant(state, CONSTANT_FILM + 7, film->vkRGB0[0], film->vkRGB0[1], film->vkRGB0[2], film->vkRM);
	const float *colors[5] = {film->vkRGB0, film->vkRGB1, film->vkRGB2, film->vkRGB3, film->vkRGB4};
	for (unsigned int channel = 0; channel < 3; channel++)
	{
		float steps[8];
		for (unsigned int i = 0; i < 4; i++)
		{
			const float from = colors[i][channel], to = colors[i + 1][channel], middle = (to - from) * 0.5f + from;
			steps[i * 2] = middle - from;
			steps[i * 2 + 1] = to - middle;
		}
		compute::SetConstant(state, CONSTANT_FILM + 8 + channel * 2, steps[0], steps[1], steps[2], steps[3]);
		compute::SetConstant(state, CONSTANT_FILM + 9 + channel * 2, steps[4], steps[5], steps[6], steps[7]);
	}
}

inline const void *MaterialImage(const char *material)
{
	return **(const void *const *const *)(material + MATERIAL_TEXTURE_TABLE);
}

// Which four of the tables in the world's image to mix, and how much of each
inline void SetLutConstants(char *state, const char *viewInfo, unsigned short count)
{
	const auto Settings = [&] { return *(const char *const *)(viewInfo + VIEW_EXPOSURE); };
	unsigned short indices[4];
	float weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
	const int wanted = Dvar_GetInt(vc_LUT);
	if (wanted)
	{
		if (wanted < 0)
		{
			compute::SetConstant(state, CONSTANT_VCOLOR, 0.2126f, 0.7152f, 0.0722f, 0.0f);
			compute::SetConstant(state, CONSTANT_VCOLOR_MIX, 1.0f, 0.0f, 0.0f, 0.0f);
		}
		const int index = wanted < 0 ? (int)(0u - (unsigned int)wanted) : wanted;
		if (index > (int)count)
			Dvar_SetInt(vc_LUT, count, DVAR_SOURCE_INTERNAL);
		for (unsigned short &i : indices)
			i = (unsigned short)(index - 1);
	}
	else
	{
		const int *boxes = (const int *)(unk_1486EFDA0 + WORLD_LUT_BOX_COUNTS);
		if (!boxes[0] && !boxes[4] && !boxes[8])
		{
			const GfxFilm *film = (const GfxFilm *)(Settings() + POSTFX_FILM);
			indices[0] = film->lutA;
			indices[1] = indices[2] = indices[3] = film->lutB;  // not lutC and lutD: what fills the settings in (141DD8140) works out two and their weights (B0129)
			memcpy(weights, film->lutBlendWeights, sizeof(weights));
		}
		else
		{
			memcpy(indices, Settings() + POSTFX_LUT_INDICES, sizeof(indices));
			memcpy(weights, Settings() + POSTFX_LUT_WEIGHTS, sizeof(weights));
		}
		const short script = *(const short *)(viewInfo + VIEW_LUT_SCRIPT_INDEX);
		if (script >= 0)
			for (unsigned short &i : indices)
				i = (unsigned short)script;
	}
	for (unsigned short &i : indices)
		if ((int)i > (int)count - 1)
			i = (unsigned short)(count - 1);
	compute::SetConstant(state, CONSTANT_LUT_INDICES, (float)indices[0], (float)indices[1], (float)indices[2], (float)indices[3]);
	compute::SetConstant(state, CONSTANT_LUT_WEIGHTS, weights[0], weights[1], weights[2], weights[3]);
}

template <typename Device>
inline void CreateVisionLut(char *state, const char *viewInfo)
{
	const char *settings = *(const char *const *)(viewInfo + VIEW_EXPOSURE);
	const auto Copy = [&](unsigned int constant, unsigned int offset) {
		const float *from = (const float *)(settings + offset);
		compute::SetConstant(state, constant, from[0], from[1], from[2], from[3]);
	};
	for (unsigned int i = 0; i < VCOLOR_COUNT; i++)
		for (unsigned int k = 0; k < VCOLOR_CONSTANTS; k++)
			Copy(CONSTANT_VCOLOR + i * VCOLOR_CONSTANTS + k, POSTFX_VCOLOR + i * VCOLOR_SIZE + k * 16);
	Copy(CONSTANT_VCOLOR_MIX, POSTFX_VCOLOR + VCOLOR_COUNT * VCOLOR_SIZE);
	SetFilmConstants<Device>(state, (const GfxFilm *)(settings + POSTFX_FILM));

	const auto Material = [&](unsigned int offset) -> const char *& { return *(const char **)(unk_1486EFDA0 + offset); };
	if (!Material(WORLD_LUT_MATERIAL))
		Material(WORLD_LUT_MATERIAL) = unk_1486F0260;
	const unsigned short height = *(const unsigned short *)((const char *)MaterialImage(Material(WORLD_LUT_MATERIAL)) + IMAGE_HEIGHT);
	SetLutConstants(state, viewInfo, height / LUT_SIZE);

	if (Material(WORLD_LUT_MATERIAL_ALT) && Dvar_GetBool(r_bloomUseLutALT))
	{
		compute::SetSampler<Device>(state, MTL_COMPUTE_SHADER, 0, SAMPLER_LUT);
		compute::SetShader<Device>(state, &unk_1486F0AF0->variants[0]);
		compute::SetCodeSource(state, 0x0D, MaterialImage(Material(WORLD_LUT_MATERIAL)), nullptr);
		compute::SetCodeSource(state, 0x0E, MaterialImage(Material(WORLD_LUT_MATERIAL_ALT)), nullptr);
	}
	else
	{
		compute::SetShader<Device>(state, &unk_1486F0AE8->variants[0]);
		compute::SetCodeSource(state, 0x0D, MaterialImage(Material(WORLD_LUT_MATERIAL)), nullptr);
	}
	R_SetupComputeShaderArgs(state);
	Device::SetReadWriteView(state, 0, &unk_14FE33198);
	const unsigned int *group = (*(const ComputeShader *const *)(state + STATE_COMPUTE_SHADER))->groupSize;
	const unsigned int groups[3] = {(LUT_SIZE - 1 + group[0]) / group[0], (LUT_SIZE - 1 + group[1]) / group[1], (LUT_SIZE - 1 + group[2]) / group[2]};
	R_FlushConstantBuffers(state);
	Device::Dispatch(state, groups[0], groups[1], groups[2]);
	Device::SetReadWriteView(state, 0, nullptr);
}
}
