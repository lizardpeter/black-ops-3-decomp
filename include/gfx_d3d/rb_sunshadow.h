// gfx_d3d/rb_sunshadow.h (reconstructed): the sun's shadow maps. File name from the PS4 builds' source file.
#pragma once

#include "gfx_d3d/r_buffers.h"

struct ComputeShaderSetEntry;

// What of a kept shadow map to draw again: a grid of tiles, and lists of them for the compute shaders. Names descriptive.
struct GfxShadowTileList
{
	const void *data;
	GfxBuffer buffer;               // +0x08
	unsigned int count;             // +0x30
	unsigned int unknown34;
};
struct GfxShadowCachePart
{
	signed char tiles[0x400];       // rows of as many as the cache has tiles along a side
	GfxShadowTileList cleared;      // +0x400 16 bytes each
	GfxShadowTileList copied[32];   // +0x438 4 bytes each
	int copiedCount;                // +0xB38
	int quadCount;                  // +0xB3C
};
static_assert(sizeof(GfxShadowCachePart) == 0xB40 && offsetof(GfxShadowCachePart, copiedCount) == 0xB38, "GfxShadowCachePart");
struct GfxShadowCache
{
	void *unknown00;
	GfxBuffer constants;            // +0x08
	GfxShadowCachePart parts[1];    // +0x30 as many as there are cascades
};
static_assert(offsetof(GfxShadowCache, parts) == 0x30, "GfxShadowCache");

// 141D70190 gathers neighbouring tiles that are 2 or less into rectangles, and calls a function with what it refers to for each. The
// function (141D70070) adds a quad to a mesh.
struct GfxTileWalk
{
	int size;
	int start[2];                   // where a rectangle starts, while one is open
	bool open;
};
struct GfxTileQuads
{
	int *size;
	struct GfxMeshData **mesh;
	unsigned int *vertex;
};
void sub_141D70190(GfxTileWalk *walk, const signed char *tiles, const GfxTileQuads *quads);

void sub_141D6FB00(char *state, const GfxShadowTileList *tiles, unsigned int perElement);
void RB_SunShadowCacheUpdate(char *state, char *data, void *unused, const char *viewInfo, int part);

extern const ComputeShaderSetEntry *unk_1486F0B28;  // compute shaders: clears tiles, copies them
extern const ComputeShaderSetEntry *unk_1486F0B38;
extern const char *unk_1486F0B88;                   // the material that draws the kept tiles
