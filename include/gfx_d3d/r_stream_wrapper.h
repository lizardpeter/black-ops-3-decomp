// gfx_d3d/r_stream_wrapper.h (reconstructed): assets whose data comes and goes as a whole, by kind. Names descriptive.
#pragma once

#include "gfx_d3d/r_buffers.h"

enum StreamWrappedKind : unsigned char
{
	STREAM_CUBES = 0,      // GfxStreamedCubes
	STREAM_IMAGES = 1,     // GfxImage *[3]
	STREAM_BUFFER = 2,     // GfxStreamedBuffer
	STREAM_TEXTURES = 3,   // GfxStreamedTextures
	STREAM_IMAGE = 4,      // GfxImage *[1]; when its data goes, its texture is made again from what is left
};

// A buffer in several levels of detail
struct GfxStreamedBuffer
{
	char unknown00[0x38];
	const char *data;               // +0x38
	const unsigned int *offsets;    // +0x40 per level
	const int *counts;              // +0x48
	int unknown50;
	int levelCount;                 // +0x54
	int level;                      // +0x58 the one wanted, and below the one the buffer has
	int loadedLevel;
	GfxBuffer buffer;               // +0x60
	char *shared;                   // +0x88 has another at +0x10
};
static_assert(offsetof(GfxStreamedBuffer, levelCount) == 0x54 && offsetof(GfxStreamedBuffer, buffer) == 0x60 &&
              offsetof(GfxStreamedBuffer, shared) == 0x88, "GfxStreamedBuffer");

// Three textures out of one block of data
struct GfxStreamedTextures
{
	char unknown00[0x38];
	const char *data;               // +0x38
	void *views[3];                 // +0x40 ID3D11ShaderResourceView
	int rowPitch[3];                // +0x58
	unsigned int offsets[3];        // +0x64
	int width;                      // +0x70
	int height;                     // +0x74 the first texture has one row
	int unknown78;
	int formats[2];                 // +0x7C of the other two; the first is four floats
};
static_assert(offsetof(GfxStreamedTextures, offsets) == 0x64 && offsetof(GfxStreamedTextures, formats) == 0x7C, "GfxStreamedTextures");

void sub_141E05600(unsigned char kind, void *asset);
void sub_141E05800(unsigned char kind, void *asset);

// A mesh whose buffers are streamed
struct GfxStreamedMeshData
{
	unsigned int flags;             // MESH_*
	char unknown04[0x2C];
	void *buffers[4];               // +0x30
};
enum
{
	MESH_STREAMED = 0x1,
	MESH_HAS_BUFFERS = 0x2,
	MESH_LOADING = 0x14,
	MESH_SHARED_BUFFER = 0x8,       // the third isn't its own
};
struct GfxStreamedMesh
{
	char unknown00[0x70];
	GfxStreamedMeshData *data;
};
void sub_141D6EEF0(GfxStreamedMesh *mesh);
