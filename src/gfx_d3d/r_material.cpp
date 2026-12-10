// Materials as loaded from the fastfiles. Source path and names from the PS4 builds (gfx_d3d/r_material.cpp).
// Only the function on the Direct3D boundary is rebuilt so far.

#include "gfx_d3d/r_material.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"

enum
{
	VERTEX_TYPE_COUNT = 12,
	INPUT_ELEMENT_MAX = 32,
	DXGI_FORMAT_R32_UINT = 0x2A,
	INSTANCE_ID_STREAM = 15,
	INSTANCE_ID_SEMANTIC_INDEX = 15,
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
