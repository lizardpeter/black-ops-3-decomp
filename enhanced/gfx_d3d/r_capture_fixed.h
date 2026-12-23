// enhanced/gfx_d3d/r_capture_fixed.h: loading thumbnails and model files without the original's mistakes, for Direct3D
// (enhanced/gfx_d3d/r_capture.cpp) and Vulkan (enhanced/gfx_vk/layer_capture.cpp). `Device` as in gfx_d3d/r_capture_bodies.h, and:
//
//   static void FillImage(GfxCodeImage *image, const void *pixels, unsigned int rowPitch);     all of it
//   ModelTexture                                                                               may return null
#pragma once

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_capture_bodies.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_rendercmds.h"

void sub_142377100(unsigned int slot);     // gives a thumbnail's slot up; its image goes when no frame uses it any more

namespace capture
{
enum
{
	UGC_MODEL_VERTICES_MAX = 0xFFFF,       // a surface's count, and its indices, have 16 bits
};

// ---- thumbnails ---------------------------------------------------------------------------------------------------
// The decoder writes rows as wide as the file says, so they go to memory made for that. A slot that is used again for a picture of
// another size gets another image: the original writes the new picture into the old one's memory (B0137).
template <typename Device>
inline void LoadThumbnailFixed(GfxThumbnail *thumbnail)  // 1423771C0
{
	SetDecoderMemory();
	int format;
	void *jpeg = sub_141DAE450(thumbnail->data, thumbnail->size, &thumbnail->width, &thumbnail->height, &format);
	if (!jpeg)
	{
		thumbnail->state = THUMBNAIL_FAILED;
		return;
	}
	const unsigned int width = (unsigned int)thumbnail->width, height = (unsigned int)thumbnail->height;
	if (!IsTextureSize(width, height))
	{
		sub_141DAE8F0(jpeg);
		thumbnail->state = THUMBNAIL_FAILED;
		return;
	}
	if (thumbnail->slot >= 0 && thumbnail->slot < THUMBNAIL_SLOTS && unk_1490FFD90[thumbnail->slot])
	{
		const GfxImage *image = &unk_1490FFD90[thumbnail->slot]->image;
		if (image->width != width || image->height != height)
		{
			sub_142377100((unsigned int)thumbnail->slot);
			thumbnail->slot = -1;
			thumbnail->image = nullptr;
		}
	}
	if ((thumbnail->slot < 0 && !FindSlot(thumbnail)) || thumbnail->slot >= THUMBNAIL_SLOTS || !unk_1490FFD90[thumbnail->slot])
	{
		sub_141DAE8F0(jpeg);
		return;
	}
	GfxCodeImage *image = unk_1490FFD90[thumbnail->slot];
	thumbnail->image = image;
	const unsigned int rowPitch = width * 4;
	void *pixels = malloc((size_t)rowPitch * height);
	if (!pixels)
	{
		sub_141DAE8F0(jpeg);
		thumbnail->state = THUMBNAIL_FAILED;
		return;
	}
	memset(pixels, 0, (size_t)rowPitch * height);  // a file can end early
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, (CriticalSection)CRITSECT_THUMBNAILS, SCOPED_CRITSECT_NORMAL);
	const bool decoded = sub_141DAE720(jpeg, (unsigned char *)pixels, (int)rowPitch, height);
	Device::FillImage(image, pixels, rowPitch);
	ScopedCriticalSection_Destruct(&lock);
	free(pixels);
	thumbnail->state = decoded ? THUMBNAIL_DONE : THUMBNAIL_FAILED;
}

// ---- model files -------------------------------------------------------------------------------------------------
inline bool IsFinite(float value)
{
	unsigned int bits;
	memcpy(&bits, &value, sizeof(bits));
	return (bits & 0x7F800000) != 0x7F800000;
}

