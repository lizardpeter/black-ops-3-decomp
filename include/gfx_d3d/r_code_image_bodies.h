// gfx_d3d/r_code_image_bodies.h (reconstructed): the body of R_CodeImage_Create, with the calls to the device in a class,
// `Device`: Direct3D's in src/gfx_d3d/r_code_image.cpp, Vulkan's in enhanced/gfx_vk/layer_image.cpp. File name descriptive.
//
//   static void MakeTargetView(GfxCodeImage *codeImage, int format, bool wanted);      of the image's texture, into targetView
#pragma once

#include <string.h>

#include "gfx_d3d/r_code_image.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_state.h"
#include "universal/sys_critsect.h"
#include "vcruntime_statics.h"

extern bool unk_14FD0447B;             // the pool has been cleared

// The engine's counters, by name, of which this keeps the most there has been
struct PerfCounter
{
	unsigned long long value;
	unsigned long long unknown08[2];
};
extern PerfCounter unk_1599B2668[];
extern int unk_1599AE1D8;              // how many there are
int sub_142380730(const char *name);   // a counter's index
extern int unk_15A3ADDCC;              // R_CodeImage_Create's two local statics and their guards
extern int unk_15A3ADDC8;
extern int unk_15A3ADDD0;
extern int unk_15A3ADDD4;
int sub_141D7FEE0();                   // how many images the pool holds textures for
int sub_141D7FDE0();                   // how many bytes they take

namespace codeimage
{
inline bool IsBlockCompressed(int format)
{
	switch (format)
	{
	case DXGI_FORMAT_BC1_UNORM:
	case DXGI_FORMAT_BC1_UNORM_SRGB:
	case DXGI_FORMAT_BC2_UNORM:
	case DXGI_FORMAT_BC2_UNORM_SRGB:
	case DXGI_FORMAT_BC3_UNORM:
	case DXGI_FORMAT_BC3_UNORM_SRGB:
	case DXGI_FORMAT_BC4_UNORM:
	case DXGI_FORMAT_BC5_UNORM:
	case DXGI_FORMAT_BC6H_UF16:
	case DXGI_FORMAT_BC6H_SF16:
	case DXGI_FORMAT_BC7_UNORM:
	case DXGI_FORMAT_BC7_UNORM_SRGB:
		return true;
	default:
		return false;
	}
}

inline void SetName(GfxCodeImage *codeImage, const char *name)
{
	int i = 0;
	for (; i < CODE_IMAGE_NAME_SIZE - 1 && name[i]; i++)
		codeImage->name[i] = name[i];
	codeImage->name[i] = '\0';
}

inline void KeepMost(int counter, unsigned int value)
{
	if (counter >= 0 && counter < unk_1599AE1D8 && unk_1599B2668[counter].value < value)
		unk_1599B2668[counter].value = value;
}

// An image of this description that was given up but still has its texture, taken back; or null, with one that is free
// taken in `*unused`, if there is one.
inline GfxCodeImage *TakeFromPool(unsigned int width, unsigned int height, int format, unsigned int flags, const char *name,
	GfxCodeImage **unused)
{
	GfxCodeImage *images = (GfxCodeImage *)unk_150013CC0;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_CODE_IMAGES, SCOPED_CRITSECT_NORMAL);
	GfxCodeImage *found = nullptr;
	*unused = nullptr;
	for (int i = 0; i < CODE_IMAGE_COUNT && !found; i++)
	{
		GfxCodeImage *codeImage = &images[i];
		if (codeImage->releaseFrame && width == codeImage->image.width && height == codeImage->image.height &&
			format == codeImage->image.format && flags == codeImage->flags)
			found = codeImage;
	}
	if (found)
	{
		SetName(found, name);
		found->lastUsed = unk_14A332A70;
		found->releaseFrame = 0;
		found->used = 1;
	}
	for (int i = 0; i < CODE_IMAGE_COUNT && !found && !*unused; i++)
		if (!images[i].used && !images[i].releaseFrame)
			*unused = &images[i];
	if (*unused)
		(*unused)->used = 1;
	ScopedCriticalSection_Destruct(&lock);
	return found;
}

template <typename Device>
inline GfxCodeImage *Create(unsigned int width, unsigned int height, int format, unsigned int flags, const char *name)
{
	if (!unk_14FD0447B)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_CODE_IMAGES, SCOPED_CRITSECT_NORMAL);
		if (!*(volatile bool *)&unk_14FD0447B)
		{
			memset(unk_150013CC0, 0, CODE_IMAGE_COUNT * sizeof(GfxCodeImage));
			unk_14FD0447B = true;
		}
		ScopedCriticalSection_Destruct(&lock);
	}
	GfxCodeImage *codeImage;
	if (GfxCodeImage *found = TakeFromPool(width, height, format, flags, name, &codeImage))
		return found;
	if (!codeImage)
		return nullptr;
	GfxImage *image = &codeImage->image;
	image->name = codeImage->name;
	SetName(codeImage, name);
	image->width = (unsigned short)width;
	image->height = (unsigned short)height;
	image->depth = 1;
	image->alignment = 16;
	image->format = format;
	image->mapType = MAPTYPE_2D;
	const bool isTarget = !IsBlockCompressed(format);
	Image_Create2DTextureArray(image, (unsigned short)width, (unsigned short)height, 1, 1, 0x10003
		| (isTarget ? IMAGE_RENDER_TARGET : 0) | (flags & CODE_IMAGE_NO_GPU_TRANSFER ? IMAGE_NO_GPU_TRANSFER : 0), format, nullptr);
	Device::MakeTargetView(codeImage, format, isTarget);
	codeImage->lastUsed = unk_14A332A70;
	codeImage->flags = flags;

	// static const int countCounter = sub_142380730("code_image_count"), sizeCounter = sub_142380730("code_image_size");
	if (unk_15A3ADDCC > _Init_thread_epoch)
	{
		_Init_thread_header(&unk_15A3ADDCC);
		if (unk_15A3ADDCC == -1)
		{
			unk_15A3ADDC8 = sub_142380730("code_image_count");
			_Init_thread_footer(&unk_15A3ADDCC);
		}
	}
	const unsigned int count = (unsigned int)sub_141D7FEE0();
	KeepMost(unk_15A3ADDC8, count);
	if (unk_15A3ADDD0 > _Init_thread_epoch)
	{
		_Init_thread_header(&unk_15A3ADDD0);
		if (unk_15A3ADDD0 == -1)
		{
			unk_15A3ADDD4 = sub_142380730("code_image_size");
			_Init_thread_footer(&unk_15A3ADDD0);
		}
	}
	const unsigned int size = (unsigned int)sub_141D7FDE0();
	KeepMost(unk_15A3ADDD4, size);
	return codeImage;
}
}
