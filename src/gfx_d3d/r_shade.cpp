// Shaders and vertex declarations for a draw. Source path from the PS4 builds (gfx_d3d/r_shade.cpp holds their
// R_UpdateVertexDecl and R_SetShaderPipeline).

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"
#include "qcommon/qcommon.h"

// 141DE9B10  gfx_d3d/r_shade.cpp
// Sets the input layout for the vertex type being drawn, from the pipeline's vertex declaration, when it differs
// from the one last set (none when the pipeline has no declaration). A declaration with no layout for the vertex
// type is an error (ERR_DROP) naming the vertex type, the vertex shader and the material; the null layout has
// been set by then. Name: the PS4 builds have R_UpdateVertexDecl(GfxCmdBufState*) in this file, and the message
// is that function's in the engine's earlier games.
void R_UpdateVertexDecl(char *state)
{
	const char *pipeline = *(const char **)(state + STATE_PIPELINE);
	const char *decl = *(const char *const *)(pipeline + PIPELINE_VERTEX_DECL);
	void *layout = nullptr;
	if (decl)
		layout = *(void *const *)(decl + VERTEX_DECL_LAYOUTS + (long long)*(int *)(state + STATE_VERTEX_TYPE) * 8);
	if (*(void **)(state + STATE_INPUT_LAYOUT) != layout)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetInputLayout, layout);
		*(void **)(state + STATE_INPUT_LAYOUT) = layout;
		decl = *(const char *const *)(pipeline + PIPELINE_VERTEX_DECL);
	}
	if (!decl)
		return;
	const long long vertexType = *(int *)(state + STATE_VERTEX_TYPE);
	if (*(void *const *)(decl + VERTEX_DECL_LAYOUTS + vertexType * 8))
		return;
	const char *const *shader = *(int *)(pipeline + PIPELINE_TYPE) == 2
		? *(const char *const *const *)(pipeline + PIPELINE_TESSELLATED_VERTEX_SHADER)
		: *(const char *const *const *)(pipeline + PIPELINE_VERTEX_SHADER);
	const char *const *material = *(const char *const *const *)(state + STATE_MATERIAL);
	Com_Error_("", 0, ERR_DROP,
		"Vertex type %i ('%s') doesn't have the information used by shader %s in material '%s'\n", (int)vertexType,
		unk_142ECCA30[vertexType], *shader, *material);
}

static void *Device(char *state)
{
	return *(void **)(state + STATE_DEVICE);
}

// The constant buffer the material has for this pipeline variant and the technique being drawn, `which` 16-byte
// steps into the technique's entry (0 domain, 1 vertex, 2 pixel).
static const char *MaterialConstants(const char *state, const char *pipeline, unsigned int which)
{
	const char *material = *(const char *const *)(state + STATE_MATERIAL);
	if (!material)
		return nullptr;
	const unsigned long long index = *(const unsigned char *)(pipeline + PIPELINE_CONSTANTS_VARIANT)
		+ (unsigned long long)*(const unsigned char *)(state + STATE_TECHNIQUE_TYPE) * 6;
	return *(const char *const *)(material + MATERIAL_CONSTANTS + which * 16 + index * 8);
}

// Binds the material's constant buffers for the pipeline's shaders: vertex, then domain for the tessellated
// pipelines, then pixel, each to the slot the buffer names. Nothing without a material.
static void SetMaterialConstants(char *state, const char *pipeline, bool tessellated)
{
	const char *constants = MaterialConstants(state, pipeline, 1);
	if (constants)
		ComCall<void>(Device(state), CTX_VSSetConstantBuffers, *(const unsigned int *)(constants + MATERIAL_CONSTANTS_SLOT),
			1u, constants);
	if (tessellated)
	{
		constants = MaterialConstants(state, pipeline, 0);
		if (constants)
			ComCall<void>(Device(state), CTX_DSSetConstantBuffers,
				*(const unsigned int *)(constants + MATERIAL_CONSTANTS_SLOT), 1u, constants);
	}
	constants = MaterialConstants(state, pipeline, 2);
	if (constants)
		ComCall<void>(Device(state), CTX_PSSetConstantBuffers, *(const unsigned int *)(constants + MATERIAL_CONSTANTS_SLOT),
			1u, constants);
}

static void *ShaderObject(const char *shader)
{
	return shader ? *(void *const *)(shader + SHADER_OBJECT) : nullptr;
}

