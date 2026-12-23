// gfx_d3d/fx_compute_render.h (reconstructed): particles that compute shaders draw. Names from the PS4 builds
// (effectscore/fx_compute_render.cpp) unless marked.
#pragma once


#include <stddef.h>

#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/rb_lighting.h"

struct ComputeShaderSetEntry;
struct dvar_t;

enum { FX_COMPUTE_SPRITE_MAX = 0x800 };

// A view's particles. Layout this build's, field names descriptive
struct FxComputeSpriteFrame
{
	char positions[FX_COMPUTE_SPRITE_MAX][0x20];
	char data[FX_COMPUTE_SPRITE_MAX][0x40];    // +0x10000
	char extra[FX_COMPUTE_SPRITE_MAX][0x30];   // +0x30000
	GfxBuffer positionBuffer;                  // +0x48000 the three, in the order they are drawn in
	GfxBuffer dataBuffer;
	GfxBuffer litBuffer;                       // +0x48050 what the lighting pass makes of them
	GfxBuffer extraBuffer;
	unsigned int order[FX_COMPUTE_SPRITE_MAX]; // +0x480A0 indexes, sorted
	unsigned int count;                        // +0x4A0A0
};
static_assert(sizeof(FxComputeSpriteFrame) == 0x4A0A8 && offsetof(FxComputeSpriteFrame, positionBuffer) == 0x48000 &&
              offsetof(FxComputeSpriteFrame, order) == 0x480A0 && offsetof(FxComputeSpriteFrame, count) == 0x4A0A0, "FxComputeSpriteFrame");

struct FxComputeSpriteLmapFrame
{
	char infos[FX_COMPUTE_SPRITE_MAX][0x30];
	GfxBuffer buffer;                          // +0x18000
	unsigned int count;                        // +0x18028
};
static_assert(sizeof(FxComputeSpriteLmapFrame) == 0x18030 && offsetof(FxComputeSpriteLmapFrame, count) == 0x18028, "FxComputeSpriteLmapFrame");

extern FxComputeSpriteFrame unk_14A025C60[6];
extern FxComputeSpriteLmapFrame unk_149F95B40[6];

extern const dvar_t *fx_compute_sprites_debug_draw;    // 147D479A0
extern const dvar_t *fx_compute_sprites_show_lmap;     // 147D479A8
extern const dvar_t *fx_compute_sprites_shadow;        // 147D479B0

// Compute shaders, by the names they are loaded with
extern const ComputeShaderSetEntry *unk_1486F0B40;     // fx_compute_sprite_cull
extern const ComputeShaderSetEntry *unk_1486F0B48;     // fx_compute_sprite_cull_down
extern const ComputeShaderSetEntry *unk_1486F0B50;     // fx_compute_sprite_cull_clear
extern const ComputeShaderSetEntry *unk_1486F0B60;     // fx_compute_sprite_light
extern const ComputeShaderSetEntry *unk_1486F0B68;     // fx_compute_sprite_light_shadow
extern const ComputeShaderSetEntry *unk_1486F0B70;     // fx_compute_sprite_light_lmap

// Workers' commands, waited for by what is at +0x10
extern char *fx_drawWorkerCmd;                         // 1430FB340
extern char *fx_draw_shadowingWorkerCmd;               // 1430FB370
extern char *fx_compute_render_sortWorkerCmd;          // 1430F8500
unsigned int Dvar_GetUnsignedInt(const dvar_t *dvar);  // 1423A4BC0

void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo);  // 14156C5B0
void FxComputeRender_Dispatch(char *state, const char *viewInfo);         // 14156CD10