// Whether a file is a model, holds all that it says it does, and says nothing that what draws it can't take. The original looks at the
// magic number and the version only (B0136). `at` can't overflow: a count has 16 bits here, and a texture at most 2^30 bytes.
inline bool IsWholeUgcModel(const UgcModelFile *file, unsigned long long size)
{
	unsigned long long at = offsetof(UgcModelFile, vertices);
	if (!file || size < at || file->magic != UGC_MODEL_MAGIC || file->version != UGC_MODEL_VERSION)
		return false;
	for (float bound : file->bounds)
		if (!IsFinite(bound))
			return false;
	if (!file->vertexCount || file->vertexCount > UGC_MODEL_VERTICES_MAX)
		return false;
	at += file->vertexCount * (unsigned long long)sizeof(UgcModelVertex);
	for (int i = 0; i < UGC_MODEL_TEXTURES; i++)
	{
		unsigned int extent[2];
		if (size < at + sizeof(extent))
			return false;
		memcpy(extent, (const char *)file + at, sizeof(extent));
		if (!IsTextureSize(extent[0], extent[1]))
			return false;
		at += sizeof(extent) + (unsigned long long)extent[0] * extent[1] * 4;
		if (size < at)
			return false;
	}
	return true;
}

inline void ReleaseCounted(void *resource, int category)
{
	if (!resource)
		return;
	sub_141DD3730(resource, category);
	ComCall<unsigned long>(resource, UNK_Release);
}

// The model's images: the two the file's textures go to. Null when the model isn't one to load a file into.
inline GfxImage *ModelImages(char *model)
{
	const char *materials = *(const char *const *)(model + MODEL_MATERIALS);
	const char *const *first = materials ? *(const char *const *const *)(materials + 8) : nullptr;
	const char *material = first ? *first : nullptr;
	GfxImage *const *images = material ? *(GfxImage *const *const *)(material + MATERIAL_IMAGES) : nullptr;
	return images ? *images : nullptr;
}

// Everything is made before the model is touched, and what it had is released, as when it is unloaded: the original leaks that (B0142).
template <typename Device>
inline void LoadUgcModelFixed(char *model, const UgcModelFile *file, unsigned long long size)  // 14241BB40
{
	enum { BUFFERS = 4, BLENDS = 2 };
	static const unsigned int offsets[BUFFERS] = {MESH_POSITIONS, MESH_PACKED, MESH_BLENDS, MESH_INDICES};
	static void *sharedBlendsReplacedBy;   // the mesh doesn't say that this one is its own
	if (!model || !IsWholeUgcModel(file, size))
		return;
	const char *lod = *(const char *const *)(model + MODEL_LOD);
	GfxImage *images = ModelImages(model);
	if (!images || !lod || !*(const char *const *)(lod + LOD_SURFACE) || !*(const char *const *)(lod + LOD_BUFFERS))
		return;

	const unsigned char *at = (const unsigned char *)(file->vertices + file->vertexCount);
	void *views[UGC_MODEL_TEXTURES];
	bool made = true;
	for (void *&view : views)
	{
		unsigned int extent[2];
		memcpy(extent, at, sizeof(extent));
		at += sizeof(extent);
		view = Device::ModelTexture(at, extent[0], extent[1]);
		made &= view != nullptr;
		at += extent[0] * extent[1] * 4;
	}
	void *buffers[BUFFERS] = {};
	if (made)
		MakeModelBuffers(file, &buffers[0], &buffers[1], &buffers[2], &buffers[3]);
	for (void *buffer : buffers)
		made &= buffer != nullptr;
	if (!made)
	{
		for (void *view : views)
			ReleaseCounted(view, MEMORY_TEXTURES);
		for (void *buffer : buffers)
			ReleaseCounted(buffer, MEMORY_INDEX_BUFFERS);
		return;
	}

	R_SyncRenderThread();                  // it may be drawing the model
	SetModelCounts(model, file);
	char *mesh = ModelMesh(model);
	const bool sharedBlends = *(const unsigned int *)mesh & MESH_BLENDS_SHARED;
	for (int i = 0; i < BUFFERS; i++)
	{
		void **buffer = (void **)(mesh + offsets[i]);
		if (i != BLENDS || !sharedBlends || *buffer == sharedBlendsReplacedBy)
			ReleaseCounted(*buffer, MEMORY_INDEX_BUFFERS);
		*buffer = buffers[i];
	}
	if (sharedBlends)
		sharedBlendsReplacedBy = buffers[BLENDS];
	for (int i = 0; i < UGC_MODEL_TEXTURES; i++)
	{
		char *old = (char *)images[i].texture;  // or an address that only stands for a texture, as in 141DA60E0
		if (old < unk_144F55D60 || old >= unk_144F55D60 + sizeof(unk_144F55D60))
			ReleaseCounted(old, MEMORY_TEXTURES);
		images[i].texture = views[UGC_MODEL_TEXTURES - 1 - i];
	}
}
}
