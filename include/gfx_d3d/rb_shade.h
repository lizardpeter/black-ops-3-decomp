#pragma once
// Drawing what the back end has gathered in `tess`. Source path from the PS4 builds (gfx_d3d/rb_shade.cpp).

#include "gfx_d3d/r_meshdata.h"

// What to draw from the buffers in force. The PS4 builds name the type and its fields; the first field's name is
// from the engine's earlier games.
struct GfxDrawPrimArgs
{
	int vertexCount;    // +0x00 (not used by the draw)
	int triCount;       // +0x04
	int baseIndex;      // +0x08
	int instanceCount;  // +0x0C 0: not instanced
	int baseInstance;   // +0x10
	int primType;       // +0x14 0: four indices a primitive, otherwise three
};

enum
{
	TESS_VERTEX_SIZE = 32,
	TESS_INDICES = 0x1FFFC0,       // offset of tess.indices (16-bit)
	TESS_INDEX_COUNT = 0x22FFC8,   // offset of tess.indexCount
	TESS_VERTEX_COUNT = 0x22FFCC,  // offset of tess.vertexCount
	TESS_PRIM_TYPE = 0x22FFDC,     // offset of what goes to GfxDrawPrimArgs::primType
};

struct GfxIndexBufferState
{
	int used;
	int total;     // indices
	void *buffer;  // +0x08
};
extern GfxIndexBufferState unk_14A32C1E0;               // the dynamic index buffer

extern char tess[];                                     // 1482808E0: its vertices come first
extern GfxVertexBufferState gfxBuf_dynamicVertexBuffer; // 14A32C1F8

void R_DrawTessTechnique(char *state, const GfxDrawPrimArgs *args);
void RB_EndTessSurface(char *state);                    // 141D6BAA0
