// gfx_d3d/r_capture.h (reconstructed): pictures going in and out of the renderer outside its own drawing: the video capture's
// frames, screenshots, thumbnails, and textures made from files. File name descriptive.
#pragma once

#include "gfx_d3d/r_code_image.h"

// The video capture. 1426848D0 gets it ready, the frame's end copies each frame into the texture and sets the event
// (gfx_d3d/rb_backend_bodies.h), 142685220 reads it.
bool sub_1426848D0(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48);
void sub_142685220(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	void *unused, char filtered);

bool sub_141DE80C0(int unusedX, int unusedY, int width, int height, int unusedSize, unsigned char *out);

// A thumbnail on its way from a JPEG file in memory to an image. Field names descriptive.
struct GfxThumbnail
{
	int unknown00;
	int state;                  // +0x04 (GfxThumbnailState)
	GfxCodeImage *image;        // +0x08
	int size;                   // +0x10 of the file
	char unknown14[0xC];
	int width;                  // +0x20
	int height;
	char unknown28[8];
	const char *data;           // +0x30
	int slot;                   // +0x38 in unk_1490FFD90, -1 for none yet
};
static_assert(offsetof(GfxThumbnail, image) == 8 && offsetof(GfxThumbnail, width) == 0x20 && offsetof(GfxThumbnail, data) == 0x30 &&
              offsetof(GfxThumbnail, slot) == 0x38, "GfxThumbnail layout");
enum GfxThumbnailState
{
	THUMBNAIL_DONE = 4,
	THUMBNAIL_FAILED = 5,
};
void sub_1423771C0(void *unused, GfxThumbnail *thumbnail);

void *Gfx_LoadTextureFromPng(const char *path);  // 1421F0A70

// A model file from outside the fastfiles ("BO3-UGC "): two textures and an unindexed mesh, put into a model that is loaded.
struct UgcModelVertex
{
	float position[3];
	float binormalSign;
	unsigned int packed[4];
};
struct UgcModelFile
{
	unsigned long long magic;
	unsigned int version;
	float bounds[6];
	unsigned int vertexCount;   // +0x24
	UgcModelVertex vertices[1]; // +0x28, and after them, twice, a width, a height and the pixels
};
static_assert(offsetof(UgcModelFile, vertexCount) == 0x24 && offsetof(UgcModelFile, vertices) == 0x28 && sizeof(UgcModelVertex) == 0x20,
              "UgcModelFile layout");
void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size);
