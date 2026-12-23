// glass/glass_renderer_bodies.h (reconstructed): the body of GlassRenderer's constructor. What it asks of the device beyond
// functions that have a Vulkan version is startup::CreateStructured's view (gfx_d3d/r_startup_bodies.h), from the class `Device`;
// its FIXED is 1 for the enhanced build, which leaves out the original's mistakes.
// Field names are descriptive.
#pragma once

#include <string.h>

#include "gfx_d3d/r_code_image_bodies.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_meshdata.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "glass/glass_renderer.h"
#include "universal/dvar.h"
#include "vcruntime_statics.h"

namespace glass
{
// Memory handed out from the front, for as long as the map is there.
struct Arena
{
	char *base;
	unsigned int size;
	unsigned int used;

	// Null when there is not enough left; the alignment is taken from what is left all the same.
	void *Allocate(unsigned int bytes, unsigned int alignment)
	{
		const unsigned int low = (unsigned int)(unsigned long long)base;
		used = ((used + (alignment - 1) + low) & ~(alignment - 1)) - low;
		if (used + bytes > size)
			return nullptr;
		void *memory = base + used;
		used += bytes;
		return memory;
	}
	template <typename T>
	T *Allocate(unsigned int bytes)
	{
		return (T *)Allocate(bytes, 16);
	}
};

// Objects of one kind: the free ones and those in use, each in a list. What an object is follows this head.
struct PoolItem
{
	PoolItem *previous;
	PoolItem *next;
	unsigned int tag;    // of its pool, to notice one given back to another
};
struct Pool
{
	PoolItem *items;
	PoolItem *free;
	PoolItem *inUse;
	unsigned int count;
	int used;
	int mostUsed;
	unsigned int tag;
};
static_assert(sizeof(Pool) == 0x28, "Pool");

// Nodes for lists: what is free is a list through the first pointer.
struct NodeAllocator
{
	void *memory;
	void **free;
	unsigned int nodeSize;
	int count;
	int used;
	int mostUsed;
};
struct List
{
	NodeAllocator *allocator;
	void **head;
	void *unknown10;
};

struct HeapBlock
{
	char *end;           // of what is used: the block's own start of free memory
	HeapBlock *previousUsed;
	void *unknown10;
	HeapBlock *next;
	HeapBlock *previous;
};

struct RangeAllocator    // 0x40 bytes; 142661F10 sets it up
{
	char unknown[0x40];
};

enum
{
	GROUP_SIZE = 0x98,
	SHARD_SIZE = 0xF0,
	PHYSICS_SIZE = 0xC0,
	SMALL_SIZE = 0x20,
	SMALL_COUNT = 1000,
	OUTLINE_SIZE = 0x28,
	OUTLINE_MAX = 1500,
	SHARD_STATE_SIZE = 0x30,
	RANGE_SIZE = 0x30,
	NODE_COUNT = 400,
	NODE_SIZE = 0x20,
	OUTLINE_SIDES_MAX = 22,
	VERTEX_SIZE = 32,
	GLASS_SIZE = 0x88,
	GPU_ALIGNMENT = 256,
	WORLD_MINS = 0x2C0,
	WORLD_MAXS = 0x2CC,
	MESH_FRAMES = 2,
	FRONTEND_STRIDE = 0xF9760,
};
}

