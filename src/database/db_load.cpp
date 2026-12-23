// Loading assets from the fastfiles: the generated Load_* functions. Source path from the PS4 builds
// (database/db_load.cpp). Only the functions on the Direct3D boundary are rebuilt so far: the seven shader program
// loaders, which on PC also make the device shader. On PS4 the same step is Load_PatchMaterial*ShaderProgram in
// gfx_d3d/r_material.cpp.

#include "database/db_load.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_resource_desc.h"

// Reads a shader program's header, then its bytecode from the stream into the stream's current position.
// False when the header is not loaded now.
static bool LoadProgram(MaterialShaderProgramLoad *const &program)
{
	if (!Load_Stream(false, program, sizeof(MaterialShaderProgramLoad)))
		return false;
	unk_147C78B58 = &program->bytecode;
	if (Load_Stream(false, unk_147C78B58, 0x10))
	{
		MaterialShaderProgramLoad *header = (MaterialShaderProgramLoad *)((char *)unk_147C78B58 - 8);
		if (header->bytecode)
		{
			char *at = unk_14F93C388;
			header->bytecode = at;
			unk_147C78AE8 = at;
			Load_Stream(true, at, (int)header->length);
		}
	}
	return true;
}

// Whether a program loaded for constants variant `variant` is made into a device object now: not for variant 1,
// only for the device's variant, and only when there is bytecode.
static bool MakeDeviceShader(unsigned char variant, const MaterialShaderProgramLoad *program)
{
	return variant != 1 && variant == unk_1486F0F5C && program->bytecode && program->length;
}

// The six graphics shader loaders differ only in which globals they read and which Create*Shader they call.
static void LoadGraphicsShader(MaterialShaderProgramLoad *const &program, char *const &shader, D3D11DeviceSlot create)
{
	if (!LoadProgram(program))
		return;
	if (MakeDeviceShader(*(const unsigned char *)(unk_147C790D0 + 0x4A), program))
		ComCall<int>(dx_device, create, program->bytecode, (unsigned long long)program->length, nullptr,
			(void **)(shader + 0x10));
}

// 1414A6F20  database/db_load.cpp
// Loads a vertex shader program and makes its device shader.
void sub_1414A6F20()
{
	LoadGraphicsShader(unk_147C79BA0, unk_147C79A68, DEV_CreateVertexShader);
}

// 1414A6FF0  database/db_load.cpp
// The same for a pixel shader.
void sub_1414A6FF0()
{
	LoadGraphicsShader(unk_147C79498, unk_147C799A8, DEV_CreatePixelShader);
}

// 1414A70C0  database/db_load.cpp
// The same for the vertex shader of a tessellated pipeline.
void sub_1414A70C0()
{
	LoadGraphicsShader(unk_147C78BD8, unk_147C79150, DEV_CreateVertexShader);
}

// 1414A7190  database/db_load.cpp
// The same for a hull shader.
void sub_1414A7190()
{
	LoadGraphicsShader(unk_147C793D0, unk_147C79080, DEV_CreateHullShader);
}

// 1414A7260  database/db_load.cpp
// The same for a domain shader.
void sub_1414A7260()
{
	LoadGraphicsShader(unk_147C78A70, unk_147C78AC8, DEV_CreateDomainShader);
}

// 1414A7330  database/db_load.cpp
// The same for a geometry shader.
void sub_1414A7330()
{
	LoadGraphicsShader(unk_147C798C0, unk_147C79A38, DEV_CreateGeometryShader);
}

// 1414A7400  database/db_load.cpp
// The same for a compute shader, which checks its own method's constants variant and makes the device shader
// into the method's first field.
void sub_1414A7400()
{
	if (!LoadProgram(unk_147C78CE0))
		return;
	char *method = unk_147C78D80;
	if (MakeDeviceShader(*(const unsigned char *)(method + 0x30), unk_147C78CE0))
		ComCall<int>(dx_device, DEV_CreateComputeShader, unk_147C78CE0->bytecode,
			(unsigned long long)unk_147C78CE0->length, nullptr, (void **)method);
}

// 1414A86A0  database/db_load.cpp
// Loads a material's constants, and makes the constant buffer its draws bind.
void sub_1414A86A0()
{
	if (!Load_Stream(false, unk_147C78A80, 0x38))
		return;
	unk_147C79198 = &unk_147C78A80->data;
	sub_1414A8580();
	MaterialStaticConstants *constants = unk_147C78B40;
	const void *data = unk_147C78A80->data;
	const int size = unk_147C78A80->size;
	const D3D11_BUFFER_DESC desc = {((unsigned int)size + 15) & ~15u, D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
	const D3D11_SUBRESOURCE_DATA init = {data, 0, 0};
	void *buffer;
	ComCall<int>(dx_device, DEV_CreateBuffer, &desc, &init, &buffer);
	constants->data = data;
	constants->size = size;
	constants->buffer = buffer;
}
