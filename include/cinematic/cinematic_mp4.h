// cinematic/cinematic_mp4.h (reconstructed: only what reconstructed code uses so far)
//
// Films played from MP4 files. Windows decodes them (Media Foundation); a decoded frame is copied to two textures, the
// brightness and, at half the size, the two colour differences.
#pragma once

#include "gfx_d3d/r_image.h"

// One of a frame's textures, or the staging texture its pixels go through. Name descriptive.
struct Mp4Image
{
	GfxImage image;
	void *resource;           // +0x108
	void *texture;            // +0x110 ID3D11Texture2D
};
static_assert(offsetof(Mp4Image, texture) == 0x110 && sizeof(Mp4Image) == 0x118, "Mp4Image");

void sub_141363B90(Mp4Image *image, unsigned int width, unsigned int height, int format, int usage);
void sub_141364C90(const Mp4Image *staging, Mp4Image *image, const char *pixels, size_t rowBytes, unsigned long long rows);