struct GlassRenderer
{
	const dvar_t *dvars[6];
	char unknown0030[0xC];
	volatile int lock;                               // +0x003C
	float mins[3];                                   // +0x0040
	float maxs[3];
	float cellScale[3];                              // +0x0058 one over the size of a cell
	float floor;                                     // +0x0064
	char unknown0068[0x4070 - 0x68];
	unsigned char *outlineIndices[glass::OUTLINE_SIDES_MAX];  // +0x4070 the triangles of a shard's faces and edges, by its sides
	char unknown4120[0x8128 - 0x4120];
	glass::NodeAllocator nodes;                      // +0x8128
	void *heap;                                      // +0x8148
	glass::HeapBlock *heapFirst;
	glass::HeapBlock *heapLast;
	glass::HeapBlock *heapNow;                       // +0x8160
	unsigned int heapFree;
	glass::Pool *groups;                             // +0x8170
	glass::Pool *shards;
	glass::Pool *physics;
	glass::Pool *small;                              // +0x8188
	glass::List *lists[2];                           // +0x8190
	char unknown81A0[0x82A8 - 0x81A0];
	glass::RangeAllocator vertexRanges;              // +0x82A8 its last field but two is cleared before it is set up
	glass::RangeAllocator indexRanges;               // +0x82E8
	int unknown8328;
	glass::Pool *outlines;                           // +0x8330
	void *shardStates[3];                            // +0x8338
	GfxBuffer shardStateBuffers[3];                  // +0x8350
};
static_assert(__builtin_offsetof(GlassRenderer, nodes) == 0x8128 && __builtin_offsetof(GlassRenderer, groups) == 0x8170 &&
              __builtin_offsetof(GlassRenderer, vertexRanges) == 0x82A8 && __builtin_offsetof(GlassRenderer, shardStateBuffers) == 0x8350 &&
              __builtin_offsetof(GlassRenderer, heapNow) == 0x8160, "GlassRenderer");

extern glass::Arena unk_1494B2C88;         // the map's memory for glass, and the part of it the GPU's buffers are filled from
extern glass::Arena unk_1494B2CA0;
extern char unk_14A8EABE0[];               // GfxMeshData: the glass mesh in each of the frontend's data
extern const char *unk_1486B2BB8;          // the map's world: its bounds are at +0x2C0
extern int unk_15A3FA4C4;                  // three counters' numbers, and their guards
extern int unk_15A3FA4F4;
extern int unk_15A3FA500;
extern int unk_15A3FA4A0;
extern int unk_15A3FA4E8;
extern int unk_15A3FA494;
void sub_142661F10(glass::RangeAllocator *ranges, void *memory, int size, void *blocks, unsigned int blockCount);
void GlassRenderer_Reset(GlassRenderer *self);  // 14266ACA0