// Sets one stage's shader when the pipeline's differs from the state's, and marks it changed. The vertex shader
// of the pipelines that carry a topology sets that first.
static void SetStage(char *state, const char *pipeline, unsigned int pipelineOffset, unsigned int stage,
	D3D11ContextSlot method, bool withTopology)
{
	const char *shader = *(const char *const *)(pipeline + pipelineOffset);
	const char **current = (const char **)(state + STATE_PIXEL_SHADER) + stage;
	if (*current == shader)
		return;
	*current = shader;
	*(state + STATE_SHADER_CHANGED + stage) = 1;
	if (withTopology)
		ComCall<void>(Device(state), CTX_IASetPrimitiveTopology, *(const unsigned int *)(pipeline + PIPELINE_TOPOLOGY));
	ComCall<void>(Device(state), method, ShaderObject(*current), (void *)nullptr, 0u);
}

enum
{
	STAGE_PIXEL,
	STAGE_VERTEX,
	STAGE_GEOMETRY,
	STAGE_TESS_VERTEX,
	STAGE_HULL,
	STAGE_DOMAIN,
};

static void ForgetStage(char *state, unsigned int stage)
{
	((const char **)(state + STATE_PIXEL_SHADER))[stage] = nullptr;
}

// 141DE9360  gfx_d3d/r_shade.cpp
// Makes a shader pipeline current: the material's constant buffers for it, then each of its shaders that differs
// from what the state last set, in an order that depends on the pipeline's type.
//   1  vertex + pixel
//   2  tessellated: its own vertex shader, hull, domain, pixel
//   3  tessellated with a geometry shader
//   4  vertex + geometry + pixel
// The vertex shader's change also sets the primitive topology (not for type 4). A stage the pipeline has no shader
// for is only forgotten in the state, not unset on the device (B0060); the exception is the hull and domain
// shaders, unset when a type 1 or 4 pipeline follows one of another type. Any other type is an error (ERR_DROP).
void R_SetShaderPipeline(char *state, const char *pipeline)
{
	const int type = *(const int *)(pipeline + PIPELINE_TYPE);
	if (type == 2 || type == 3)
	{
		SetMaterialConstants(state, pipeline, true);
		ForgetStage(state, STAGE_VERTEX);
		if (type == 2)
			ForgetStage(state, STAGE_GEOMETRY);
		SetStage(state, pipeline, PIPELINE_TESSELLATED_VERTEX_SHADER, STAGE_TESS_VERTEX, CTX_VSSetShader, true);
		SetStage(state, pipeline, PIPELINE_HULL_SHADER, STAGE_HULL, CTX_HSSetShader, false);
		SetStage(state, pipeline, PIPELINE_DOMAIN_SHADER, STAGE_DOMAIN, CTX_DSSetShader, false);
		SetStage(state, pipeline, PIPELINE_PIXEL_SHADER, STAGE_PIXEL, CTX_PSSetShader, false);
		if (type == 3)
			SetStage(state, pipeline, PIPELINE_GEOMETRY_SHADER, STAGE_GEOMETRY, CTX_GSSetShader, false);
		if (*(int *)(state + STATE_PIPELINE_TYPE) != type)
			*(int *)(state + STATE_PIPELINE_TYPE) = type;
		return;
	}
	if (type != 1 && type != 4)
	{
		Com_Error_("", 0, ERR_DROP, "Unsupported shader pipeline, please check for linker errors.\n");
		return;
	}
	SetMaterialConstants(state, pipeline, false);
	ForgetStage(state, STAGE_TESS_VERTEX);
	ForgetStage(state, STAGE_HULL);
	ForgetStage(state, STAGE_DOMAIN);
	if (type == 1)
		ForgetStage(state, STAGE_GEOMETRY);
	else
		SetStage(state, pipeline, PIPELINE_GEOMETRY_SHADER, STAGE_GEOMETRY, CTX_GSSetShader, false);
	SetStage(state, pipeline, PIPELINE_VERTEX_SHADER, STAGE_VERTEX, CTX_VSSetShader, type == 1);
	SetStage(state, pipeline, PIPELINE_PIXEL_SHADER, STAGE_PIXEL, CTX_PSSetShader, false);
	if (*(int *)(state + STATE_PIPELINE_TYPE) != type)
	{
		*(int *)(state + STATE_PIPELINE_TYPE) = type;
		void *device = Device(state);
		ComCall<void>(device, CTX_HSSetShader, (void *)nullptr, (void *)nullptr, 0u);
		ComCall<void>(device, CTX_DSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	}
}

// Sets one sampler slot of one shader type to a sampler state, making the state first if this is its first use.
// Shader types without samplers are passed over.
static void SetShaderSampler(void *device, unsigned int shader, unsigned int dest, unsigned short samplerState)
{
	D3D11ContextSlot slot;
	if (shader == MTL_PIXEL_SHADER)
		slot = CTX_PSSetSamplers;
	else if (shader == MTL_VERTEX_SHADER)
		slot = CTX_VSSetSamplers;
	else if (shader == MTL_DOMAIN_SHADER)
		slot = CTX_DSSetSamplers;
	else if (shader == MTL_COMPUTE_SHADER)
		slot = CTX_CSSetSamplers;
	else
		return;
	sub_141D4A500(samplerState);
	ComCall<void>(device, slot, dest, 1u, &dx_samplerStates[samplerState]);
}

// 141DE8E10  gfx_d3d/r_shade.cpp
// Sets a shader pipeline's arguments, which come sorted by type: the material's textures, the material's
// samplers, code constants, code textures, code buffers. A material texture or sampler is found by its name hash;
// one that is not there is not noticed (B0066). A code buffer nobody has set is an error (code 2).
// Name: the PS4 builds' R_DrawQuadMesh calls R_SetupDrawMethodArgs(state, drawMethod) where the exe calls this
// with the draw method's argument count and arguments.
void R_SetupDrawMethodArgs(char *state, int argCount, const MaterialShaderArgument *arg)
{
	if (!argCount)
		return;
	const char *material = *(const char **)(state + STATE_MATERIAL);

	while (arg->type == MTL_ARG_MATERIAL_TEXTURE)
	{
		const int count = *(const unsigned char *)(material + MATERIAL_TEXTURE_COUNT);
		const char *entry = *(const char *const *)(material + MATERIAL_TEXTURES);
		for (int i = 0; i < count; ++i, entry += MATERIAL_TEXTURE_SIZE)
		{
			if (*(const unsigned int *)(entry + MATERIAL_TEXTURE_NAME_HASH) == arg->value)
				break;
		}
		const char *image = *(const char *const *)(entry + MATERIAL_TEXTURE_IMAGE);
		if (*(const unsigned char *)(entry + MATERIAL_TEXTURE_REPLACEABLE)
			&& *(const int *)(*(const char **)(state + STATE_BACKEND_DATA) + BACKEND_DATA_REPLACE_TEXTURES) != 0)
			image = unk_1486EFA98;
		const char *texture =
			image + (*(const unsigned char *)(image + IMAGE_USES_SECOND_TEXTURE) ? IMAGE_SECOND_TEXTURE : IMAGE_TEXTURE);
		R_SetShaderTexture(state, (MaterialShaderType)arg->shader, arg->dest, texture);
		++arg;
		if (!--argCount)
			return;
	}

	while (arg->type == MTL_ARG_MATERIAL_SAMPLER)
	{
		const unsigned int shader = arg->shader;
		const int count = *(const unsigned char *)(material + MATERIAL_SAMPLER_COUNT);
		const char *entry = *(const char *const *)(material + MATERIAL_SAMPLERS);
		for (int i = 0; i < count; ++i, entry += 8)
		{
			if (*(const unsigned int *)entry == arg->value)
				break;
		}
		const unsigned short samplerState = *(const unsigned short *)(entry + 4) & SAMPLER_STATE_MASK;
		SetShaderSampler(*(void **)(state + STATE_DEVICE), shader, arg->dest, samplerState);
		++arg;
		if (!--argCount)
			return;
	}

	while (arg->type == MTL_ARG_CODE_CONSTANT)
	{
		R_SetShaderConstantFromCode(state, arg);
		++arg;
		if (!--argCount)
			return;
	}

	while (arg->type == MTL_ARG_CODE_TEXTURE)
	{
		R_SetShaderTextureFromCode(state, (MaterialShaderType)arg->shader, arg->dest, arg->value);
		++arg;
		if (!--argCount)
			return;
	}

	while (arg->type == MTL_ARG_CODE_BUFFER)
	{
		const unsigned int index = arg->value;
		const void *buffer = *(const void **)(state + STATE_CODE_BUFFERS + (unsigned long long)index * 8);
		if (buffer)
		{
			R_SetBuffer(state, (MaterialShaderType)arg->shader, arg->dest, buffer);
		}
		else
		{
			const char *const *currentMaterial = *(const char *const *const *)(state + STATE_MATERIAL);
			const char *const *technique = *(const char *const *const *)(state + STATE_TECHNIQUE);
			Com_Error_("", 0, ERR_SERVERDISCONNECT, "Code buffer %d not setup for material \"%s\", tech \"%s\"\n", index,
				*currentMaterial, *technique);
		}
		++arg;
		if (!--argCount)
			return;
	}
}

