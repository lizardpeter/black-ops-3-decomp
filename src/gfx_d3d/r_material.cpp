// Materials as loaded from the fastfiles. Source path and names from the PS4 builds (gfx_d3d/r_material.cpp).
// Only the functions on the Direct3D boundary are rebuilt so far.

#include "gfx_d3d/r_material.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"

enum
{
	VERTEX_TYPE_COUNT = 12,
	INPUT_ELEMENT_MAX = 32,
	DXGI_FORMAT_R32_UINT = 0x2A,
	INSTANCE_ID_STREAM = 15,
	INSTANCE_ID_SEMANTIC_INDEX = 15,
	TECHNIQUE_COUNT = 12,
	TECHNIQUE_DRAW_METHOD_COUNT = 8,
};

struct D3D11_INPUT_ELEMENT_DESC
{
	const char *SemanticName;
	unsigned int SemanticIndex;
	unsigned int Format;
	unsigned int InputSlot;
	unsigned int AlignedByteOffset;
	unsigned int InputSlotClass;
	unsigned int InstanceDataStepRate;
};

// 141DC5150  gfx_d3d/r_material.cpp
// Builds a vertex declaration's input layouts, one per vertex type. Each starts with the per-instance id the
// engine always binds (TEXCOORD15, one 32-bit uint per instance, stream 15), then the declaration's inputs, each
// found in the vertex type's stream table by a search that only moves forward: a type that lacks an input, or
// has it out of order, gets no layout. All layouts are checked against the same vertex shader. With no device,
// every layout is null. The element array holds 32, with no check on the input count (B0073).
// The PS4 builds' function also takes the draw method, and fills in its own descriptions instead.
void Load_BuildVertexDecl(MaterialVertexDeclaration **mtlVertDecl)
{
	const int *shader = (const int *)unk_147C790D0;  // the draw method: its vertex shader gives the signature
	const stream_source_info_t *sources = unk_142ECCAA0[0];
	for (unsigned long long type = 0; type < VERTEX_TYPE_COUNT; ++type, sources += 10)
	{
		const char *program = *shader == 2 ? *(const char *const *)(shader + 12) : *(const char *const *)(shader + 6);
		const unsigned int bytecodeLength = *(const unsigned int *)(program + 0x20);
		const void *bytecode = *(const void *const *)(program + 0x18);
		const MaterialVertexDeclaration *decl = *mtlVertDecl;
		unsigned int left = decl->vertexInputCount;
		const unsigned char *input = decl->vertexInputs;

		D3D11_INPUT_ELEMENT_DESC elements[INPUT_ELEMENT_MAX];
		const stream_source_info_t *source = sources;
		memset(&elements[1], 0, sizeof(elements) - sizeof(elements[0]));
		elements[0].SemanticIndex = INSTANCE_ID_SEMANTIC_INDEX;
		elements[0].SemanticName = "TEXCOORD";
		unsigned int count = 1;
		elements[0].Format = DXGI_FORMAT_R32_UINT;
		elements[0].InputSlot = INSTANCE_ID_STREAM;
		elements[0].AlignedByteOffset = 0;
		elements[0].InputSlotClass = 1;
		elements[0].InstanceDataStepRate = 1;

		void *layout = nullptr;
		bool found = true;
		for (D3D11_INPUT_ELEMENT_DESC *element = &elements[1]; left != 0; --left, ++element)
		{
			const unsigned char dest = *input;
			while (source->dest != dest)
			{
				if (source->stream == 0xFF)
				{
					found = false;
					break;
				}
				++source;
			}
			if (!found)
				break;
			const stream_dest_info_t *semantic = &unk_142ECE690[dest];
			element->SemanticName = semantic->name;
			const unsigned char stepRate = source->stepRate;
			element->SemanticIndex = semantic->index;
			element->Format = source->type;
			element->InputSlot = source->stream;
			element->AlignedByteOffset = source->offset;
			element->InstanceDataStepRate = stepRate;
			element->InputSlotClass = stepRate != 0;
			++count;
			++input;
			++source;
		}
		if (found && dx_device)
		{
			void *made = nullptr;
			ComCall<int>(dx_device, DEV_CreateInputLayout, elements, count, bytecode, (unsigned long long)bytecodeLength,
				&made);
			layout = made;
		}
		(*mtlVertDecl)->layouts[type] = layout;
	}
	(*mtlVertDecl)->layoutsBuilt = 1;
}

