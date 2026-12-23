// gfx_d3d/r_startup_bodies.h (reconstructed): what the renderer makes once, when it starts. File name descriptive.
//
// The bodies of 141DC9950, 141DB2C20, 141E07710, 141DA0770 and 141DAB5A0, and most of 141DA7EB0, with the calls to the device in
// a class, `Device`: Direct3D's in src/gfx_d3d/r_startup.cpp, Vulkan's in enhanced/gfx_vk/layer_startup.cpp. What a Device has:
//
//   static void CreateBuffer(const D3D11_BUFFER_DESC *desc, void **buffer);                      a buffer without contents
//   static void CreateStructuredView(void *buffer, unsigned int count, void **view);             a shader's view of it
//   static void CopyWhite(const GfxImage *white, const GfxImage *whiteArray, Lock *lock);        the image into three slices,
//                                                                                                taking the context's lock
//   static void Unlock(Lock *lock);                                                              kept until everything is made
//   static void CreateGlyphStaging(unsigned int size);                                           where the CPU writes glyphs
//   static void CreateReadWriteView(GfxRWTexture *from, int format, unsigned int level, void **view);
//                                                                                                the texture `from` is a view of, in
//                                                                                                another format or a level of it
//   static void Release(void *object);
//   static void SetTriangles();                                                                  what draws are made of
#pragma once

#include <string.h>
#include <windows.h>

#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_startup.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "gfx_d3d/rb_shade.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/win_input.h"

void *_PMem_Alloc(unsigned long long size, unsigned long long alignment, void *unused, int type);  // 1421EC6B0; the third is not set by callers

enum
{
	ASSET_TYPE_IMAGE = 9,
	FRONTEND_BUFFERS = 4,          // the frontend's data for a view goes round four of everything
	FRONTEND_BUFFER_STRIDE = 0x11A0,
	SCENE_BUFFER_STRIDE = 0xD5F60,
};
void *DB_FindXAssetHeader(int type, const char *name, bool errorIfMissing, int waitTime);  // 1414DC380

// 14A322870: a constant buffer and its contents
struct GfxSmallConstants
{
	char *constants;   // +0x00: `data`
	GfxBuffer buffer;  // +0x08
	char data[0xA0];   // +0x30
};
static_assert(sizeof(GfxSmallConstants) == 0xD0, "GfxSmallConstants");

struct GfxCountedMemory
{
	unsigned int unknown00;
	unsigned int count;  // +0x04
	void *memory;        // +0x08
	void *unknown10;
};
struct GfxPoolMemory
{
	unsigned int count;
	void *memory;     // +0x08
	void *unused[2];
	void *indices;    // +0x20
};

extern void *unk_148704FD0;            // the numbers 0 to 0xFFFFF, and a vertex buffer of them
extern void *unk_148704FD8;
extern void *unk_15467D100[3];         // each of these: memory, and below the buffer it is uploaded to
extern void *unk_15465FC68[3];
extern void *unk_1546790C8[3];
extern void *unk_154660310[3];
extern void *unk_154660328[3];
extern void *unk_15467D118[3];
extern void *unk_15467D0D0[3];
extern void *unk_15467D0B0[4];
extern void *unk_15467D0E8[3];
extern GfxBuffer unk_14A8607D0[3];
extern GfxBuffer unk_14A860740[3];
extern GfxBuffer unk_14A860640[3];
extern GfxBuffer unk_14A8605A0[3];
extern GfxBuffer unk_14A8606C0[3];
extern GfxBuffer unk_14A860500[3];
extern GfxBuffer unk_14A508640[3];
extern GfxBuffer unk_14A860870[4];
extern GfxBuffer unk_14A860460[3];
extern GfxMeshData unk_148704FE0[6];   // a mesh per frame in flight, of four sizes
extern GfxMeshData unk_148705130[6];
extern GfxMeshData unk_148705280[6];
extern GfxMeshData unk_1487053D0[6];
extern float unk_148704970[4];
extern GfxMeshData unk_1487049B8[24];  // batched quads
extern GfxMeshData unk_148704EF8[3];
extern char unk_14A508AE0[];           // four, SCENE_BUFFER_STRIDE apart: pointers to the three below at +0, +0x1028, +0x1030
extern char unk_1546607B0[4][0x6240];
extern char unk_1546790E0[4][0xFF0];
extern char unk_15467D130[4][0x1960];
extern GfxSmallConstants unk_14A322870[30];
extern GfxMeshData unk_148704980;      // the quad things are drawn with
extern long long unk_14A956CA0;        // only 141DCA6D0 is known to touch these two
extern long long unk_14AA50400;
void sub_14238C5E0(void *memory);      // gives back what Z_VirtualReserve took
void R_BeginFrame();                   // 141DCB3C0

