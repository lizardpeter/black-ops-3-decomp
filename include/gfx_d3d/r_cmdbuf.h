// gfx_d3d/r_cmdbuf.h (reconstructed): the render states' set-up and the workers' command lists. File name descriptive.
#pragma once

struct dvar_t;

// Offsets in the render state beside r_state.h's
enum
{
	STATE_SIZE = 0x8110,
	STATE_INPUT = 0x400,                 // what a view brings: code constants, images, buffers (its first 0x1960 bytes)
	STATE_INPUT_SIZE = 0x1960,
	STATE_CONSTANT_MEMORY = 0x4120,      // the constant buffers' copies, one after another
	STATE_UNKNOWN_566C = 0x566C,         // set to 2; use not known
	STATE_CONSTANT_CACHE_MEMORY = 0x5678,
	STATE_IS_WORKER = 0x80F8,            // a byte
	INPUT_FRONTEND = 0x1958,             // in a view's input: the frontend data
	FRONTEND_VIEW = 0xF6570,             // in the frontend data: a view, or null
	VIEW_DRAW_METHOD_TYPE = 0x2D4,       // in a view: a byte
};

// What the workers are handed: where the recorded command list is left (more fields follow, not needed yet)
struct GfxWorkerJob
{
	void *unknown00;
	void **commandList;  // +0x08
};

void sub_141DF0CF0(char *state, char *frontEnd, const void *input);
char *sub_141DF13F0(char *state, char *viewInfo, void *const *context);
void sub_141D4AA40(void *unused, const GfxWorkerJob *job, char *state);
void sub_141D457F0(char *state, unsigned short from, unsigned char fromPart, unsigned short to, unsigned char toPart);

extern char unk_1484B11A0[];                 // the render thread's own input
extern const dvar_t *unk_1486BEF30;
extern const dvar_t *unk_1486BF030;
extern const float unk_142ED16A0[][4];       // plain values for a material's maps, by r_colorMap, ...
extern const float unk_142ED1580[][4];       // r_alphaMap
extern const float unk_142ED15C0[][4];       // r_specularMap
extern const float unk_142ED15F0[][4];       // r_glossMap
extern const float unk_142ED1660[][4];       // r_occlusionMap
