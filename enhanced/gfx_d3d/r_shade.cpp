// Shaders and vertex declarations for a draw. Source path from the PS4 builds (gfx_d3d/r_shade.cpp holds their
// R_UpdateVertexDecl and R_SetShaderPipeline).

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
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

// P0069 (B0060): a pipeline with no geometry shader unbinds one the state last bound, instead of only forgetting
// the state's record of it while the device keeps drawing with it.
static void UnsetStage(char *state, unsigned int stage, D3D11ContextSlot method)
{
	const char **current = (const char **)(state + STATE_PIXEL_SHADER) + stage;
	if (*current != nullptr)
	{
		*current = nullptr;
		ComCall<void>(Device(state), method, (void *)nullptr, (void *)nullptr, 0u);
	}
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
			UnsetStage(state, STAGE_GEOMETRY, CTX_GSSetShader);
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
		UnsetStage(state, STAGE_GEOMETRY, CTX_GSSetShader);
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

// 141DE8AF0  gfx_d3d/r_shade.cpp
// Copies a code constant into a constant buffer when the buffer does not already hold this version of it. Each
// 4-byte slot of a constant buffer remembers what was last put there (the argument's code constant, row and count,
// and the constant's version); only a change is copied, and marks the buffer dirty. A matrix (code constants from
// 0xD5) takes `count` rows: the slots after the first are forgotten. A count of 0 runs the forgetting loop round
// the whole 32-bit range (B0071).
void R_SetShaderConstantFromCode(char *state, const MaterialShaderArgument *arg)
{
	const char *bytes = (const char *)arg;
	const unsigned short offset = arg->dest;
	unsigned long long *cache =
		*(unsigned long long **)(state + STATE_CONSTANT_BUFFER_CACHE + *(const unsigned short *)(bytes + 6) * 8ull)
		+ (offset >> 2);
	const unsigned short code = *(const unsigned short *)(bytes + 8);
	const unsigned long long key = (unsigned long long)*(const unsigned int *)(bytes + 8) << 32;
	if (code < CODE_CONSTANT_FIRST_MATRIX)
	{
		const unsigned long long version =
			*(const unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + code * 2ull) | key;
		if (*cache == version)
			return;
		*cache = version;
		const unsigned short buffer = *(const unsigned short *)(bytes + 6);
		const unsigned long long *from = (const unsigned long long *)(state + STATE_CODE_CONSTANTS + code * 16ull);
		unsigned long long *to = (unsigned long long *)(*(char **)(state + STATE_CONSTANT_DATA + buffer * 8ull) + arg->dest);
		const unsigned long long high = from[1];
		to[0] = from[0];
		to[1] = high;
		*(unsigned char *)(state + STATE_CONSTANT_DIRTY + buffer) = 1;
		return;
	}

	const long long matrix = (int)(code - CODE_CONSTANT_FIRST_MATRIX) >> 2;
	const unsigned long long version = *(const unsigned short *)(state + STATE_MATRIX_VERSIONS + matrix * 2) | key;
	if (*cache == version)
		return;
	*cache = version;
	const unsigned char rows = *(const unsigned char *)(bytes + 0xB);
	for (unsigned int left = rows - 1u; left != 0; --left)
	{
		cache[1] = ~0ull;
		++cache;
	}
	const float *from = R_GetCodeMatrix(state, code, *(const unsigned char *)(bytes + 0xA));
	const unsigned short buffer = *(const unsigned short *)(bytes + 6);
	memcpy(*(char **)(state + STATE_CONSTANT_DATA + buffer * 8ull) + arg->dest, from, (size_t)((unsigned int)rows << 4));
	*(unsigned char *)(state + STATE_CONSTANT_DIRTY + buffer) = 1;
}

// 141DE8C20  gfx_d3d/r_shade.cpp
// Binds a code texture to a shader slot: a render target the code texture has been pointed at (the given part of
// the target's current surface, or of one slice of it), else the code texture's image (whichever of its two
// textures it uses), else its texture. With none of these it is an error naming the code texture, material and
// technique (code 2), and nothing is bound.
void R_SetShaderTextureFromCode(char *state, MaterialShaderType shader, unsigned int dest, unsigned int source)
{
	const long long index = (int)source;
	const char *control = state + STATE_CODE_IMAGE_TARGETS + index * 12;
	if (*control)
	{
		const char *target = (const char *)gfx_renderTargetState
			+ *(const unsigned short *)(control + 2) * (unsigned long long)RENDER_TARGET_SIZE;
		const int slice = *(const int *)(control + 8);
		const unsigned int surface =
			target[RENDER_TARGET_HAS_SURFACES] ? *(const unsigned int *)(state + STATE_TARGET_SURFACE) : 0;
		const char *at = target + (unsigned long long)surface * TARGET_SURFACE_SIZE;
		const unsigned long long part = *(const unsigned char *)(control + 4);
		if (slice == -1)
		{
			R_SetShaderTexture(state, shader, dest, at + TARGET_SURFACE_TEXTURES + part * 8);
			return;
		}
		const char *slices = *(const char *const *)(at + TARGET_SURFACE_SLICE_TEXTURES + part * 8);
		R_SetShaderTexture(state, shader, dest, slices + (unsigned long long)(unsigned int)slice * 8);
		return;
	}
	const char *image = *(const char *const *)(state + STATE_CODE_IMAGES + index * 8);
	if (image)
	{
		R_SetShaderTexture(state, shader, dest,
			image + (*(const unsigned char *)(image + IMAGE_USES_SECOND_TEXTURE) ? IMAGE_SECOND_TEXTURE : IMAGE_TEXTURE));
		return;
	}
	const void *texture = *(const void *const *)(state + STATE_CODE_TEXTURES + index * 8);
	if (texture)
	{
		R_SetShaderTexture(state, shader, dest, texture);
		return;
	}

	const char *const *technique = *(const char *const *const *)(state + STATE_TECHNIQUE);
	const char *techniqueName = technique ? *technique : "(null)";
	const char *const *material = *(const char *const *const *)(state + STATE_MATERIAL);
	const char *materialName = material ? *material : "(null)";
	const char *name = "<Unknown code texture>";
	for (unsigned int i = 0; unk_142ED04C0[i * 4]; ++i)
	{
		if (!unk_142ED04C0[i * 4 + 2] && *(const int *)&unk_142ED04C0[i * 4 + 1] == (int)source)
		{
			name = unk_142ED04C0[i * 4];
			break;
		}
	}
	Com_Error_("", 0, ERR_SERVERDISCONNECT, "Code texture %u '%s' isn't valid. Material='%s', tech='%s', techType=%d\n",
		source, name, materialName, techniqueName, *(const unsigned char *)(state + STATE_TECHNIQUE_TYPE));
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
		const char *base = *(const char *const *)(material + MATERIAL_TEXTURES);
		const char *entry = base;
		bool found = false;
		for (int i = 0; i < count; ++i, entry += MATERIAL_TEXTURE_SIZE)
		{
			if (*(const unsigned int *)(entry + MATERIAL_TEXTURE_NAME_HASH) == arg->value)
			{
				found = true;
				break;
			}
		}
		// P0077 (B0066): a texture name the material does not have is skipped instead of reading the entry past
		// the table (its image and replacement flag belong to another entry or beyond the material data).
		if (found)
		{
			const char *image = *(const char *const *)(entry + MATERIAL_TEXTURE_IMAGE);
			if (*(const unsigned char *)(entry + MATERIAL_TEXTURE_REPLACEABLE)
				&& *(const int *)(*(const char **)(state + STATE_BACKEND_DATA) + BACKEND_DATA_REPLACE_TEXTURES) != 0)
				image = unk_1486EFA98;
			const char *texture =
				image + (*(const unsigned char *)(image + IMAGE_USES_SECOND_TEXTURE) ? IMAGE_SECOND_TEXTURE : IMAGE_TEXTURE);
			R_SetShaderTexture(state, (MaterialShaderType)arg->shader, arg->dest, texture);
		}
		++arg;
		if (!--argCount)
			return;
	}

	while (arg->type == MTL_ARG_MATERIAL_SAMPLER)
	{
		const unsigned int shader = arg->shader;
		const int count = *(const unsigned char *)(material + MATERIAL_SAMPLER_COUNT);
		const char *base = *(const char *const *)(material + MATERIAL_SAMPLERS);
		const char *entry = base;
		bool found = false;
		for (int i = 0; i < count; ++i, entry += 8)
		{
			if (*(const unsigned int *)entry == arg->value)
			{
				found = true;
				break;
			}
		}
		// P0077 (B0066): a sampler name the material does not have binds no sampler.
		if (found)
		{
			const unsigned short samplerState = *(const unsigned short *)(entry + 4) & SAMPLER_STATE_MASK;
			SetShaderSampler(*(void **)(state + STATE_DEVICE), shader, arg->dest, samplerState);
		}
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