extern void *unk_1486C3968;            // a staging buffer the CPU reads
extern char unk_1486C3970[];           // a GfxImage, "$whiteArray" (gfx_d3d/r_state.h)
extern GfxCountedMemory unk_14A503F40[4];
extern GfxCountedMemory unk_14A503A60[4];
extern GfxPoolMemory unk_15488FA50[4];
extern GfxPoolMemory unk_15488F9B0[4];
extern char unk_14A503FA0[];           // FRONTEND_BUFFERS of FRONTEND_BUFFER_STRIDE bytes
extern const char unk_142ECC630[0x400];
extern char unk_15465F930[3][0x110];
extern char unk_14A32C778[];

extern char unk_14B21EE80[];           // four of 0x21F0 bytes
void R_InitLightingData();
void sub_141E07710();
void sub_141DC9950();

extern GfxBuffer unk_14A06DC60[];      // four, then the next four STRIDE bytes on: particles, six frames' worth
extern GfxBuffer unk_149FADB40[];
extern GfxImage unk_147C8D700[2];      // "computeSpriteLightmap", and their read-write views
extern GfxRWTexture unk_147C8D6E0[2];
void sub_141D6AFC0();
void sub_141D86C50();
extern void *unk_150042D58;            // 0x470210 bytes
extern char unk_149AD7A50[];
extern char *unk_1430FA790;            // points at the one above
extern char unk_1484B2B00[0x200080];   // 0x8000 nodes of 0x40 bytes, each pointing to the next, and after them the first free
extern char unk_148A65B00[0xC0100];
extern char unk_148B4AC00[0x6000];
extern char unk_148BEBF80[0x23000];
extern char unk_148C14060[];           // texture streaming's counters
extern bool unk_150446E7B;
extern const dvar_t *r_modelLodLimit;
void Dvar_SetModifiedCallback(const dvar_t *dvar, void (*callback)());  // 1423AE900
void sub_141DFDD80();
void sub_14156A7D0(void *function);    // makes noise and hands it to a std::function<void(void *, int, void *, int)>, which it destroys
extern const void *const unk_142F27760[];  // the table of the one that calls 141D7EE20
extern const unsigned char unk_142EC7630[0xD2C];

// A texture compute writes, and its read-write view
struct GfxImageAndView
{
	GfxImage image;
	GfxRWTexture rwTexture;
};
static_assert(sizeof(GfxImageAndView) == 0x110, "GfxImageAndView");

// What light culling and the resolves work in, per size (R_InitLightingTextures). Named by the images' own names.
struct GfxLightingTextures
{
	unsigned int width, height;
	GfxImageAndView lightCull;            // +0x008
	GfxImageAndView probeCull;            // +0x118
	GfxBuffer tileClassBuffer;            // +0x228
	GfxImageAndView tileClass;            // +0x250
	GfxImage volumetricProbeCull;         // +0x360
	GfxImage volumetricSpotLightCull;
	GfxImage volumetricOmniLightCull;
	GfxRWTexture volumetricProbeCullRW;   // +0x678
	GfxRWTexture volumetricSpotLightCullRW;
	GfxRWTexture volumetricOmniLightCullRW;
	GfxImageAndView decalCull;            // +0x690
	GfxImage uberResolve[3];              // +0x7A0
	GfxRWTexture uberResolveRW[6][3];     // +0xAB8 per level
};
static_assert(offsetof(GfxLightingTextures, volumetricProbeCullRW) == 0x678 && offsetof(GfxLightingTextures, uberResolveRW) == 0xAB8 &&
              sizeof(GfxLightingTextures) == 0xB48, "GfxLightingTextures");
extern GfxLightingTextures unk_14A4FE020[8];
extern const void *unk_15465F828;      // always null

struct GfxFogConstants
{
	void *data;        // 0x3400 bytes
	GfxBuffer buffer;  // +0x08
	void *unknown30;
};
extern GfxFogConstants unk_14A322650[6];
extern bool unk_14FB7FF0F;             // they are made
extern int unk_14FD0447C;
extern GfxImageAndView unk_14FEB3190[];  // "volumetricLightVolume"
extern const dvar_t *unk_1486BF690;
extern const dvar_t *unk_1486BF7A8;

struct GfxSpriteCullTextures           // FxComputeRender_Init_Size
{
	GfxImageAndView rough;
	GfxImageAndView roughRough;
	GfxImageAndView depthRough;        // +0x220
	void *depthRoughAsUint;            // +0x330
};
static_assert(sizeof(GfxSpriteCullTextures) == 0x338, "GfxSpriteCullTextures");
extern GfxSpriteCullTextures unk_14FB97CE0[];

