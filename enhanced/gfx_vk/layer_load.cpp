// Buffers, vertex layouts and shaders as they are loaded, on Vulkan: functions of r_buffers.cpp, r_material.cpp and
// db_load.cpp (layer.h).

#include "layer.h"

#include <string.h>

#include "database/db_load.h"
#include "dxbc_convert.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_format.h"
#include "qcommon/qcommon.h"

namespace gfxvk
{
// ---- buffers -------------------------------------------------------------------------------------------------
// The last parameter asks AMD's driver for a transfer mode between GPUs, which has no meaning here.
void R_CreateBufferEx(const void *descIn, const void *initialData, void **buffer, int)
{
	const D3D11_BUFFER_DESC *desc = (const D3D11_BUFFER_DESC *)descIn;
	const D3D11_SUBRESOURCE_DATA *init = (const D3D11_SUBRESOURCE_DATA *)initialData;
	*buffer = GfxBufferObject_Create(desc->ByteWidth, desc->Usage == D3D11_USAGE_DYNAMIC, init ? init->pSysMem : nullptr);
	if (!*buffer)
		Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateBufferEx", gfxVk.error);
}

void *sub_141D7EDA0(GfxBuffer *buffer, void *)
{
	GfxBufferObject *object = GfxObject_As<GfxBufferObject>(buffer->buffer);
	return object ? GfxBufferObject_Map(object, true) : nullptr;
}

void sub_141D7EC90(GfxBuffer *buffer, const void *data, unsigned int size)
{
	if (void *to = gfxvk::sub_141D7EDA0(buffer, nullptr))
		memcpy(to, data, size);
}

// ---- vertex layouts ------------------------------------------------------------------------------------------
enum
{
	VERTEX_TYPE_COUNT = 12,
	INSTANCE_ID_SEMANTIC_INDEX = 15,
};

// Adds an input to a layout if the shader reads it. Direct3D matches inputs to registers by name; a register is a location.
static bool AddInput(GfxVkVertexLayout *layout, const void *bytecode, u32 length, const char *name, u32 nameIndex, u32 stream,
	VkFormat format, u32 offset, bool perInstance)
{
	const int location = Dxbc_InputRegister(bytecode, length, name, nameIndex);
	if (location < 0)
		return true;
	if (layout->attributeCount == GFXVK_VERTEX_ATTRIBUTES || stream >= GFXVK_VERTEX_STREAMS || !format)
	{
		GfxVk_SetError("a vertex input that can't be laid out", (int)stream);
		return false;
	}
	layout->attributes[layout->attributeCount++] = {(u32)location, stream, format, offset};
	layout->streamRate[stream] = perInstance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
	return true;
}

void Load_BuildVertexDecl(MaterialVertexDeclaration **mtlVertDecl)
{
	MaterialVertexDeclaration *decl = *mtlVertDecl;
	const char *drawMethod = unk_147C790D0;
	const char *program = *(const char *const *)(drawMethod
		+ (*(const int *)(drawMethod + PIPELINE_TYPE) == 2 ? PIPELINE_TESSELLATED_VERTEX_SHADER : PIPELINE_VERTEX_SHADER));
	const u32 length = *(const u32 *)(program + 0x20);
	const void *bytecode = *(const void *const *)(program + 0x18);
	const stream_source_info_t *source = unk_142ECCAA0[0];
	for (unsigned int type = 0; type < VERTEX_TYPE_COUNT; ++type)
	{
		const stream_source_info_t *at = source + type * 10ull;
		GfxVkVertexLayout layout;
		memset(&layout, 0, sizeof(layout));
		layout.streamCount = GFXVK_VERTEX_STREAMS;
		layout.streamRate[GFXCTX_INSTANCE_STREAM] = VK_VERTEX_INPUT_RATE_INSTANCE;
		bool ok = AddInput(&layout, bytecode, length, "TEXCOORD", INSTANCE_ID_SEMANTIC_INDEX, GFXCTX_INSTANCE_STREAM,
			VK_FORMAT_R32_UINT, 0, true);
		for (unsigned int i = 0; ok && i < decl->vertexInputCount; i++, at++)
		{
			while (at->stream != 0xFF && at->dest != decl->vertexInputs[i])
				at++;
			if (at->stream == 0xFF)
			{
				ok = false;  // the vertex type lacks the input: it has no layout
				break;
			}
			const stream_dest_info_t *semantic = &unk_142ECE690[at->dest];
			ok = AddInput(&layout, bytecode, length, semantic->name, semantic->index, at->stream, GfxVkFormat_FromDxgi(at->type),
				at->offset, at->stepRate != 0);
		}
		ok = ok && layout.attributeCount == Dxbc_InputCount(bytecode, length);  // the shader reads one the declaration lacks
		decl->layouts[type] = ok && dx_device ? GfxVertexLayoutObject_Get(&layout) : nullptr;
	}
	decl->layoutsBuilt = 1;
}

// ---- shaders -------------------------------------------------------------------------------------------------
// Reads a shader program's header, then its bytecode from the stream. False when the header is not loaded now.
static bool LoadProgram(MaterialShaderProgramLoad *const &program)
{
	if (!Load_Stream(false, program, sizeof(MaterialShaderProgramLoad)))
		return false;
	unk_147C78B58 = &program->bytecode;
	if (Load_Stream(false, unk_147C78B58, 0x10) && program->bytecode)
	{
		char *at = unk_14F93C388;
		program->bytecode = at;
		unk_147C78AE8 = at;
		Load_Stream(true, at, (int)program->length);
	}
	return true;
}

static void LoadShader(MaterialShaderProgramLoad *const &program, void **object, unsigned char variant, GfxVkStage stage)
{
	if (variant != 1 && variant == unk_1486F0F5C && program->bytecode && program->length)
		*object = GfxShaderObject_Get(stage, program->bytecode, program->length);
}

static void LoadGraphicsShader(MaterialShaderProgramLoad *const &program, char *const &shader, GfxVkStage stage)
{
	if (LoadProgram(program))
		LoadShader(program, (void **)(shader + SHADER_OBJECT), (unsigned char)unk_147C790D0[PIPELINE_CONSTANTS_VARIANT], stage);
}

void sub_1414A6F20()
{
	LoadGraphicsShader(unk_147C79BA0, unk_147C79A68, GFXVK_VS);
}

void sub_1414A6FF0()
{
	LoadGraphicsShader(unk_147C79498, unk_147C799A8, GFXVK_PS);
}

void sub_1414A70C0()
{
	LoadGraphicsShader(unk_147C78BD8, unk_147C79150, GFXVK_VS);
}

void sub_1414A7190()
{
	LoadGraphicsShader(unk_147C793D0, unk_147C79080, GFXVK_HS);
}

void sub_1414A7260()
{
	LoadGraphicsShader(unk_147C78A70, unk_147C78AC8, GFXVK_DS);
}

void sub_1414A7330()
{
	LoadGraphicsShader(unk_147C798C0, unk_147C79A38, GFXVK_GS);
}

void sub_1414A7400()
{
	if (LoadProgram(unk_147C78CE0))
		LoadShader(unk_147C78CE0, (void **)unk_147C78D80, (unsigned char)unk_147C78D80[0x30], GFXVK_CS);
}
}
