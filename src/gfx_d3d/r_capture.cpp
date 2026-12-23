// Pictures going in and out of the renderer outside its own drawing: the video capture's frames, screenshots, thumbnails, and
// textures made from files. Of the original files only r_screenshot.cpp's name is known, from the PS4 builds, which have none of
// these functions; this file's name is descriptive.

#include "gfx_d3d/r_capture.h"

#include "gfx_d3d/r_capture_d3d.h"

// 1426848D0  file unknown
// Gets the video capture ready for frames of a size: the texture the finished frames are copied to, the event that says one is
// there, and room for one in the encoder's format.
bool sub_1426848D0(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48)
{
	return capture::Begin<Direct3DCapture>(width, height, unknown08, unknown0C, unknown34, unknown38, unknown48);
}

// 142685220  file unknown
// Waits for a finished frame and copies part of it, scaled, to `out` (capture::Read).
void sub_142685220(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	void *, char filtered)
{
	capture::Read<Direct3DCapture>(out, width, height, x, y, regionWidth, regionHeight, tileX, tileY, filtered);
}

// 1421F0A70  file unknown
// A picture file's shader view, through Windows' own decoders; null when it can't be read. Name from the BOIII client's symbols.
void *Gfx_LoadTextureFromPng(const char *path)
{
	return capture::TextureFromPicture<Direct3DCapture>(path);
}

// 1423771C0  file unknown
// Decodes a thumbnail's JPEG file into an image of the pool, "ui_screenshot" and a number.
void sub_1423771C0(void *, GfxThumbnail *thumbnail)
{
	capture::LoadThumbnail<Direct3DCapture>(thumbnail);
}

// 141DE80C0  file unknown
// What the window shows, as a TGA or JPEG file wants it: blue, green, red, from the top. False when Direct3D fails.
bool sub_141DE80C0(int, int, int width, int height, int, unsigned char *out)
{
	return capture::Screenshot<Direct3DCapture>(width, height, out);
}

// 14241BB40  file unknown
// Puts a model file from outside the fastfiles into a model that is loaded: the mesh in place of its first surface's, the two
// textures in place of its first material's.
void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size)
{
	capture::LoadUgcModel<Direct3DCapture>(model, file, size);
}