namespace startup
{
// Memory that lives as long as the renderer. The small blocks the original zeroes in place, without memset, come from
// AllocateZeroed.
inline char *Allocate(unsigned long long size)
{
	return (char *)_PMem_Alloc(size, 16, nullptr, 2);
}

inline char *AllocateCleared(unsigned long long size)
{
	char *memory = Allocate(size);
	if (memory)
		memset(memory, 0, size);
	return memory;
}

inline char *AllocateZeroed(unsigned long long size)
{
	char *memory = Allocate(size);
	if (memory)
	{
		for (unsigned long long at = 0; at < size; at += 8)
			*(unsigned long long *)(memory + at) = 0;
	}
	return memory;
}

// A buffer the CPU rewrites and shaders read as an array of structures.
template <typename Device>
void CreateStructured(GfxBuffer *out, void *data, unsigned int size, unsigned int stride, unsigned int count)
{
	void *buffer;
	void *view = nullptr;
	const D3D11_BUFFER_DESC desc = {size, D3D11_USAGE_DYNAMIC, D3D11_BIND_SHADER_RESOURCE, D3D11_CPU_ACCESS_WRITE,
	                                D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride};
	R_CreateBufferEx(&desc, nullptr, &buffer, 0);
	sub_141DD34C0(buffer, &desc, MEMORY_BUFFERS);
	Device::CreateStructuredView(buffer, count, &view);
	out->buffer = buffer;
	out->data = data;
	out->size = (int)size;
	out->rwView = nullptr;
	out->view = view;
}

// The same with its memory, which `*memory` keeps too.
template <typename Device>
void CreateStructuredWithMemory(void **memory, GfxBuffer *out, unsigned int size, unsigned int stride, unsigned int count)
{
	*memory = AllocateCleared(size);
	CreateStructured<Device>(out, *memory, size, stride, count);
}

// A constant buffer of its own, for the memory given. The views are left as they are.
template <typename Device>
void CreateConstants(GfxBuffer *out, void *data, unsigned int size)
{
	void *buffer;
	const D3D11_BUFFER_DESC desc = {size, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
	Device::CreateBuffer(&desc, &buffer);
	out->buffer = buffer;
	out->data = data;
	out->size = (int)size;
}

template <typename Device>
void CreateMeshBuffers()  // 141DC9950
{
	const unsigned int indexCount = 0x100000;
	int *numbers = (int *)AllocateCleared(indexCount * sizeof(int));
	unk_148704FD0 = numbers;
	for (unsigned int i = 0; i < indexCount; i++)
		numbers[i] = (int)i;
	const D3D11_BUFFER_DESC numbersDesc = {indexCount * sizeof(int), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
	const D3D11_SUBRESOURCE_DATA numbersData = {numbers, 0, 0};
	R_CreateBufferEx(&numbersDesc, &numbersData, &unk_148704FD8, 0);
	sub_141DD34C0(unk_148704FD8, &numbersDesc, MEMORY_INDEX_BUFFERS);

	for (int i = 0; i < 3; i++)
	{
		CreateStructuredWithMemory<Device>(&unk_15467D100[i], &unk_14A8607D0[i], 50000 * 0x18, 0x18, 50000);
		CreateStructuredWithMemory<Device>(&unk_15465FC68[i], &unk_14A860740[i], 0x4000, 0x40, 0x100);
		CreateStructuredWithMemory<Device>(&unk_1546790C8[i], &unk_14A860640[i], 0x140, 0x40, 5);
		char *blocks = Allocate(0xC0000);
		if (blocks)
			memset(blocks + 0x180, 0, 0xC0000 - 0x180);
		unk_154660310[i] = blocks;
		memset(blocks, 0, 0x180);
		CreateStructured<Device>(&unk_14A8605A0[i], blocks, 0xC0000, 0x180, 0x800);
		CreateStructuredWithMemory<Device>(&unk_154660328[i], &unk_14A8606C0[i], 0x1900, 0x40, 100);
		unk_15467D118[i] = AllocateCleared(0xF0);
		CreateConstants<Device>(&unk_14A860500[i], unk_15467D118[i], 0xF0);
		unk_15467D0D0[i] = AllocateCleared(0xF0);
		CreateConstants<Device>(&unk_14A508640[i], unk_15467D0D0[i], 0xF0);
	}
	for (int i = 0; i < 4; i++)
		CreateStructuredWithMemory<Device>(&unk_15467D0B0[i], &unk_14A860870[i], 100000 * 0x40, 0x40, 100000);

	sub_141DC9850(unk_148704FE0, 0xF000, 0x4000, 0x20, nullptr);
	sub_141DC9850(unk_148705130, 0xF000, 0x4000, 0x40, nullptr);
	sub_141DC9850(unk_148705280, 0x2400, 0x1800, 0x20, nullptr);
	sub_141DC9850(unk_1487053D0, 0xC0000, 0x80000, 0x20, nullptr);

	GfxMeshData *quad = &unk_148704980;
	const D3D11_BUFFER_DESC quadIndices = {6 * 2, D3D11_USAGE_DYNAMIC, D3D11_BIND_INDEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
	R_CreateBufferEx(&quadIndices, nullptr, &quad->ib, 0);
	quad->indices = nullptr;
	quad->indices = (unsigned short *)_PMem_Alloc(6 * 2, 0x80, nullptr, 2);
	quad->totalIndexCount = 6;
	quad->indexCount = 0;
	quad->vertSize = 0x20;
	quad->vb.used = 0;
	quad->vb.total = 4 * 0x20;
	const D3D11_BUFFER_DESC quadVerts = {4 * 0x20, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
	R_CreateBufferEx(&quadVerts, nullptr, &quad->vb.buffer, 0);
	quad->vb.verts = nullptr;
	unk_148704970[0] = unk_148704970[1] = 0.0f;
	unk_148704970[2] = unk_148704970[3] = 1.0f;
	R_SetQuadMesh(quad, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f);
	for (int i = 0; i < 24; i++)
	{
		sub_141DC9760(&unk_1487049B8[i], 0x1800, 0x1000, 0x20);
		R_InitBatchedQuadMesh(&unk_1487049B8[i]);
	}
	for (int i = 0; i < 3; i++)
	{
		sub_141DC9760(&unk_148704EF8[i], 0x1800, 0x1000, 0x20);
		R_InitBatchedQuadMesh(&unk_148704EF8[i]);
	}
	for (int i = 0; i < 4; i++)
	{
		char *scene = unk_14A508AE0 + i * (long long)SCENE_BUFFER_STRIDE;
		*(void **)scene = unk_1546607B0[i];
		*(void **)(scene + 0x1028) = unk_1546790E0[i];
		*(void **)(scene + 0x1030) = unk_15467D130[i];
	}
	R_InitLightingData();
	sub_141E07710();
	for (int i = 0; i < 30; i++)
	{
		GfxSmallConstants *constants = &unk_14A322870[i];
		constants->constants = constants->data;
		CreateConstants<Device>(&constants->buffer, constants->data, sizeof(constants->data));
	}
	R_BeginFrame();
	for (int i = 0; i < 3; i++)
		CreateStructuredWithMemory<Device>(&unk_15467D0E8[i], &unk_14A860460[i], 0x800 * 200, 200, 0x800);
}

// One of the frontend's four, by offset: a pointer to memory with the buffer it goes to right after it.
struct MemoryAndBuffer
{
	void *memory;
	GfxBuffer buffer;
};

template <typename Device>
void CreateFrontendBuffers()  // 141DB2C20
{
	const D3D11_BUFFER_DESC readback = {0x700, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0};
	Device::CreateBuffer(&readback, &unk_1486C3968);
	sub_141DD34C0(unk_1486C3968, &readback, MEMORY_BUFFERS);
	const GfxImage *white = (const GfxImage *)DB_FindXAssetHeader(ASSET_TYPE_IMAGE, "$white", true, -1);
	GfxImage *whiteArray = (GfxImage *)unk_1486C3970;
	whiteArray->levelCount = white->levelCount;
	whiteArray->streaming = white->streaming;
	whiteArray->name = "$whiteArray";
	Image_Setup(whiteArray, white->width, white->height, 3, white->levelCount,
	            whiteArray->levelCount > 1 ? (unsigned int)IMAGE_ARRAY : IMAGE_ARRAY | IMAGE_NO_MIPMAPS, white->format);
	typename Device::Lock lock;
	Device::CopyWhite(white, whiteArray, &lock);

	for (int i = 0; i < 4; i++)
	{
		unk_14A503F40[i].count = 0x200;
		unk_14A503F40[i].memory = Allocate(0x1000);
	}
	for (int i = 0; i < 4; i++)
	{
		unk_14A503A60[i].count = 0x80;
		unk_14A503A60[i].memory = Allocate(0x400);
	}
	for (int i = 0; i < 4; i++)
	{
		unk_15488FA50[i].count = 3000;
		unk_15488FA50[i].memory = Allocate(0x1787700);
		unk_15488FA50[i].indices = Allocate(0x23280);
	}
	for (int i = 0; i < 4; i++)
	{
		unk_15488F9B0[i].count = 0x300;
		unk_15488F9B0[i].memory = Allocate(0x606000);
		unk_15488F9B0[i].indices = Allocate(0x23280);
	}

	for (int i = 0; i < FRONTEND_BUFFERS; i++)
	{
		char *data = unk_14A503FA0 + i * (long long)FRONTEND_BUFFER_STRIDE;
		MemoryAndBuffer *first = (MemoryAndBuffer *)data;                    // constants in the structure itself
		MemoryAndBuffer *second = (MemoryAndBuffer *)(data + 0x30);
		MemoryAndBuffer *blocks = (MemoryAndBuffer *)(data + 0x828);         // four of them, then the buffers over their starts
		GfxBuffer *constants = (GfxBuffer *)(data + 0x8E8);
		MemoryAndBuffer *more = (MemoryAndBuffer *)(data + 0x960);
		GfxBuffer *readWrite = (GfxBuffer *)(data + 0x10C0);
		MemoryAndBuffer *counters = (MemoryAndBuffer *)(data + 0x1110);
		first->memory = data + 0x470;
		second->memory = data + 0x60;
		data[0x820] = 0;
		memcpy(data + 0x70, unk_142ECC630, sizeof(unk_142ECC630));
		CreateConstants<Device>(&first->buffer, data + 0x470, 0x3B0);
		CreateConstants<Device>(&second->buffer, second->memory, 0x410);
		static const struct { unsigned int size, stride, count, constants; } shapes[4] = {
			{0x19000, 0x50, 0x500, 0}, {0x1E000, 0xF0, 0x200, 0xFFF0}, {0x1C000, 0xE0, 0x200, 0xEEE0}, {72000, 0x60, 750, 0xFFC0}};
		for (int k = 0; k < 4; k++)
			CreateStructuredWithMemory<Device>(&blocks[k].memory, &blocks[k].buffer, shapes[k].size, shapes[k].stride, shapes[k].count);
		for (int k = 1; k < 4; k++)
			CreateConstants<Device>(&constants[k - 1], blocks[k].memory, shapes[k].constants);
		CreateStructuredWithMemory<Device>(&more[0].memory, &more[0].buffer, 0x1200, 0x90, 0x20);
		CreateStructuredWithMemory<Device>(&more[1].memory, &more[1].buffer, 0x8000, 0x80, 0x100);
		R_CreateGfxBuffer(readWrite, GFX_BUFFER_READ_WRITE, nullptr, 0x700, 1, true, false);
		*(void **)(data + 0x10E8) = readWrite;
		*(int *)((char *)first->memory + 0x340) = 0;
		for (int k = 0; k < 3; k++)
			((void **)(data + 0x10F0))[k] = unk_15465F930[k] + 0x108;
		*(void **)(data + 0x1108) = unk_14A32C778;
		counters[1].memory = AllocateZeroed(0x40);
		counters[2].memory = AllocateZeroed(0x40);
		counters[0].memory = AllocateZeroed(0x40);
		static const int order[3] = {1, 2, 0};
		for (int k : order)
			CreateStructured<Device>(&counters[k].buffer, counters[k].memory, 0x40, 4, 0x10);
	}
	Device::Unlock(&lock);
}

template <typename Device>
void CreateDrawBuffers()  // 141E07710
{
	enum { GROUPS = 3, PER_GROUP = 32 };
	for (int i = 0; i < 4; i++)
	{
		char *frame = unk_14B21EE80 + i * 0x21F0;
		MemoryAndBuffer *constants = (MemoryAndBuffer *)frame;
		constants->memory = AllocateZeroed(0x90);
		CreateConstants<Device>(&constants->buffer, constants->memory, 0x90);
		for (int j = 0; j < GROUPS; j++)
		{
			// a block of 0x4000 words, then 32 of 0x20; after each buffer how much of it is in use
			char *group = frame + 0x30 + j * 0xB40;
			for (int k = 0; k < PER_GROUP; k++)
			{
				MemoryAndBuffer *small = (MemoryAndBuffer *)(group + 0x438 + k * 0x38);
				char *memory = AllocateZeroed(0x80);
				small->memory = memory;
				R_CreateGfxBuffer(&small->buffer, GFX_BUFFER_DYNAMIC, memory, 4, 0x20, false, true);
				*(int *)(small + 1) = 0;
			}
			MemoryAndBuffer *large = (MemoryAndBuffer *)(group + 0x400);
			large->memory = AllocateCleared(0x10000);
			R_CreateGfxBuffer(&large->buffer, GFX_BUFFER_DYNAMIC, large->memory, 4, 0x4000, false, true);
			*(int *)(large + 1) = 0;
		}
	}
}

// The parts of 141DA7EB0 without a device call of their own, in its order.
inline void CreateParticleBuffers()
{
	enum { FRAMES = 6, STRIDE = 0x4A0A8, SECOND_STRIDE = 0x18030, COUNT = 0x800 };
	for (int i = 0; i < FRAMES; i++)
	{
		GfxBuffer *buffers = (GfxBuffer *)((char *)unk_14A06DC60 + i * (long long)STRIDE);
		R_CreateGfxBuffer(&buffers[0], GFX_BUFFER_DYNAMIC, nullptr, 0x20, COUNT, false, true);
		R_CreateGfxBuffer(&buffers[1], GFX_BUFFER_DYNAMIC, nullptr, 0x40, COUNT, false, true);
		R_CreateGfxBuffer(&buffers[2], GFX_BUFFER_READ_WRITE, nullptr, 0x40, COUNT, true, true);
		R_CreateGfxBuffer(&buffers[3], GFX_BUFFER_DYNAMIC, nullptr, 0x30, COUNT, false, true);
	}
	for (int i = 0; i < FRAMES; i++)
		R_CreateGfxBuffer((GfxBuffer *)((char *)unk_149FADB40 + i * (long long)SECOND_STRIDE), GFX_BUFFER_DYNAMIC, nullptr, 0x30, COUNT,
		                  false, true);
	for (int i = 0; i < 2; i++)
		R_CreateRWTexture(&unk_147C8D700[i], &unk_147C8D6E0[i], 8, 8, 0x800, 1, IMAGE_ARRAY, DXGI_FORMAT_R11G11B10_FLOAT,
		                  "computeSpriteLightmap");
}

inline void ResetStreaming()
{
	enum { NODE_SIZE = 0x40, NODE_COUNT = 0x8000, NODE_NEXT = 0x38, FIRST_FREE = 0x200060 };
	sub_141D6AFC0();
	unk_150042D58 = _PMem_Alloc(0x470210, 16, nullptr, 2);
	memset(unk_150042D58, 0, 0x470210);
	sub_141D86C50();
	unk_1430FA790 = unk_149AD7A50;
	memset(unk_1484B2B00, 0, sizeof(unk_1484B2B00));
	for (long long i = 0; i < NODE_COUNT - 1; i++)
		*(char **)(unk_1484B2B00 + i * NODE_SIZE + NODE_NEXT) = unk_1484B2B00 + (i + 1) * NODE_SIZE;
	*(char **)(unk_1484B2B00 + FIRST_FREE) = unk_1484B2B00;
	char *counters = unk_148C14060;
	*(long long *)(counters + 0x4) = 0;
	*(long long *)(counters + 0xC) = 1;
	*(int *)(counters + 0x14) = 0;
	*(int *)(counters + 0x13C) = 0;
	*(int *)(counters + 0x104) = 0;
	*(int *)(counters + 0x100) = -1;
	memset(unk_148B4AC00, 0, sizeof(unk_148B4AC00));
	memset(unk_148A65B00, 0, sizeof(unk_148A65B00));
	memset(unk_148BEBF80, 0, sizeof(unk_148BEBF80));
	*(long long *)(counters + 0xC0) = 0;
	*(long long *)(counters + 0xC8) = 0;
	*(int *)(counters + 0xD0) = 0;
	counters[0xBC] = 1;
	*(int *)(counters + 0x150) = -1;
	*(int *)(counters + 0x0) = 0;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	*(long long *)(counters + 0x90) = now.QuadPart;
	*(int *)(counters + 0x98) = 0;
	*(long long *)(counters + 0xA0) = 0;
	counters[0x14C] = 0;
	unk_150446E7B = true;
	Dvar_SetModifiedCallback(r_modelLodLimit, sub_141DFDD80);
}

inline void CreateDynamicBuffers()
{
	gfxBuf_dynamicVertexBuffer.used = 0;
	gfxBuf_dynamicVertexBuffer.total = 0x1180000;
	const D3D11_BUFFER_DESC verts = {0x1180000, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
	R_CreateBufferEx(&verts, nullptr, &gfxBuf_dynamicVertexBuffer.buffer, 0);
	gfxBuf_dynamicVertexBuffer.verts = nullptr;
	unk_14A32C1E0.used = 0;
	unk_14A32C1E0.total = 0x100000;
	const D3D11_BUFFER_DESC indices = {0x200000, D3D11_USAGE_DYNAMIC, D3D11_BIND_INDEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
	R_CreateBufferEx(&indices, nullptr, &unk_14A32C1E0.buffer, 0);
}

inline void CreateNoise()
{
	struct
	{
		const void *const *table;
		void *unused[6];
		void *self;
	} function;
	function.table = unk_142F27760;
	function.self = &function;
	sub_14156A7D0(&function);
	const void *data = unk_142EC7630;
	const int size = sizeof(unk_142EC7630);
	sub_141D7F210(nullptr, &data, &size);
}

enum
{
	GLYPH_CACHE_SIZE = 0x800,
};

template <typename Device>
bool StartFontCache()  // 141DA0770
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_GLYPH_CACHE, SCOPED_CRITSECT_NORMAL);
	unk_1486EFAE8 = &unk_150446D60;
	unk_150446D60.name = "$fontcache";
	unk_150446D60.category = 4;
	if (!unk_150446E68)
	{
		unk_150446E70 = unk_14310FEC0(unk_150447490, 0x200000, 2, 2, nullptr, "FreeType", 0);
		unk_15065F490.alloc = sub_141D9C810;
		unk_15065F490.free = sub_141D9C840;
		unk_15065F490.realloc = sub_141D9C860;
		unk_15065F490.user = unk_150446E70;
		if (FT_New_Library(&unk_15065F490, &unk_150446E68))
		{
			ScopedCriticalSection_Destruct(&lock);
			return false;
		}
		FT_Add_Default_Modules(unk_150446E68);
		unk_1486EFAE8->format = DXGI_FORMAT_A8_UNORM;
		unk_1486EFAE8->levelCount = 1;
		Image_Setup(unk_1486EFAE8, GLYPH_CACHE_SIZE, GLYPH_CACHE_SIZE, 1, 0, IMAGE_NO_MIPMAPS, DXGI_FORMAT_A8_UNORM);
		Device::CreateGlyphStaging(GLYPH_CACHE_SIZE);
	}
	sub_141D9CA40();
	ScopedCriticalSection_Destruct(&lock);
	return true;
}

// The whole target, in a render state
inline void SetWholeViewport(char *state)
{
	int *rect = (int *)(state + STATE_VIEWPORT_RECT);
	rect[0] = 0;
	rect[1] = 0;
	rect[2] = vidConfig_displayWidth;
	rect[3] = vidConfig_displayHeight;
}

// A slot of the render thread's input that names a render target to read: an image, no target
inline void SetInputImage(unsigned int slot, void *image)
{
	*(void **)(unk_1484B11A0 + INPUT_CODE_IMAGES + slot * 8) = image;
	*(void **)(unk_1484B11A0 + INPUT_CODE_TEXTURES + slot * 8) = nullptr;
	unk_1484B11A0[INPUT_CODE_IMAGE_TARGETS + slot * 12] = 0;
	*(int *)(unk_1484B11A0 + INPUT_CODE_IMAGE_TARGETS + slot * 12 + 8) = -1;
}

template <typename Device>
bool StartRenderer(const GfxWindowParms *wndParms)  // 141DAB5A0
{
	if (Dvar_GetInt(r_fullscreen) == 2)
	{
		sub_141DA94D0();
		sub_141DAB810(wndParms);
	}
	R_StoreWindowSettings(wndParms);
	SetWholeViewport(gfxCmdBufSourceState);
	if (!sub_141DA7EB0())
		return false;
	memset(unk_143B10F80, 0, 0x1EA4);
	memset(unk_143B10F80 + 0x1EB4, 0, 0x36C);
	*(int *)(unk_143B10F80 + 0x1EA8) = 1;
	*(int *)(unk_143B10F80 + 0x1EA4) = 1;
	*(long long *)(unk_143B10F80 + 0x1EAC) = -1;
	*(int *)(unk_143B10F80 + 0x22C0) = 0;
	*(HANDLE *)(unk_143B10F80 + 0x22C8) = CreateEventA(nullptr, 1, 0, nullptr);
	Sys_CreateThread((void *)sub_141362390, SYS_THREAD_VIDEO);
	if (sys_threadHandle[SYS_THREAD_VIDEO])
		ResumeThread(sys_threadHandle[SYS_THREAD_VIDEO]);
	SetInputImage(20, unk_1486EFA90);
	SetInputImage(21, unk_1486EFAA8);
	unk_14F2B48B6 = 1;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	memset(unk_1484B11A0, 0, STATE_INPUT_SIZE);
	*(void **)(gfxCmdBufSourceState + STATE_DEVICE) = dx_context;
	Device::SetTriangles();
	sub_141DF1770(gfxCmdBufSourceState, backEndData, unk_1484B11A0);
	SetWholeViewport(gfxCmdBufSourceState);
	RB_SetRenderTarget(gfxCmdBufSourceState, RENDER_TARGET_BACK_BUFFER);
	ScopedCriticalSection_Destruct(&lock);
	unk_14A333F7C = 1.0f;
	sub_141DE28B0();
	Material_Init();
	return true;
}

inline void CreateReadWrite(GfxImageAndView *out, unsigned int width, unsigned int height, unsigned int depth, unsigned int flags,
	int format, const char *name)
{
	R_CreateRWTexture(&out->image, &out->rwTexture, width, height, depth, 1, flags, format, name);
}

template <typename Device>
void CreateLightingTextures(unsigned int index, unsigned int width, unsigned int height)  // 141DB2630
{
	const unsigned int tilesWide = (width + 7) >> 3, tilesHigh = (height + 7) >> 3;
	const unsigned int cellsWide = (width + 63) >> 6, cellsHigh = (height + 63) >> 6;
	if (index == 0)
	{
		for (int i = 0; i < 3; i++)
			CreateReadWrite((GfxImageAndView *)unk_15465F930[i], 9, 1, 1, IMAGE_NO_GPU_TRANSFER, DXGI_FORMAT_R32_FLOAT, "exposureAdaptionBuffer");
		unk_15465F828 = nullptr;
	}
	GfxLightingTextures *out = &unk_14A4FE020[index];
	out->width = width;
	out->height = height;
	const int format = DXGI_FORMAT_R32_UINT;
	CreateReadWrite(&out->lightCull, cellsWide, cellsHigh, 0x100, IMAGE_ARRAY, format, "lightCullTexture");
	CreateReadWrite(&out->probeCull, cellsWide, cellsHigh, 0x100, IMAGE_ARRAY, format, "probeCullTexture");
	CreateReadWrite(&out->decalCull, cellsWide, cellsHigh, 0x100, IMAGE_ARRAY, format, "decalCullTexture");
	R_CreateRWTexture(&out->volumetricProbeCull, &out->volumetricProbeCullRW, cellsWide, cellsHigh, 0x100, 1, IMAGE_ARRAY, format,
		"volumetricProbeCullTexture");
	R_CreateRWTexture(&out->volumetricSpotLightCull, &out->volumetricSpotLightCullRW, cellsWide, cellsHigh, 0x10, 1, IMAGE_ARRAY, format,
		"volumetricSpotLightCullTexture");
	R_CreateRWTexture(&out->volumetricOmniLightCull, &out->volumetricOmniLightCullRW, cellsWide, cellsHigh, 0x10, 1, IMAGE_ARRAY, format,
		"volumetricOmniLightCullTexture");
	CreateReadWrite(&out->tileClass, tilesWide, tilesHigh, 1, IMAGE_ARRAY, format, "tileClassTexture");
	for (int i = 0; i < 3; i++)
	{
		GfxRWTexture (*levels)[3] = out->uberResolveRW;
		R_CreateRWTexture(&out->uberResolve[i], &levels[0][i], (width + 1) >> 1, (height + 1) >> 1, 1, 6, 0,
			DXGI_FORMAT_R16_FLOAT, "uberResolveDepthDownSampleTexture");
		for (int level = 1; level < 6; level++)
		{
			if (levels[level][i].view)
				Device::Release(levels[level][i].view);
			levels[level][i].view = nullptr;
		}
		for (unsigned int level = 1; level < 6; level++)
			Device::CreateReadWriteView(&levels[0][i], DXGI_FORMAT_R16_FLOAT, level, &levels[level][i].view);
	}
	R_ReleaseGfxBuffer(&out->tileClassBuffer);
	R_CreateGfxBuffer(&out->tileClassBuffer, GFX_BUFFER_READ_WRITE, unk_15465F828, 4, (int)(tilesHigh * tilesWide * 32), true, true);
}

template <typename Device>
void CreateFog(unsigned int index, unsigned int width, unsigned int height)  // 141D5A390
{
	const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + 0x28;
	const unsigned int volumeWidth = (unsigned int)(target->baseWidth >> 2) * width / (unsigned int)vidConfig_sceneWidth;
	const unsigned int volumeHeight = (unsigned int)(target->baseHeight >> 2) * height / (unsigned int)vidConfig_sceneHeight;
	if (index == 0 && !unk_14FB7FF0F)
	{
		unk_14FD0447C = 0;
		memset(unk_14A322650, 0, sizeof(unk_14A322650));
		for (GfxFogConstants &fog : unk_14A322650)
			CreateStructuredWithMemory<Device>(&fog.data, &fog.buffer, 0x40 * 0xD0, 0xD0, 0x40);
		unk_14FB7FF0F = true;
	}
	if (Dvar_GetBool(unk_1486BF690) && Dvar_GetBool(unk_1486BF7A8))
		CreateReadWrite(&unk_14FEB3190[index], volumeWidth, volumeHeight, 0x40, IMAGE_3D, DXGI_FORMAT_R11G11B10_FLOAT,
			"volumetricLightVolume");
}

template <typename Device>
void CreateSpriteCull(unsigned int index, unsigned int width, unsigned int height)  // 14156BDA0
{
	const unsigned int wide = (width + 31) >> 5, high = (height + 31) >> 5;
	GfxSpriteCullTextures *out = &unk_14FB97CE0[index];
	CreateReadWrite(&out->rough, wide, high, 0x40, IMAGE_ARRAY, DXGI_FORMAT_R32_UINT, "spriteCullRough");
	CreateReadWrite(&out->roughRough, wide, high, 2, IMAGE_ARRAY, DXGI_FORMAT_R32_UINT, "spriteCullRoughRough");
	CreateReadWrite(&out->depthRough, wide, high, 1, IMAGE_TYPELESS, DXGI_FORMAT_R32_FLOAT, "spriteCullzRough");
	if (out->depthRoughAsUint)
		Device::Release(out->depthRoughAsUint);
	out->depthRoughAsUint = nullptr;
	Device::CreateReadWriteView(&out->depthRough.rwTexture, DXGI_FORMAT_R32_UINT, 0, &out->depthRoughAsUint);
}
}
