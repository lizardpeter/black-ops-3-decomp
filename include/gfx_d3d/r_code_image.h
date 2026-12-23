// gfx_d3d/r_code_image.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "gfx_d3d/r_image.h"

enum
{
	CODE_IMAGE_COUNT = 0x200,
	CRITSECT_CODE_IMAGES = 0x8D,
	CODE_IMAGE_NAME_SIZE = 0x40,
	CODE_IMAGE_AUTO_RELEASE = 1,  // GfxCodeImage::flags: released when it goes unused
	CODE_IMAGE_NO_GPU_TRANSFER = 2,
};

// An image the code makes while the game runs, from a pool. The first field is the PS4 builds' GfxImage; the others'
// names are descriptive.
struct GfxCodeImage
{
	GfxImage image;
	char name[CODE_IMAGE_NAME_SIZE];                  // +0x108
	unsigned char used;                        // +0x148
	unsigned long long lastUsed;      // +0x150 the frame it was last used in
	unsigned long long releaseFrame;  // +0x158 the frame its texture goes; 0: not waiting to be released
	unsigned long long unknown160;
	void *targetView;                 // +0x168 ID3D11RenderTargetView, or null
	unsigned int flags;               // +0x170
};
static_assert(offsetof(GfxCodeImage, used) == 0x148 && offsetof(GfxCodeImage, releaseFrame) == 0x158 &&
              offsetof(GfxCodeImage, targetView) == 0x168 && sizeof(GfxCodeImage) == 0x178, "GfxCodeImage layout");

extern unsigned long long unk_14A332A70;  // the renderer's frame count
void R_CodeImage_Update();                // 141D7FCD0
GfxCodeImage *R_CodeImage_Create(unsigned int width, unsigned int height, int format, unsigned int flags, const char *name);  // 141D7F6A0
