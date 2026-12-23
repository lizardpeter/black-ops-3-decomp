#pragma once

#include "database/db_load.h"  // unk_147C790D0, the draw method being loaded
// Materials as loaded from the fastfiles. Source path and names from the PS4 builds (gfx_d3d/r_material.cpp); only
// what reconstructed code uses so far.

// A vertex declaration: the vertex shader inputs a draw method needs, and an input layout for each of the
// engine's twelve vertex types, built once when the declaration is loaded. Field names from the PS4 builds.
struct MaterialVertexDeclaration
{
	unsigned char vertexInputCount;  // +0x00
	unsigned char layoutsBuilt;      // +0x01 set once Load_BuildVertexDecl has run
	unsigned char vertexInputs[22];  // +0x02 MaterialStreamDest per input, in the order the streams list them
	void *layouts[12];               // +0x18 ID3D11InputLayout per vertex type; null where a type lacks an input
};

// Where each vertex type has each stream destination: 10 entries per type of 12 bytes, in destination order,
// ending with a stream of 0xFF (the PS4 builds' s_streamSourceInfo).
struct stream_source_info_t
{
	unsigned char stream;        // +0x00 the vertex buffer slot
	unsigned char stepRate;      // +0x01 0: per vertex; otherwise per instance, advancing every stepRate instances
	unsigned char pad02[2];
	unsigned int offset;         // +0x04
	unsigned char type;          // +0x08 DXGI_FORMAT
	unsigned char dest;          // +0x09 MaterialStreamDest
	unsigned char pad0A[2];
};

// The semantic of each stream destination (name and index).
struct stream_dest_info_t
{
	const char *name;
	unsigned char index;
	unsigned char pad[7];
};

extern const stream_source_info_t unk_142ECCAA0[12][10];  // s_streamSourceInfo
extern const stream_dest_info_t unk_142ECE690[];          // by MaterialStreamDest

void Load_BuildVertexDecl(MaterialVertexDeclaration **mtlVertDecl);

// A set of compute shaders. Names descriptive.
struct ComputeShader
{
	void *shader;               // ID3D11ComputeShader
	char unknown08[0x10];
	unsigned int groupSize[3];  // +0x18
	unsigned int argumentCount; // +0x24
	const void *arguments;      // +0x28
	char unknown30[8];
};
static_assert(sizeof(ComputeShader) == 0x38, "ComputeShader");
struct ComputeShaderSetEntry
{
	char unknown00[0x10];
	ComputeShader variants[8];  // +0x10
};
struct ComputeShaderSet
{
	const char *name;
	unsigned int shaderCount;         // +0x08
	ComputeShaderSetEntry **shaders;  // +0x10
};
void sub_141DC5340(ComputeShaderSet *set);
void sub_141DC53D0(char *techniqueSet);
void sub_141DC5640(char *material);