namespace glass
{
inline Pool *MakePool(unsigned int count, unsigned int itemSize)
{
	Pool *pool = unk_1494B2C88.Allocate<Pool>(sizeof(Pool));
	char *item = unk_1494B2C88.Allocate<char>(count * itemSize);
	pool->free = nullptr;
	pool->inUse = nullptr;
	pool->items = (PoolItem *)item;
	pool->count = count;
	pool->used = 0;
	pool->mostUsed = 0;
	pool->tag = ((unsigned int)(unsigned long long)pool & 0xFFFF) | 0xDEAD0000;
	for (unsigned int i = 0; i < pool->count; i++, item += itemSize)
	{
		PoolItem *made = (PoolItem *)item;
		made->tag = pool->tag;
		if (pool->free)
			pool->free->previous = made;
		made->next = pool->free;
		made->previous = nullptr;
		pool->free = made;
	}
	return pool;
}

inline List *MakeList(NodeAllocator *allocator)
{
	List *list = unk_1494B2C88.Allocate<List>(sizeof(List));
	list->head = nullptr;
	list->allocator = allocator;
	list->unknown10 = nullptr;
	allocator->used++;
	if (allocator->used > allocator->mostUsed)
		allocator->mostUsed = allocator->used;
	void **node = allocator->free;
	allocator->free = (void **)node[0];
	node[0] = node;
	node[1] = node;
	list->head = node;
	return list;
}

inline void MakeNodes(NodeAllocator *allocator)
{
	char *node = unk_1494B2C88.Allocate<char>(NODE_COUNT * NODE_SIZE);
	allocator->memory = node;
	allocator->nodeSize = NODE_SIZE;
	allocator->count = NODE_COUNT;
	allocator->used = 0;
	allocator->mostUsed = 0;
	allocator->free = (void **)node;
	for (unsigned int i = 0; i < (unsigned int)allocator->count - 1; i++, node += allocator->nodeSize)
		*(char **)node = node + allocator->nodeSize;
	*(void **)node = nullptr;
}

inline void MakeHeap(GlassRenderer *self, int size)
{
	char *memory = unk_1494B2C88.Allocate<char>((unsigned int)size);
	self->heap = memory;
	HeapBlock *first = (HeapBlock *)(((unsigned long long)memory + 15) & ~15ull);
	HeapBlock *last = (HeapBlock *)(((unsigned long long)memory + size - 0x39) & ~15ull);
	self->heapFirst = first;
	*first = {};
	self->heapLast = last;
	*last = {};
	first->next = last;
	first->end = (char *)first->next;
	first->previous = nullptr;
	first->previousUsed = nullptr;
	last->previous = first;
	last->previousUsed = last->previous;
	last->next = nullptr;
	last->end = nullptr;
	self->heapNow = first;
	unsigned int used = 0;
	for (const HeapBlock *block = first; block; block = block->next)
		used += block->end ? (unsigned int)(unsigned long long)block->end - (unsigned int)(unsigned long long)block : 0;
	self->heapFree = (unsigned int)(unsigned long long)self->heapLast - (unsigned int)(unsigned long long)self->heapFirst - used;
}

// A shard is its outline twice, front and back, then four vertices for each side: pairs of a corner's number and which part of
// the shard it is on (0 front, 1 back, from 2 the sides).
inline void MakeOutline(unsigned char *out, unsigned char sides)
{
	unsigned char at = 0;
	for (unsigned int i = 0; i < sides; i++, at = (unsigned char)(at + 2))
	{
		const unsigned char second = (unsigned char)(at + 1);
		out[at * 2] = at;
		out[at * 2 + 1] = 0;
		out[second * 2] = second;
		out[second * 2 + 1] = 1;
	}
	for (unsigned char side = 0; side < sides; side++, at = (unsigned char)(at + 4))
	{
		unsigned char *pair = out + at * 2;
		const unsigned char next = (unsigned char)((side + 1) % sides * 2);
		pair[0] = (unsigned char)(side * 2);
		pair[2] = (unsigned char)(side * 2 + 1);
		pair[4] = next;
		pair[6] = (unsigned char)(next + 1);
		pair[1] = pair[3] = pair[5] = pair[7] = (unsigned char)(side + 2);
	}
}

// static const int counter = sub_142380730(name);
inline int CounterOnce(int *guard, int *counter, const char *name)
{
	if (*guard > _Init_thread_epoch)
	{
		_Init_thread_header(guard);
		if (*guard == -1)
		{
			*counter = sub_142380730(name);
			_Init_thread_footer(guard);
		}
	}
	return *counter;
}

inline float Least(float a, float b) { return a < b ? a : b; }     // minss, maxss: b when either is no number
inline float Most(float a, float b) { return a > b ? a : b; }

inline void MakeMeshBuffer(void **buffer, unsigned int size, unsigned int bindFlags)
{
	const D3D11_BUFFER_DESC desc = {size, D3D11_USAGE_DYNAMIC, bindFlags, D3D11_CPU_ACCESS_WRITE, 0, 0};
	R_CreateBufferEx(&desc, nullptr, buffer, 0);
}

// As much of the memory asked for as there is. How many vertices it is for in `*count`.
template <typename Device>
inline char *AllocateVertices(unsigned int wanted, unsigned int *count)
{
	Arena *arena = &unk_1494B2CA0;
	arena->Allocate(0, GPU_ALIGNMENT);
	if (Device::FIXED)
	{
		// The alignment may have gone past the end: nothing fits then
		const unsigned int room = arena->used < arena->size ? (arena->size - arena->used) / VERTEX_SIZE : 0;
		*count = wanted < room ? wanted : room;
		return *count ? (char *)arena->Allocate(*count * VERTEX_SIZE, GPU_ALIGNMENT) : nullptr;
	}
	unsigned int fits = (arena->size - arena->used) / VERTEX_SIZE;
	if ((int)wanted <= (int)fits)
		fits = wanted;
	char *verts = nullptr;
	for (; fits; fits -= 4)                // a number that isn't a multiple of 4 goes past 0 and never gets there (B0143)
	{
		verts = (char *)arena->Allocate(fits * VERTEX_SIZE, GPU_ALIGNMENT);
		if (verts)
			break;
	}
	*count = fits;
	return verts;
}

template <typename Device>
inline GlassRenderer *Construct(GlassRenderer *self, const Glasses *glasses)  // 142669A90
{
	self->lock = 0;
	self->nodes.memory = nullptr;
	*(int *)(self->vertexRanges.unknown + 0x3C) = 0;
	*(int *)(self->indexRanges.unknown + 0x3C) = 0;
	self->unknown8328 = 0;
	for (GfxBuffer &buffer : self->shardStateBuffers)
	{
		buffer.buffer = nullptr;
		buffer.rwView = nullptr;
		buffer.view = nullptr;
		buffer.data = nullptr;
		buffer.size = 0;
	}
	MakeNodes(&self->nodes);
	self->lists[0] = MakeList(&self->nodes);
	self->lists[1] = MakeList(&self->nodes);
	self->groups = MakePool(glasses->groupCount, GROUP_SIZE);
	self->shards = MakePool(glasses->shardCount, SHARD_SIZE);
	self->physics = MakePool(glasses->physicsCount, PHYSICS_SIZE);
	self->small = MakePool(SMALL_COUNT, SMALL_SIZE);
	MakeHeap(self, glasses->heapSize);
	for (unsigned int sides = 1; sides <= OUTLINE_SIDES_MAX; sides++)
	{
		self->outlineIndices[sides - 1] = nullptr;
		if (sides < 3)
			continue;
		self->outlineIndices[sides - 1] = unk_1494B2C88.Allocate<unsigned char>(sides * 12);
		MakeOutline(self->outlineIndices[sides - 1], (unsigned char)sides);
	}
	for (int i = 0; i < 3; i++)
	{
		self->shardStates[i] = unk_1494B2CA0.Allocate(glasses->shardCount * SHARD_STATE_SIZE, 16);
		memset(self->shardStates[i], 0, glasses->shardCount * (unsigned long long)SHARD_STATE_SIZE);
		startup::CreateStructured<Device>(&self->shardStateBuffers[i], self->shardStates[i], glasses->shardCount * SHARD_STATE_SIZE,
			SHARD_STATE_SIZE, glasses->shardCount);
	}
	const int outlines = (int)((unsigned int)glasses->outlineCount * 2);
	self->outlines = MakePool((unsigned int)(outlines < OUTLINE_MAX ? outlines : OUTLINE_MAX), OUTLINE_SIZE);

	void *indexBlocks = unk_1494B2C88.Allocate((unsigned int)glasses->blockCount * RANGE_SIZE, 16);
	void *vertexBlocks = unk_1494B2C88.Allocate((unsigned int)glasses->blockCount * RANGE_SIZE, 16);
	unsigned short *indices = (unsigned short *)unk_1494B2CA0.Allocate((unsigned int)glasses->indexCount * 2, GPU_ALIGNMENT);
	unsigned int vertexCount;
	char *verts = AllocateVertices<Device>(glasses->vertexCount, &vertexCount);
	if (vertexCount < glasses->vertexCount)
	{
		const int counter = CounterOnce(&unk_15A3FA4C4, &unk_15A3FA4F4, "glass_missing_verts");
		codeimage::KeepMost(counter, glasses->vertexCount - vertexCount);
	}
	const int indexCount = glasses->indexCount;
	for (int i = 0; i < MESH_FRAMES; i++)
	{
		GfxMeshData *mesh = (GfxMeshData *)(unk_14A8EABE0 + i * (long long)FRONTEND_STRIDE);
		MakeMeshBuffer(&mesh->ib, (unsigned int)indexCount * 2, D3D11_BIND_INDEX_BUFFER);
		// The device makes no buffer of nothing, and R_CreateBufferEx then ends the game
		const unsigned int room = Device::FIXED && !vertexCount ? 1 : vertexCount;
		MakeMeshBuffer(&mesh->vb.buffer, room * VERTEX_SIZE, D3D11_BIND_VERTEX_BUFFER);
		mesh->totalIndexCount = (unsigned int)indexCount;
		mesh->indices = indices;
		mesh->vertSize = VERTEX_SIZE;
		mesh->vb.total = (int)(vertexCount * VERTEX_SIZE);
		mesh->vb.verts = verts;
		mesh->indexCount = mesh->totalIndexCount;
		mesh->vb.used = mesh->vb.total;
	}
	sub_142661F10(&self->vertexRanges, verts, (int)(vertexCount * VERTEX_SIZE), vertexBlocks, (unsigned int)glasses->blockCount);
	sub_142661F10(&self->indexRanges, indices, (int)((unsigned int)glasses->indexCount * 2), indexBlocks, (unsigned int)glasses->blockCount);
	const int unused = CounterOnce(&unk_15A3FA500, &unk_15A3FA4A0, "glass_unused_mem");
	codeimage::KeepMost(unused, unk_1494B2C88.size - unk_1494B2C88.used);
	const int unusedGpu = CounterOnce(&unk_15A3FA4E8, &unk_15A3FA494, "glass_unused_gfx_mem");
	codeimage::KeepMost(unusedGpu, unk_1494B2CA0.size - unk_1494B2CA0.used);

	self->dvars[0] = Dvar_RegisterInt(0x829A1355, "", 125, 0, 400, 0x40, "", false);
	self->dvars[1] = Dvar_RegisterFloat(0xA246A9A5, "", 20.0f, 1.0f, 100.0f, 0x40, "", false);
	self->dvars[2] = Dvar_RegisterBool(0x505E18E5, "", true, 0x100, "", false);
	self->dvars[3] = Dvar_RegisterBool(0xDC177DB3, "", true, 0x100, "", false);
	self->dvars[4] = Dvar_RegisterBool(0x67CDA3FD, "", true, 0x100, "", false);
	self->dvars[5] = Dvar_RegisterBool(0x5F925E07, "", true, 0x100, "", false);

	// the box around all glass, half as large again on each side, within the map
	const float largest = 3.4028235e38f;
	for (int i = 0; i < 3; i++)
	{
		self->mins[i] = largest;
		self->maxs[i] = -largest;
	}
	for (unsigned int glass = 0; glass < glasses->count; glass++)
	{
		const float *bounds = (const float *)(glasses->glasses + glass * (unsigned long long)GLASS_SIZE + 0x28);
		for (int i = 0; i < 3; i++)
		{
			self->mins[i] = Least(self->mins[i], bounds[i]);
			self->maxs[i] = Most(self->maxs[i], bounds[3 + i]);
		}
	}
	const float *worldMins = (const float *)(unk_1486B2BB8 + WORLD_MINS), *worldMaxs = (const float *)(unk_1486B2BB8 + WORLD_MAXS);
	const float cells[3] = {0.00048828125f, 0.00048828125f, 0.0009765625f};  // 1/2048, 1/2048, 1/1024
	for (int i = 0; i < 3; i++)
	{
		const float half = (self->maxs[i] - self->mins[i]) * 0.5f;
		self->mins[i] -= half;
		self->maxs[i] = half + self->maxs[i];
		self->mins[i] = Most(self->mins[i], worldMins[i]);
		self->maxs[i] = Least(self->maxs[i], worldMaxs[i]);
		self->cellScale[i] = 1.0f / Most((self->maxs[i] - self->mins[i]) * cells[i] * 1.1f, 32.0f);
	}
	self->floor = worldMins[2] + 5.0f;
	GlassRenderer_Reset(self);
	return self;
}
}
