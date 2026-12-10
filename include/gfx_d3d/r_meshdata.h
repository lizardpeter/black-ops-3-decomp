#pragma once
// Meshes built at run time: the quad meshes of the 2D passes. Source path from the PS4 builds
// (gfx_d3d/r_meshdata.cpp).

// A mesh's vertices: how much of its buffer is in use, the device buffer, and the vertices in memory. Type name
// and layout as in the PS4 builds (used, total; the pointer names describe their use here). On PC `verts` is the
// mapped buffer itself while the mesh is being written (141DC63A0 / 141DC64A0), null otherwise.
struct GfxVertexBufferState
{
	volatile int used;  // +0x00 bytes in use
	int total;          // +0x04 bytes the buffer holds
	void *buffer;       // +0x08 ID3D11Buffer
	char *verts;        // +0x10
};

// A run-time mesh: index and vertex data with the device buffers they are uploaded to. The PS4 builds name the
// type and its indexCount, indices, ib, vb and vertSize fields.
struct GfxMeshData
{
	unsigned int indexCount;       // +0x00 indices in use
	unsigned int totalIndexCount;  // +0x04 indices the buffer holds
	void *ib;                      // +0x08 the index buffer (ID3D11Buffer, 16-bit indices)
	unsigned short *indices;       // +0x10 the indices in memory
	GfxVertexBufferState vb;       // +0x18
	unsigned int vertSize;         // +0x30 bytes per vertex
};

// The vertex of a quad mesh (32 bytes).
struct GfxQuadVertex
{
	float xyzw[4];
	unsigned int color;
	float texCoord[2];
	unsigned int normal;  // packed
};

// Where a material's unlit technique and its state are (offsets into Material, its technique set, a technique and a
// technique's state map).
enum
{
	MATERIAL_TECHNIQUE_SET = 0x278,
	TECHNIQUE_SET_TECHNIQUES = 0x10,  // pointers, by technique type
	TECHNIQUE_UNLIT = 5,
	TECHNIQUE_DRAW_METHODS = 0x08,    // shader pipelines of 0x58 bytes, by the state's draw method type
	TECHNIQUE_DRAW_METHOD_SIZE = 0x58,
	TECHNIQUE_STATE_MAP = 0x2C8,
	STATE_MAP_STENCIL_REF = 0x30,     // a byte
	STATE_MAP_BLEND_STATE = 0x38,
	STATE_MAP_DEPTH_STENCIL_STATE = 0x40,
	STATE_MAP_RASTERIZER_STATE = 0x58,
};

void sub_141DC63A0(GfxMeshData *mesh);
void sub_141DC64A0(GfxMeshData *mesh);
void sub_141DC6570(GfxMeshData *mesh, unsigned char noOverwrite);
void sub_141DC65F0(GfxMeshData *mesh, unsigned char noOverwrite);
void R_SetQuadMesh(GfxMeshData *quadMesh, float x, float y, float w, float h, float s0, float t0, float s1, float t1);
void R_InitBatchedQuadMesh(GfxMeshData *mesh);
unsigned int R_BeginUpdateBatchedQuadMesh(GfxMeshData *mesh, int quadCount);
void R_UpdateBatchedQuadMesh(GfxMeshData *mesh, int quad, float x, float y, float w, float h, float s0, float t0,
	float s1, float t1);
void R_DrawQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh);
void R_DrawBatchedQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh, int quadCount,
	int firstQuad);
