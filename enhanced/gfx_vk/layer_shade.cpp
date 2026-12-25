// Shaders, their arguments, constants and samplers, on Vulkan: the functions of r_shade.cpp, r_state_utils.cpp,
// r_constantbuffers.cpp and r_init.cpp that call the device (layer.h).

#include "layer.h"
#include "layer_latch.h"

#include <string.h>

#include "gfx_d3d/r_dvars.h"
#include "qcommon/qcommon.h"
#include "universal/dvar.h"

// The constant buffers' sizes: gfx_d3d/r_init.cpp's table
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

namespace gfxvk
{
// ---- constants -----------------------------------------------------------------------------------------------
// The engine's twelve constant buffers are written here for the draw about to be made: into the frame's upload space, with
// the slots they are bound to pointed at the new copy. The memory is only good for the frame, so a buffer that didn't change
// is still written once in each.
static void FlushConstants(char *state)
{
	GfxContext *context = Context(state);
	if (!context)
		return;
	for (unsigned int i = 0; i < CONSTANT_BUFFER_COUNT; i++)
	{
		char *dirty = state + STATE_CONSTANT_DIRTY + i;
		// P0106: the gun and the world may have the same constants, but only the world's copy is turned
		const bool latched = i == SCENE_CONSTANTS && LateLatch_Applies(state);
		if (!*dirty && (!context->shared[i].frame || context->shared[i].frame == gfxVk.frameNumber) && context->shared[i].latched == latched)
			continue;
		const void *data = STATE_FIELD(state, STATE_CONSTANT_DATA + i * 8);
		if (!context->WriteSharedConstants(i, data, s_constantBufferSize[i]))
			continue;
		*dirty = 0;
		context->shared[i].latched = latched;
		if (latched)
			LateLatch_Note(context, data);
	}
}

void R_FlushConstantBuffers(char *state)
{
	FlushConstants(state);
}

void sub_141DF1D00(char *state)
{
	FlushConstants(state);
}

void R_SetConstantBuffer(char *state, unsigned int slot, const void *buffer)
{
	GfxContext *context = Context(state);
	if (!context)
		return;
	GfxBufferObject *object = GfxObject_As<GfxBufferObject>(*(void *const *)buffer);
	for (u32 stage = 0; stage < GFXVK_STAGES; stage++)
		context->SetConstantBuffer((GfxVkStage)stage, slot, object);
}

void sub_141DAB1C0(void *device)
{
	static const GfxVkStage stages[] = {GFXVK_VS, GFXVK_DS, GFXVK_PS, GFXVK_GS, GFXVK_CS};
	GfxContext *context = GfxObject_As<GfxContext>(device);
	if (!context)
		return;
	for (unsigned int i = 0; i < CONSTANT_BUFFER_COUNT; i++)
	{
		GfxBufferObject *buffer = GfxObject_As<GfxBufferObject>(dx_constantBuffers[i]);
		if (buffer)
			buffer->constantSlot = (int)i;  // from now on its contents are each context's own
		for (GfxVkStage stage : stages)
			context->SetConstantBuffer(stage, i, buffer);
	}
}

// ---- samplers ------------------------------------------------------------------------------------------------
enum
{
	SAMPLER_SLOTS = 16,
};

static void DefaultSamplers(void *device, GfxVkStage stage)
{
	gfxvk::sub_141D4A500(SAMPLER_STATE_DEFAULT);
	GfxContext *context = GfxObject_As<GfxContext>(device);
	if (!context)
		return;
	context->SetSampler(stage, 0, GfxObject_As<GfxSamplerObject>(dx_samplerStates[SAMPLER_STATE_DEFAULT]));
	for (unsigned int slot = 1; slot < SAMPLER_SLOTS; slot++)
		context->SetSampler(stage, slot, nullptr);
}

void sub_141DF0B10(void *device)
{
	DefaultSamplers(device, GFXVK_PS);
}

void sub_141DF0BB0(void *device)
{
	DefaultSamplers(device, GFXVK_VS);
}

void sub_141DF0C50(void *device)
{
	DefaultSamplers(device, GFXVK_DS);
}

void sub_141DF1F00(void *device)
{
	DefaultSamplers(device, GFXVK_CS);
}

// Makes the sampler for one of the game's sampler-state values the first time it is used, from the value's bits.
void sub_141D4A500(unsigned short samplerState)
{
	void **made = &dx_samplerStates[samplerState];
	if (*made)
		return;
	static const u8 anisotropies[3][4] = {{2, 2, 2, 2}, {2, 4, 8, 16}, {16, 16, 16, 16}};  // by quality, for filters 3-6
	static const VkSamplerAddressMode addresses[4] = {VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT};
	const unsigned int bits = samplerState, filter = bits & 7;
	int quality = Dvar_GetInt(r_texFilterQuality);
	quality = quality < 0 ? 0 : quality > 2 ? 2 : quality;  // P0074
	VkSamplerCreateInfo info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	info.magFilter = info.minFilter = filter >= 2 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	info.mipmapMode = filter >= 2 || (bits & 0x10) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
	info.addressModeU = addresses[bits >> 5 & 3];
	info.addressModeV = addresses[bits >> 7 & 3];
	info.addressModeW = addresses[bits >> 9 & 3];
	if (filter >= 3 && filter <= 6 && gfxVk.enabled.samplerAnisotropy)
	{
		info.anisotropyEnable = VK_TRUE;
		info.maxAnisotropy = anisotropies[quality][filter - 3];
		if (info.maxAnisotropy > gfxVk.properties.limits.maxSamplerAnisotropy)
			info.maxAnisotropy = gfxVk.properties.limits.maxSamplerAnisotropy;
	}
	info.compareEnable = filter == 7;
	info.compareOp = VK_COMPARE_OP_GREATER;  // the depth buffer is reversed
	info.maxLod = bits & 0x18 ? VK_LOD_CLAMP_NONE : 0.0f;
	info.borderColor = bits >> 11 & 1 ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	*made = GfxSamplerObject_Create(&info);
}

// ---- shaders -------------------------------------------------------------------------------------------------
void R_UpdateVertexDecl(char *state)
{
	const char *pipeline = *(const char **)(state + STATE_PIPELINE);
	const char *decl = *(const char *const *)(pipeline + PIPELINE_VERTEX_DECL);
	const long long vertexType = *(int *)(state + STATE_VERTEX_TYPE);
	void *layout = decl ? *(void *const *)(decl + VERTEX_DECL_LAYOUTS + vertexType * 8) : nullptr;
	if (STATE_FIELD(state, STATE_INPUT_LAYOUT) != layout)
	{
		STATE_FIELD(state, STATE_INPUT_LAYOUT) = layout;
		if (GfxContext *context = Context(state))
			context->SetVertexLayout(GfxObject_As<GfxVertexLayoutObject>(layout));
	}
	if (!decl || layout)
		return;
	const char *const *shader = *(const char *const *const *)(pipeline
		+ (*(const int *)(pipeline + PIPELINE_TYPE) == 2 ? PIPELINE_TESSELLATED_VERTEX_SHADER : PIPELINE_VERTEX_SHADER));
	const char *const *material = *(const char *const *const *)(state + STATE_MATERIAL);
	Com_Error_("", 0, ERR_DROP,
		"Vertex type %i ('%s') doesn't have the information used by shader %s in material '%s'\n", (int)vertexType,
		unk_142ECCA30[vertexType], *shader, *material);
}

// The material's constant buffer for one stage of the pipeline: `which` is 0 domain, 1 vertex, 2 pixel.
static void SetMaterialConstants(char *state, GfxContext *context, const char *pipeline, unsigned int which, GfxVkStage stage)
{
	const char *material = *(const char *const *)(state + STATE_MATERIAL);
	if (!material)
		return;
	const unsigned long long index = *(const unsigned char *)(pipeline + PIPELINE_CONSTANTS_VARIANT)
		+ (unsigned long long)*(const unsigned char *)(state + STATE_TECHNIQUE_TYPE) * 6;
	const char *constants = *(const char *const *)(material + MATERIAL_CONSTANTS + which * 16 + index * 8);
	if (constants && context)
		context->SetConstantBuffer(stage, *(const unsigned int *)(constants + MATERIAL_CONSTANTS_SLOT),
			GfxObject_As<GfxBufferObject>(*(void *const *)constants));
}

static VkPrimitiveTopology Topology(unsigned int d3d)
{
	switch (d3d)
	{
	case 1:
		return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
	case 2:
		return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
	case 3:
		return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
	case 5:
		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
	default:
		return d3d > 32 ? VK_PRIMITIVE_TOPOLOGY_PATCH_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	}
}

// The state's records of the shaders, from STATE_PIXEL_SHADER on, and the bytes that mark each one changed.
enum
{
	STAGE_PIXEL,
	STAGE_VERTEX,
	STAGE_GEOMETRY,
	STAGE_TESS_VERTEX,
	STAGE_HULL,
	STAGE_DOMAIN,
};

static const char **Record(char *state, unsigned int stage)
{
	return (const char **)(state + STATE_PIXEL_SHADER) + stage;
}

static void SetStage(char *state, GfxContext *context, const char *pipeline, unsigned int pipelineOffset, unsigned int stage,
	GfxVkStage deviceStage, bool withTopology)
{
	const char *shader = *(const char *const *)(pipeline + pipelineOffset);
	if (*Record(state, stage) == shader)
		return;
	*Record(state, stage) = shader;
	state[STATE_SHADER_CHANGED + stage] = 1;
	if (!context)
		return;
	if (withTopology)
		context->device.SetTopology(Topology(*(const unsigned int *)(pipeline + PIPELINE_TOPOLOGY)));
	context->SetShader(deviceStage, shader ? GfxObject_As<GfxShaderObject>(*(void *const *)(shader + SHADER_OBJECT)) : nullptr);
}

// P0069: a pipeline without a geometry shader takes the last one off the device too, not only out of the state's record.
static void UnsetGeometry(char *state, GfxContext *context)
{
	if (!*Record(state, STAGE_GEOMETRY))
		return;
	*Record(state, STAGE_GEOMETRY) = nullptr;
	if (context)
		context->SetShader(GFXVK_GS, nullptr);
}

void R_SetShaderPipeline(char *state, const char *pipeline)
{
	const int type = *(const int *)(pipeline + PIPELINE_TYPE);
	GfxContext *context = Context(state);
	if (type == 2 || type == 3)
	{
		SetMaterialConstants(state, context, pipeline, 1, GFXVK_VS);
		SetMaterialConstants(state, context, pipeline, 0, GFXVK_DS);
		SetMaterialConstants(state, context, pipeline, 2, GFXVK_PS);
		*Record(state, STAGE_VERTEX) = nullptr;
		if (type == 2)
			UnsetGeometry(state, context);
		SetStage(state, context, pipeline, PIPELINE_TESSELLATED_VERTEX_SHADER, STAGE_TESS_VERTEX, GFXVK_VS, true);
		SetStage(state, context, pipeline, PIPELINE_HULL_SHADER, STAGE_HULL, GFXVK_HS, false);
		SetStage(state, context, pipeline, PIPELINE_DOMAIN_SHADER, STAGE_DOMAIN, GFXVK_DS, false);
		SetStage(state, context, pipeline, PIPELINE_PIXEL_SHADER, STAGE_PIXEL, GFXVK_PS, false);
		if (type == 3)
			SetStage(state, context, pipeline, PIPELINE_GEOMETRY_SHADER, STAGE_GEOMETRY, GFXVK_GS, false);
		*(int *)(state + STATE_PIPELINE_TYPE) = type;
		return;
	}
	if (type != 1 && type != 4)
	{
		Com_Error_("", 0, ERR_DROP, "Unsupported shader pipeline, please check for linker errors.\n");
		return;
	}
	SetMaterialConstants(state, context, pipeline, 1, GFXVK_VS);
	SetMaterialConstants(state, context, pipeline, 2, GFXVK_PS);
	*Record(state, STAGE_TESS_VERTEX) = nullptr;
	*Record(state, STAGE_HULL) = nullptr;
	*Record(state, STAGE_DOMAIN) = nullptr;
	if (type == 1)
		UnsetGeometry(state, context);
	else
		SetStage(state, context, pipeline, PIPELINE_GEOMETRY_SHADER, STAGE_GEOMETRY, GFXVK_GS, false);
	SetStage(state, context, pipeline, PIPELINE_VERTEX_SHADER, STAGE_VERTEX, GFXVK_VS, type == 1);
	SetStage(state, context, pipeline, PIPELINE_PIXEL_SHADER, STAGE_PIXEL, GFXVK_PS, false);
	if (*(int *)(state + STATE_PIPELINE_TYPE) != type)
	{
		*(int *)(state + STATE_PIPELINE_TYPE) = type;
		if (context)
		{
			context->SetShader(GFXVK_HS, nullptr);
			context->SetShader(GFXVK_DS, nullptr);
		}
	}
}

// P0077: a texture or sampler the material doesn't have is left out, instead of reading past its table.
static void SetMaterialTexture(char *state, const char *material, const MaterialShaderArgument *arg)
{
	const char *entry = *(const char *const *)(material + MATERIAL_TEXTURES);
	for (int left = *(const unsigned char *)(material + MATERIAL_TEXTURE_COUNT); left; --left, entry += MATERIAL_TEXTURE_SIZE)
	{
		if (*(const unsigned int *)(entry + MATERIAL_TEXTURE_NAME_HASH) != arg->value)
			continue;
		const char *image = *(const char *const *)(entry + MATERIAL_TEXTURE_IMAGE);
		if (entry[MATERIAL_TEXTURE_REPLACEABLE]
			&& *(const int *)(*(const char **)(state + STATE_BACKEND_DATA) + BACKEND_DATA_REPLACE_TEXTURES) != 0)
			image = unk_1486EFA98;
		gfxvk::R_SetShaderTexture(state, (MaterialShaderType)arg->shader, arg->dest,
			image + (image[IMAGE_USES_SECOND_TEXTURE] ? IMAGE_SECOND_TEXTURE : IMAGE_TEXTURE));
		return;
	}
}

static void SetMaterialSampler(char *state, const char *material, const MaterialShaderArgument *arg)
{
	const char *entry = *(const char *const *)(material + MATERIAL_SAMPLERS);
	for (int left = *(const unsigned char *)(material + MATERIAL_SAMPLER_COUNT); left; --left, entry += 8)
	{
		if (*(const unsigned int *)entry != arg->value)
			continue;
		GfxVkStage stage;
		if (!StageOf(arg->shader, &stage))
			return;
		const unsigned short samplerState = *(const unsigned short *)(entry + 4) & SAMPLER_STATE_MASK;
		gfxvk::sub_141D4A500(samplerState);
		if (GfxContext *context = Context(state))
			context->SetSampler(stage, arg->dest, GfxObject_As<GfxSamplerObject>(dx_samplerStates[samplerState]));
		return;
	}
}

static void SetCodeBuffer(char *state, const MaterialShaderArgument *arg)
{
	const void *buffer = *(const void **)(state + STATE_CODE_BUFFERS + (unsigned long long)arg->value * 8);
	if (buffer)
	{
		gfxvk::R_SetBuffer(state, (MaterialShaderType)arg->shader, arg->dest, buffer);
		return;
	}
	const char *const *material = *(const char *const *const *)(state + STATE_MATERIAL);
	const char *const *technique = *(const char *const *const *)(state + STATE_TECHNIQUE);
	Com_Error_("", 0, ERR_SERVERDISCONNECT, "Code buffer %d not setup for material \"%s\", tech \"%s\"\n", arg->value, *material,
		*technique);
}

void R_SetupDrawMethodArgs(char *state, int argCount, const MaterialShaderArgument *arg)
{
	const char *material = *(const char **)(state + STATE_MATERIAL);
	// the arguments come sorted by type; like the original, one out of order ends them
	unsigned int type = MTL_ARG_MATERIAL_TEXTURE;
	for (; argCount; --argCount, ++arg)
	{
		if (arg->type < type)
			return;
		type = arg->type;
		switch (type)
		{
		case MTL_ARG_MATERIAL_TEXTURE:
			SetMaterialTexture(state, material, arg);
			break;
		case MTL_ARG_MATERIAL_SAMPLER:
			SetMaterialSampler(state, material, arg);
			break;
		case MTL_ARG_CODE_CONSTANT:
			R_SetShaderConstantFromCode(state, arg);
			break;
		case MTL_ARG_CODE_TEXTURE:
			R_SetShaderTextureFromCode(state, (MaterialShaderType)arg->shader, arg->dest, arg->value);
			break;
		case MTL_ARG_CODE_BUFFER:
			SetCodeBuffer(state, arg);
			break;
		default:
			return;
		}
	}
}

void SetupTechniqueDraw(char *state)
{
	const char *technique = *(const char **)(state + STATE_TECHNIQUE);
	const char *drawMethod = technique + TECHNIQUE_DRAW_METHODS
		+ (unsigned long long)*(unsigned char *)(state + STATE_DRAW_METHOD_TYPE) * TECHNIQUE_DRAW_METHOD_SIZE;
	*(const char **)(state + STATE_PIPELINE) = drawMethod;
	const char *stateMap = *(const char *const *)(technique + TECHNIQUE_STATE_MAP);
	gfxvk::R_SetStateInternal(state, *(void *const *)(stateMap + STATE_MAP_BLEND_STATE),
		*(void *const *)(stateMap + STATE_MAP_DEPTH_STENCIL_STATE), *(void *const *)(stateMap + STATE_MAP_RASTERIZER_STATE),
		*(const unsigned char *)(stateMap + STATE_MAP_STENCIL_REF));
	gfxvk::R_SetShaderPipeline(state, drawMethod);
	gfxvk::R_SetupDrawMethodArgs(state, *(const unsigned char *)(drawMethod + PIPELINE_ARGUMENT_COUNT),
		*(const MaterialShaderArgument *const *)(drawMethod + PIPELINE_ARGUMENTS));
	gfxvk::R_UpdateVertexDecl(state);
}
}
