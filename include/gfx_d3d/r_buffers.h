// gfx_d3d/r_buffers.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_meshdata.h"

// What a buffer is made for. Names descriptive: by what R_CreateGfxBuffer does with each.
enum GfxBufferFlags : unsigned int
{
	GFX_BUFFER_DYNAMIC = 0x1,
	GFX_BUFFER_IMMUTABLE = 0x2,           // made with its data
	GFX_BUFFER_NO_WRITE_BIND = 0x4,
	GFX_BUFFER_RAW = 0x8,
	GFX_BUFFER_CONSTANT = 0x10,
	GFX_BUFFER_READ_WRITE = 0x20,
	GFX_BUFFER_COUNTER = 0x40,
	GFX_BUFFER_INDIRECT = 0x80,
	GFX_BUFFER_NO_GPU_TRANSFER = 0x100,
};

// A texture's read-write view (the PS4 builds' GfxRWTexture)
struct GfxRWTexture
{
	void *view;  // ID3D11UnorderedAccessView
};

void R_CreateGfxBuffer(GfxBuffer *buffer, unsigned int flags, const void *data, int stride, int count,
                       bool readWrite, bool shaderRead);                                        // 141D7E870
void R_ReleaseGfxBuffer(GfxBuffer *buffer);                                                     // 141D7EB40
void sub_141D7EBE0(GfxBuffer *buffer);
void sub_141D7EC90(GfxBuffer *buffer, const void *data, unsigned int size);
void *sub_141D7EDA0(GfxBuffer *buffer, void *context);
void R_CreateRWTexture(GfxImage *image, GfxRWTexture *rwTexture, unsigned int width, unsigned int height,
                       unsigned int depth, int levelCount, unsigned int flags, int format, const char *name);  // 141D7F020
void sub_141D7F210(void *unused, const void *const *data, const int *size);

extern void *unk_148705520[6];  // ID3D11Query: a fence per frame in flight
void sub_141DC9760(GfxMeshData *mesh, int indexCount, int vertCount, int vertSize);
void sub_141DC9850(GfxMeshData *meshes, int indexCount, int vertCount, int vertSize, void *unused);
void *Z_VirtualReserve(unsigned long long size);
void sub_1423BEAF0();  // out of memory: does not return
