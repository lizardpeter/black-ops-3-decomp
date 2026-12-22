// gfx_d3d/r_startup.h (reconstructed): the renderer's start, and what else that touches. File name descriptive.
#pragma once

#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_resource_desc.h"

struct GfxWindowParms;

bool FontCache_Init();
void R_InitLightingTextures(unsigned int index, unsigned int width, unsigned int height);     // 141DB2630
void R_InitLitFog(unsigned int index, unsigned int width, unsigned int height);               // 141D5A390
void FxComputeRender_Init_Size(unsigned int index, unsigned int width, unsigned int height);  // 14156BDA0
bool sub_141DA7EB0();
bool sub_141DAB5A0(const GfxWindowParms *wndParms);

// FreeType's FT_MemoryRec and what the glyph cache keeps
struct GfxGlyphMemory
{
	void *user;
	void *(*alloc)(GfxGlyphMemory *, long);
	void (*free)(GfxGlyphMemory *, void *);
	void *(*realloc)(GfxGlyphMemory *, long, long, void *);
};
enum
{
	CRITSECT_GLYPH_CACHE = 0x65,
	CRITSECT_GLYPHS_CHANGED = 0x66,
	GLYPH_TEXTURE_SIZE = 0x800,
	GLYPHS_CHANGED_MAX = 64,           // with one more, the whole texture becomes the only one (141D9C930)
	SYS_THREAD_VIDEO = 0xF,
	CORONA_COUNT = 40,
	INPUT_CODE_IMAGES = 0xD50,         // in the render thread's input: STATE_CODE_IMAGES and the rest, less STATE_INPUT
	INPUT_CODE_TEXTURES = 0x1078,
	INPUT_CODE_IMAGE_TARGETS = 0x13A0,
};
extern GfxImage *unk_1486EFAE8;        // the glyph cache's texture
extern GfxImage unk_150446D60;
extern void *unk_150446E68;            // FT_Library
extern void *unk_150446E70;            // its heap, over the 0x200000 bytes at 150447490
extern void *unk_150446E80;            // ID3D11Texture2D: glyphs are written here first
extern unsigned char unk_150042D60[GLYPH_TEXTURE_SIZE * GLYPH_TEXTURE_SIZE];  // the glyphs as the CPU draws them
extern int unk_150446E7C;              // how many parts of it changed since the last upload, and which
extern D3D11_BOX unk_150446E90[GLYPHS_CHANGED_MAX];
void sub_141D9C510();
extern char unk_150447490[0x200000];
extern GfxGlyphMemory unk_15065F490;
extern void *(*unk_14310FEC0)(void *memory, unsigned int size, int, int, void *, const char *name, int);  // makes a heap
void *sub_141D9C810(GfxGlyphMemory *memory, long size);
void sub_141D9C840(GfxGlyphMemory *memory, void *block);
void *sub_141D9C860(GfxGlyphMemory *memory, long oldSize, long newSize, void *block);
int sub_142924D60(GfxGlyphMemory *memory, void **library);  // FT_New_Library
void sub_142929A50(void *library);                          // FT_Add_Default_Modules
void sub_141D9CA40();                                       // forgets every glyph

// A light's corona: how much of it shows, by the pixels that passed the depth test two frames ago (141D6AC00)
struct GfxCorona
{
	char unknown00[0x20];
	unsigned char asked[2];  // +0x20: the query has been ended
	void *queries[2];        // +0x28 ID3D11Query: occlusion
};
static_assert(sizeof(GfxCorona) == 0x38, "GfxCorona");
extern GfxCorona unk_1484B08C0[CORONA_COUNT];

extern GfxImage unk_14FEB3A30;         // "colorLUT3DLinear", and its read-write view
extern void *unk_14FE33198;
extern void *unk_1548A2C88;            // 0xA0000 bytes
extern char unk_143B10F80[];           // the video decoder's state
extern void *unk_1486EFA90;            // images
extern void *unk_1486EFAA8;
extern bool unk_14F2B48B6;
extern float unk_14A333F7C;
unsigned int sub_141362390(void *);                  // the video decoder's thread
void Sys_CreateThread(void *function, int index);    // 142253520: made suspended, handle in sys_threadHandle
void sub_141DE28B0();
void Material_Init();                                // 141DA7CA0
