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

// A buffer's view, or null when it reaches past the end, which Direct3D refuses too.
static void *BufferView(void *buffer, VkFormat texels, unsigned long long bytes, bool counter)
{
	GfxBufferObject *object = GfxObject_As<GfxBufferObject>(buffer);
	return object && bytes && bytes <= object->size ? GfxViewObject_CreateBuffer(object, texels, 0, bytes, counter) : nullptr;
}

// The shader's own declaration says whether it reads words or structures; only typed views need a format.
void R_CreateGfxBuffer(GfxBuffer *buffer, unsigned int flags, const void *data, int stride, int count, bool readWrite,
	bool shaderRead)
{
	const int size = stride * count;
	D3D11_BUFFER_DESC desc = {};
	desc.ByteWidth = (unsigned int)size;
	desc.StructureByteStride = (unsigned int)stride;
	desc.Usage = flags & GFX_BUFFER_IMMUTABLE ? D3D11_USAGE_IMMUTABLE
		: flags & GFX_BUFFER_DYNAMIC ? (unsigned int)D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
	D3D11_SUBRESOURCE_DATA init = {data, 0, 0};
	void *resource;
	gfxvk::R_CreateBufferEx(&desc, flags & GFX_BUFFER_IMMUTABLE ? &init : nullptr, &resource, 0);
	sub_141DD34C0(resource, &desc, MEMORY_BUFFERS);
	// a raw view's elements are words, whatever the stride
	const unsigned long long bytes = flags & (GFX_BUFFER_RAW | GFX_BUFFER_INDIRECT) ? 4ull * (unsigned int)count
		: (unsigned int)size;
	const VkFormat texels = flags & GFX_BUFFER_INDIRECT ? VK_FORMAT_R32_UINT : VK_FORMAT_UNDEFINED;
	buffer->buffer = resource;
	buffer->rwView = readWrite ? BufferView(resource, texels, bytes,
		(flags & (GFX_BUFFER_COUNTER | GFX_BUFFER_INDIRECT)) == GFX_BUFFER_COUNTER) : nullptr;
	buffer->view = shaderRead ? BufferView(resource, flags & GFX_BUFFER_RAW ? VK_FORMAT_UNDEFINED : texels, bytes, false) : nullptr;
	buffer->data = data;
	buffer->size = size;
}

// An immutable buffer with a shader view, kept in one of the engine's globals.
static void KeepBuffer(GfxBuffer *keep, const void *data, int size, unsigned int miscFlags, VkFormat texels, unsigned long long bytes)
{
	D3D11_BUFFER_DESC desc = {};
	desc.ByteWidth = (unsigned int)size;
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.MiscFlags = miscFlags;
	desc.StructureByteStride = miscFlags ? 4 : 0;
	const D3D11_SUBRESOURCE_DATA init = {data, 0, 0};
	void *buffer = nullptr;
	gfxvk::R_CreateBufferEx(&desc, &init, &buffer, 0);
	sub_141DD34C0(buffer, &desc, MEMORY_BUFFERS);
	keep->buffer = buffer;
	keep->rwView = nullptr;
	keep->view = BufferView(buffer, texels, bytes, false);
	keep->data = data;
	keep->size = size;
}

void sub_141D7F210(void *, const void *const *data, const int *size)
{
	const int words = *size / 4;
	KeepBuffer(&unk_14A32C240, *data, words * 4, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, VK_FORMAT_UNDEFINED,
		(unsigned int)(words * 4));
}

void sub_141D7EE20(void *, const void *data, int size, const void *indexData, int indexSize)
{
	D3D11_BUFFER_DESC desc = {};
	desc.ByteWidth = (unsigned int)indexSize;
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	const D3D11_SUBRESOURCE_DATA init = {indexData, 0, 0};
	gfxvk::R_CreateBufferEx(&desc, &init, &unk_14A32C238, 0);
	sub_141DD34C0(unk_14A32C238, &desc, MEMORY_INDEX_BUFFERS);
	KeepBuffer(&unk_14A32C210, data, size, 0, VK_FORMAT_R16G16B16A16_SNORM, (unsigned int)size & ~7u);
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

void sub_1414A86A0()
{
	if (!Load_Stream(false, unk_147C78A80, 0x38))
		return;
	unk_147C79198 = &unk_147C78A80->data;
	sub_1414A8580();
	MaterialStaticConstants *constants = unk_147C78B40;
	const int size = unk_147C78A80->size;
	constants->data = unk_147C78A80->data;
	constants->size = size;
	constants->buffer = size > 0 ? GfxBufferObject_Create(((u32)size + 15) & ~15u, false, constants->data) : nullptr;
}
}
