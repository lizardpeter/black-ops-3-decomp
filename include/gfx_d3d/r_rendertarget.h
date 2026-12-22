// gfx_d3d/r_rendertarget.h (reconstructed: only what reconstructed code uses so far)
//
// Render targets: 110 of them, each with up to eight sizes the scene can be rendered at. Names from the PS4 builds;
// the PC layout from how the Store build's functions use it.
#pragma once

#include <stddef.h>

enum GfxRenderTargetPart
{
	RT_DEPTH = 0,
	RT_STENCIL = 1,
	RT_COLOR0 = 2,
	RENDER_TARGET_PART_COUNT = 10,
};

enum
{
	RENDER_TARGET_COUNT = 110,
	RENDER_TARGET_BACK_BUFFER = 3,
	RESOLUTION_COUNT = 8,
	RENDER_TARGET_COLOR_MAX = 8,
	CUBE_FACES = 6,
};

// GfxRenderTarget::flags. Names descriptive.
enum GfxRenderTargetFlags : unsigned int
{
	RENDER_TARGET_NO_GPU_TRANSFER = 0x10,  // several GPUs: not kept in step between them
	RENDER_TARGET_UINT_WRITES = 0x20,      // an R10G10B10A2 target is written as 32-bit integers
	RENDER_TARGET_KEEP = 0x40,             // kept when the window's size changes
};

// A render target's textures and views at one size (PS4: GfxResolutionParts)
struct GfxResolutionParts
{
	unsigned short width;    // 0: not made
	unsigned short height;
	unsigned char cleared;   // +0x04
	void *colorViews[RENDER_TARGET_COLOR_MAX];       // +0x08 ID3D11RenderTargetView; with slices, one per slice
	void **depthViews;                               // +0x48 ID3D11DepthStencilView, one per slice
	unsigned int depthViewCount;                     // +0x50
	void *depthView;                                 // +0x58 where depthViews points when there is only one
	void *textures[RENDER_TARGET_PART_COUNT];        // +0x60 ID3D11ShaderResourceView, by GfxRenderTargetPart
	void *rwTextures[RENDER_TARGET_PART_COUNT];      // +0xB0 ID3D11UnorderedAccessView
	void **sliceTextures[RENDER_TARGET_PART_COUNT];  // +0x100 a view of each slice (or cube); depth's only
};

struct GfxRenderTarget
{
	GfxResolutionParts resolutions[RESOLUTION_COUNT];
	unsigned short numColorRenderTargets;  // +0xA80
	unsigned short baseWidth;
	unsigned short baseHeight;
	unsigned short slices;                 // +0xA86 six per cube
	unsigned char isCube;                           // +0xA88
	unsigned char fromImage;
	unsigned char isSceneSized;                     // +0xA8A
	unsigned char needsInitialClear;
	int colorFormat[RENDER_TARGET_COLOR_MAX];  // +0xA8C
	int depthFormat;                       // +0xAAC
	unsigned int textureShareFlags[RENDER_TARGET_PART_COUNT];
	unsigned int flags;                    // +0xAD8 (GfxRenderTargetFlags)
};
static_assert(sizeof(GfxResolutionParts) == 0x150 && offsetof(GfxResolutionParts, textures) == 0x60 &&
              offsetof(GfxResolutionParts, sliceTextures) == 0x100 && sizeof(GfxRenderTarget) == 0xAE0 &&
              offsetof(GfxRenderTarget, isCube) == 0xA88 && offsetof(GfxRenderTarget, depthFormat) == 0xAAC &&
              offsetof(GfxRenderTarget, flags) == 0xAD8, "GfxRenderTarget layout");

// gfx_d3d/r_rendertarget_pc.cpp
void sub_141DD2020(const GfxRenderTarget *from, unsigned int fromColor, GfxRenderTarget *to, unsigned int toColor,
                   unsigned int resolution);
void sub_141DD20E0(const GfxRenderTarget *from, GfxRenderTarget *to, unsigned int resolution);
void sub_141DD2200(GfxRenderTarget *target, unsigned char part, unsigned int resolution);
void sub_141DD24F0(GfxRenderTarget *target, int color, unsigned int resolution);
void sub_141DD26A0(GfxRenderTarget *target, unsigned int resolution);
void sub_141DD27B0(GfxRenderTarget *target);
void R_ShutDownSingleRenderTargetPart(GfxRenderTarget *target, unsigned int resolution);  // 141DD2C80
void sub_141DD35D0(void *resource, int category);  // memory statistics: one reference more
extern bool unk_143B1F343;  // set: the back buffer gets no depth buffer
