// Post effects. Source path from the PS4 builds (gfx_d3d/rb_postfx.cpp), where 141D5E360's neighbour
// RB_CreateVisionLutCS is. Only the function on the Direct3D boundary is rebuilt so far.

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"

// What sub_141D5E360 reads from the view (offsets into GfxViewInfo).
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
static void SetCodeTexture(char *state, int index, const void *texture)
{
	*(const void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(const void **)(state + STATE_CODE_TEXTURES + index * 8) = texture;
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * 12;
	*(unsigned char *)control = 0;
	*(int *)(control + 8) = -1;
}

// A code texture as part 0 of a render target.
static void SetCodeTarget(char *state, int index, unsigned short renderTarget)
{
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * 12;
	*(unsigned short *)(control + 2) = renderTarget;
	*(unsigned char *)control = 1;
	*(unsigned char *)(control + 4) = 0;
	*(int *)(control + 8) = -1;
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
}

static void SetCodeBuffer(char *state, int index, const void *buffer)
{
	*(const void **)(state + STATE_CODE_BUFFERS + index * 8) = buffer;
}

static const char *ImageTexture(const char *image)
{
	return image + IMAGE_TEXTURE;
}

// Binds a fixed sampler state to one slot of one shader stage when the state's record says it is not there.
static void SetFixedSampler(char *state, MaterialShaderType shader, D3D11ContextSlot slot, unsigned int dest,
	unsigned short samplerState)
{
	unsigned short *cached = (unsigned short *)(state + STATE_SAMPLERS + shader * 0x20 + dest * 2);
	if (*cached == samplerState)
		return;
	*cached = samplerState;
	void *device = *(void **)(state + STATE_DEVICE);
	sub_141D4A500(samplerState);
	ComCall<void>(device, slot, dest, 1u, &dx_samplerStates[samplerState]);
}

enum
{
	SAMPLER_FIXED_14 = 0xA9,  // linear, clamp
	SAMPLER_FIXED_13 = 0xA7,
	RT_FIXED_5 = 7,           // render target ids the function always reads
	RT_FIXED_6 = 8,
};

// 141D5E360  gfx_d3d/rb_postfx.cpp
// Prepares what the post-effect shaders read for a view: uploads its light buffers (141D5B530) and binds their
// constants to slot 2; points code textures at the view's textures, at render targets (the depth target, two
// fixed ones, and the scene target unless it is the one being drawn to), at effect images, and at the per-frame
// surfaces of three tables; sets the code buffers; and binds sampler states 0xA9 and 0xA7 to slots 14 and 13 of
// the compute, pixel, domain and vertex shaders. Name unknown; reached only through a pointer.
// The shadow image's pool handle is checked against the pool entry's generation, but a mismatch then reads
// through a null entry (B0074).
void sub_141D5E360(char *state, const char *viewInfo)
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
	const char *owner = *(const char *const *)(*(const char *const *)(viewInfo + VIEW_SHADOW_IMAGE_OWNER) + 0x68);
	const unsigned int handle = *(const unsigned int *)owner;
	const char *entry = unk_15489DFD0 + (unsigned long long)(handle & 0x3FFF) * 0x38;
	if (((handle >> 14) ^ *(const unsigned int *)entry) & 0xF)
		entry = nullptr;
	const void *shadow = *(const int *)(entry + 0x20) >= 3 ? (const void *)(owner + 0x60)
	                                                       : (const void *)(*(const char *const *)(owner + 0x88) + 0x10);
	SetCodeBuffer(state, 5, shadow);
	SetCodeTexture(state, 4, ImageTexture(*(const char *const *)(*(const char *const *)(viewInfo + VIEW_SCENE_IMAGE_OWNER) + 0x20)));
	SetCodeBuffer(state, 14, viewInfo + VIEW_CODE_BUFFER_14);

	sub_141D4A500(SAMPLER_FIXED_14);
	SetFixedSampler(state, MTL_COMPUTE_SHADER, CTX_CSSetSamplers, 14, SAMPLER_FIXED_14);
	sub_141D4A500(SAMPLER_FIXED_13);
	SetFixedSampler(state, MTL_COMPUTE_SHADER, CTX_CSSetSamplers, 13, SAMPLER_FIXED_13);
	SetFixedSampler(state, MTL_PIXEL_SHADER, CTX_PSSetSamplers, 14, SAMPLER_FIXED_14);
	SetFixedSampler(state, MTL_DOMAIN_SHADER, CTX_DSSetSamplers, 14, SAMPLER_FIXED_14);
	SetFixedSampler(state, MTL_VERTEX_SHADER, CTX_VSSetSamplers, 14, SAMPLER_FIXED_14);
	SetFixedSampler(state, MTL_PIXEL_SHADER, CTX_PSSetSamplers, 13, SAMPLER_FIXED_13);
	SetFixedSampler(state, MTL_DOMAIN_SHADER, CTX_DSSetSamplers, 13, SAMPLER_FIXED_13);
	SetFixedSampler(state, MTL_VERTEX_SHADER, CTX_VSSetSamplers, 13, SAMPLER_FIXED_13);
}