// 141DC5340  gfx_d3d/r_material.cpp (file unknown)
// Releases the device shaders of a compute shader set.
void sub_141DC5340(ComputeShaderSet *set)
{
	for (unsigned int i = 0; i < set->shaderCount; i++)
	{
		ComputeShaderSetEntry *entry = set->shaders[i];
		for (unsigned int variant = 0; variant < 8; variant++)
		{
			void **shader = &entry->variants[variant].shader;
			if (*shader)
			{
				ComCall<unsigned long>(*shader, UNK_Release);
				*shader = nullptr;
			}
		}
	}
}

// Drops a reference to an object other materials may use too: the pointer is cleared only when it was the last.
static void ReleaseShared(void **object)
{
	if (*object && ComCall<unsigned int>(*object, UNK_Release) == 0)
		*object = nullptr;
}

// 141DC53D0  gfx_d3d/r_material.cpp (file unknown)
// Releases the device shaders and input layouts of a technique set's pipelines.
void sub_141DC53D0(char *techniqueSet)
{
	static const int shaders[] = {
		PIPELINE_VERTEX_SHADER, PIPELINE_PIXEL_SHADER, PIPELINE_GEOMETRY_SHADER,
		PIPELINE_TESSELLATED_VERTEX_SHADER, PIPELINE_HULL_SHADER, PIPELINE_DOMAIN_SHADER,
	};
	char **techniques = (char **)(techniqueSet + TECHNIQUE_SET_TECHNIQUES);
	for (unsigned int i = 0; i < TECHNIQUE_COUNT; i++)
	{
		if (!techniques[i])
			continue;
		for (unsigned int variant = 0; variant < TECHNIQUE_DRAW_METHOD_COUNT; variant++)
		{
			char *pipeline = techniques[i] + TECHNIQUE_DRAW_METHODS + variant * TECHNIQUE_DRAW_METHOD_SIZE;
			for (unsigned int shader = 0; shader < sizeof(shaders) / sizeof(shaders[0]); shader++)
			{
				char *program = *(char **)(pipeline + shaders[shader]);
				if (program)
					ReleaseShared((void **)(program + SHADER_OBJECT));
			}
			MaterialVertexDeclaration *vertexDecl = *(MaterialVertexDeclaration **)(pipeline + PIPELINE_VERTEX_DECL);
			if (vertexDecl)
			{
				for (unsigned int type = 0; type < VERTEX_TYPE_COUNT; type++)
					ReleaseShared(&vertexDecl->layouts[type]);
			}
		}
	}
}

// 141DC5640  gfx_d3d/r_material.cpp (file unknown)
// Releases a material's constant buffers: per technique, the vertex shader's two variants, the pixel shader's, then the
// domain shader's.
void sub_141DC5640(char *material)
{
	static const int order[] = {0x10, 0x20, 0x00};
	for (unsigned int technique = 0; technique < TECHNIQUE_COUNT; technique++)
	{
		for (unsigned int stage = 0; stage < 3; stage++)
		{
			GfxBuffer **buffers = (GfxBuffer **)(material + MATERIAL_CONSTANTS + technique * 0x30 + order[stage]);
			for (unsigned int variant = 0; variant < 2; variant++)
			{
				GfxBuffer *buffer = buffers[variant];
				if (!buffer || !buffer->buffer)
					continue;
				if (buffer->rwView)
					ComCall<unsigned long>(buffer->rwView, UNK_Release);
				if (buffer->view)
					ComCall<unsigned long>(buffer->view, UNK_Release);
				if (buffer->buffer)
					ComCall<unsigned long>(buffer->buffer, UNK_Release);
				buffer->buffer = nullptr;
				buffer->rwView = nullptr;
				buffer->view = nullptr;
				buffer->data = nullptr;
				buffer->size = 0;
			}
		}
	}
}
