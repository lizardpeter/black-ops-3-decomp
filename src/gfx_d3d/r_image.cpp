// Textures: making them, the queue that releases them later, and making an image from the pixels a fastfile holds.
// Source path and names from the PS4 builds (gfx_d3d/r_image.cpp).

#include "gfx_d3d/r_image.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_image_bodies.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "qcommon/qcommon.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"

enum
{
	IMAGE_MAX_SUBRESOURCES = 0x4000,
};

extern unsigned int unk_1486BEE9C;     // counts frames
extern const dvar_t *unk_1486BF130;    // how many frames a view waits
extern const dvar_t *unk_1486BF0F8;    // the most views released in one frame, -1 for no limit

// 141DA8B40  gfx_d3d/r_image.cpp
// Makes a 2D texture: through the AMD driver's extension device when there is one (with amdTransfer, forced to 0 for
// dynamic and staging textures), otherwise through the device, after which a texture the GPU writes is given the
// NVIDIA multi-GPU hint (synchronised when amdTransfer is 0). As R_CreateBufferEx, a failure is an error naming the
// HRESULT. The name is the one its error message gives.
void R_CreateTexture2DEx(const D3D11_TEXTURE2D_DESC *desc, const D3D11_SUBRESOURCE_DATA *init, void **texture,
                         int amdTransfer)
{
	if (dx_vendor == 2 && unk_1486F0E78)
	{
		if (desc->Usage == D3D11_USAGE_DYNAMIC || desc->Usage == D3D11_USAGE_STAGING)
			amdTransfer = 0;
		const int hr = ComCall<int>(unk_1486F0E78, AMD_CreateTexture2D, desc, init, texture, amdTransfer);
		if (hr)
			Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture2DEx", sub_141DA7680(hr));
		return;
	}
	const int hr = ComCall<int>(dx_device, DEV_CreateTexture2D, desc, init, texture);
	if (hr)
		Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture2DEx", sub_141DA7680(hr));
	if (desc->BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_UNORDERED_ACCESS))
		sub_141D6E5F0(*texture, amdTransfer == 0);
}

// The same for a 3D texture. The original has it inline in Image_Create3DTexture; its error message names it.
static void R_CreateTexture3DEx(const D3D11_TEXTURE3D_DESC *desc, const D3D11_SUBRESOURCE_DATA *init, void **texture,
                                int amdTransfer)
{
	if (dx_vendor == 2 && unk_1486F0E78)
	{
		if (desc->Usage == D3D11_USAGE_DYNAMIC || desc->Usage == D3D11_USAGE_STAGING)
			amdTransfer = 0;
		const int hr = ComCall<int>(unk_1486F0E78, AMD_CreateTexture3D, desc, init, texture, amdTransfer);
		if (hr)
			Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture3DEx", sub_141DA7680(hr));
		return;
	}
	const int hr = ComCall<int>(dx_device, DEV_CreateTexture3D, desc, init, texture);
	if (hr)
		Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture3DEx", sub_141DA7680(hr));
	if (desc->BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_UNORDERED_ACCESS))
		sub_141D6E5F0(*texture, amdTransfer == 0);
}

// 141DA5070  gfx_d3d/r_image.cpp
// Releases an image's textures. PS4: Image_Release.
void Image_Release(GfxImage *image)
{
	if (image->texture)
	{
		sub_141DD3730(image->texture, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->texture, UNK_Release);
		image->texture = nullptr;
	}
	if (image->fallbackTexture)
	{
		sub_141DD3730(image->fallbackTexture, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->fallbackTexture, UNK_Release);
		image->fallbackTexture = nullptr;
	}
	image->mapType = MAPTYPE_NONE;
}

// 141DA50E0  gfx_d3d/r_image.cpp
// Makes an image's fallback texture, one mip level, from its fallback pixels. False when it has none.
bool sub_141DA50E0(GfxImage *image)
{
	if (!image->fallbackPixels)
		return false;
	unsigned int width = (unsigned int)image->width >> (image->fallbackLevel & 31);
	unsigned int height = (unsigned int)image->height >> (image->fallbackLevel & 31);
	if (width <= 1)
		width = 1;
	if (height <= 1)
		height = 1;
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = (unsigned int)image->format;
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	D3D11_SUBRESOURCE_DATA init;
	init.pSysMem = image->fallbackPixels;
	init.SysMemPitch = (unsigned int)sub_141DA6B30(image->format, width, 1, 1);
	init.SysMemSlicePitch = (unsigned int)sub_141DA6B30(image->format, width, height, 1);
	void *texture;
	R_CreateTexture2DEx(&desc, &init, &texture, 1);
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = desc.Format;
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = 1;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &image->fallbackTexture);
	sub_141DD3220(image->fallbackTexture, &desc, MEMORY_TEXTURES);
	ComCall<unsigned long>(texture, UNK_Release);
	return true;
}

// 141DA5310  gfx_d3d/r_image.cpp
// Queues a view to be released some frames later, when the GPU no longer uses it. When the queue is full its oldest
// entry is released now to make room, however recent it is.
void sub_141DA5310(void *resource, unsigned char tracked)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_DELAYED_RELEASE, SCOPED_CRITSECT_NORMAL);
	if (unk_1431422C0 == unk_1431422C8)
	{
		if (unk_1431422C0->tracked)
			sub_141DD3730(unk_1431422C0->resource, MEMORY_TEXTURES);
		ComCall<unsigned long>(unk_1431422C0->resource, UNK_Release);
		unk_1431422C0 = NextDelayedRelease(unk_1431422C0);
	}
	DelayedRelease entry = {};
	entry.frame = unk_1486BEE9C;
	entry.tracked = tracked;
	entry.resource = resource;
	if (!unk_1431422C0)
		unk_1431422C0 = unk_1431422C8;
	*unk_1431422C8 = entry;
	unk_1431422C8 = NextDelayedRelease(unk_1431422C8);
	ScopedCriticalSection_Destruct(&lock);
}

// 141DA5490  gfx_d3d/r_image.cpp
// Once a frame: releases the views that have waited long enough, oldest first, up to the frame's limit.
void sub_141DA5490()
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_DELAYED_RELEASE, SCOPED_CRITSECT_NORMAL);
	unk_1486BEE9C++;
	const int frames = Dvar_GetInt(unk_1486BF130);
	int limit = Dvar_GetInt(unk_1486BF0F8);
	if (limit == -1)
		limit = DELAYED_RELEASE_COUNT;
	while (unk_1431422C0 && limit > 0)
	{
		DelayedRelease *entry = unk_1431422C0;
		if (entry->frame + (unsigned int)frames >= unk_1486BEE9C)
			break;
		if (entry->tracked)
			sub_141DD3730(entry->resource, MEMORY_TEXTURES);
		if (entry->resource)
			ComCall<unsigned long>(entry->resource, UNK_Release);
		entry->resource = nullptr;
		DelayedRelease *next = NextDelayedRelease(unk_1431422C0);
		unk_1431422C0 = next == unk_1431422C8 ? nullptr : next;
		limit--;
	}
	ScopedCriticalSection_Destruct(&lock);
}

// 141DA5840  gfx_d3d/r_image.cpp
// Makes a 2D texture or an array of them, and returns its shader view (which holds the texture). A depth format's
// texture is typeless and its view reads the depth. For R10G10B10A2_TYPELESS the view has no format of its own, and the
// memory statistics are given the UNORM one.
void *sub_141DA5840(int width, int height, unsigned int arraySize, unsigned int levelCount, unsigned int flags,
                    int format, const D3D11_SUBRESOURCE_DATA *init)
{
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = (unsigned int)width;
	desc.Height = (unsigned int)height;
	desc.MipLevels = levelCount;
	desc.ArraySize = arraySize;
	desc.Format = (unsigned int)sub_141DA55F0(format, flags);
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	if (flags & IMAGE_RENDER_TARGET)
	{
		if (format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || format == DXGI_FORMAT_D32_FLOAT ||
		    format == DXGI_FORMAT_D24_UNORM_S8_UINT)
			desc.BindFlags |= D3D11_BIND_DEPTH_STENCIL;
		else
			desc.BindFlags |= D3D11_BIND_RENDER_TARGET;
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	}
	if (flags & IMAGE_READ_WRITE)
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	if (flags & IMAGE_DYNAMIC)
	{
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	}
	void *texture = nullptr;
	R_CreateTexture2DEx(&desc, init, &texture, !(flags & IMAGE_NO_GPU_TRANSFER));

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)format;
	switch (format)
	{
	case DXGI_FORMAT_D32_FLOAT:
		viewDesc.Format = DXGI_FORMAT_R32_FLOAT;
		break;
	case DXGI_FORMAT_D16_UNORM:
		viewDesc.Format = DXGI_FORMAT_R16_UNORM;
		break;
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
		viewDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		break;
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
		viewDesc.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
		break;
	case DXGI_FORMAT_R8G8B8A8_TYPELESS:
		viewDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		break;
	case DXGI_FORMAT_R10G10B10A2_TYPELESS:
		desc.Format = DXGI_FORMAT_R10G10B10A2_UNORM;
		viewDesc.Format = DXGI_FORMAT_UNKNOWN;
		break;
	}
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = 0xFFFFFFFF;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	if (arraySize == 1)
	{
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	}
	else
	{
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
		viewDesc.Texture.ArraySize = arraySize;
	}
	void *view;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &view);
	sub_141DD3220(view, &desc, MEMORY_TEXTURES);
	ComCall<unsigned long>(texture, UNK_Release);
	return view;
}

// 141DA59F0  gfx_d3d/r_image.cpp
// Makes an image's 2D texture (or array), in place of one it had. The old one's mip levels are copied into the new
// one's, smallest with smallest, as many as both have: this is how a streamed image gains or loses its larger levels.
// Only the first slice's levels are copied. PS4: Image_Create2DTextureArray, by its parameters.
void Image_Create2DTextureArray(GfxImage *image, unsigned int width, unsigned int height, unsigned int arraySize,
                                unsigned int levelCount, unsigned int flags, int format,
                                const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = (unsigned short)width;
		image->height = (unsigned short)height;
		image->depth = (unsigned short)arraySize;
		image->mapType = MAPTYPE_2D;
	}
	D3D11_TEXTURE2D_DESC oldDesc = {};
	void *oldTexture = nullptr;
	if (image->texture)
	{
		ComCall<void>(image->texture, VIEW_GetResource, &oldTexture);
		ComCall<void>(oldTexture, TEXTURE2D_GetDesc, &oldDesc);
		sub_141DD3730(image->texture, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->texture, UNK_Release);
	}
	image->texture = sub_141DA5840((int)width, (int)height, arraySize, levelCount, flags, format, init);
	void *texture;
	ComCall<void>(image->texture, VIEW_GetResource, &texture);
	if (oldTexture)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		const unsigned int copied = oldDesc.MipLevels >= levelCount ? levelCount : oldDesc.MipLevels;
		unsigned int from = oldDesc.MipLevels - copied;
		for (unsigned int to = levelCount - copied; to < levelCount; to++, from++)
			ComCall<void>(dx_context, CTX_CopySubresourceRegion, texture, to, 0u, 0u, 0u, oldTexture, from,
			              (const void *)nullptr);
		ComCall<unsigned long>(oldTexture, UNK_Release);
		ScopedCriticalSection_Destruct(&lock);
	}
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DA5C70  gfx_d3d/r_image.cpp
// Makes an image's 3D texture. A texture the image had is not released. PS4: Image_Create3DTexture.
void Image_Create3DTexture(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth,
                           unsigned int levelCount, unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = (unsigned short)width;
		image->height = (unsigned short)height;
		image->depth = (unsigned short)depth;
		image->mapType = MAPTYPE_3D;
	}
	D3D11_TEXTURE3D_DESC desc;
	desc.Width = width;
	desc.Height = height;
	desc.Depth = depth;
	desc.MipLevels = levelCount;
	desc.Format = (unsigned int)(flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format);
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	if (flags & IMAGE_DYNAMIC)
	{
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	}
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if (flags & IMAGE_READ_WRITE)
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	void *texture;
	R_CreateTexture3DEx(&desc, init, &texture, !(flags & IMAGE_NO_GPU_TRANSFER));
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)format;
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = levelCount;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &image->texture);
	sub_141DD3340(image->texture, &desc);
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DA5E70  gfx_d3d/r_image.cpp
// Makes an image's cube texture. A texture the image had is not released. PS4: Image_CreateCubeTexture.
void Image_CreateCubeTexture(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int flags,
                             int format, const D3D11_SUBRESOURCE_DATA *init)
{
	image->width = (unsigned short)size;
	image->height = (unsigned short)size;
	image->depth = 1;
	image->mapType = MAPTYPE_CUBE;
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = size;
	desc.Height = size;
	desc.MipLevels = levelCount;
	desc.ArraySize = 6;
	desc.Format = (unsigned int)(flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format);
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if (flags & IMAGE_READ_WRITE)
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
	void *texture;
	R_CreateTexture2DEx(&desc, init, &texture, !(flags & IMAGE_NO_GPU_TRANSFER));
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)format;
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = 0xFFFFFFFF;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &image->texture);
	sub_141DD3220(image->texture, &desc, MEMORY_TEXTURES);
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DA5F90  gfx_d3d/r_image.cpp
// Makes an image's array of cube textures. D16 depth is made typeless and read as R16; the other depth formats are
// not converted here. A texture the image had is not released. PS4: Image_CreateCubeTextureArray.
void Image_CreateCubeTextureArray(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int cubeCount,
                                  unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = (unsigned short)size;
		image->height = (unsigned short)size;
		image->depth = (unsigned short)cubeCount;
		image->mapType = MAPTYPE_CUBE_ARRAY;
	}
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = size;
	desc.Height = size;
	desc.MipLevels = levelCount;
	desc.ArraySize = cubeCount * 6;
	if (format == DXGI_FORMAT_D16_UNORM)
		desc.Format = DXGI_FORMAT_R16_TYPELESS;
	else
		desc.Format = (unsigned int)(flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format);
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if (flags & IMAGE_READ_WRITE)
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
	void *texture;
	R_CreateTexture2DEx(&desc, init, &texture, !(flags & IMAGE_NO_GPU_TRANSFER));
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)(format == DXGI_FORMAT_D16_UNORM ? (int)DXGI_FORMAT_R16_UNORM : format);
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
	viewDesc.TextureCubeArray.MostDetailedMip = 0;
	viewDesc.TextureCubeArray.MipLevels = 0xFFFFFFFF;
	viewDesc.TextureCubeArray.First2DArrayFace = 0;
	viewDesc.TextureCubeArray.NumCubes = cubeCount;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &image->texture);
	sub_141DD3220(image->texture, &desc, MEMORY_TEXTURES);
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DA6290  gfx_d3d/r_image.cpp
// Makes an image's texture from its pixels, by its type. The pixels are stored level by level, largest first, and in
// each level face by face, then slice by slice; Direct3D wants them by slice, then face, then level. The table has room
// for 16,384 of them (B0111).
void sub_141DA6290(GfxImage *image)
{
	D3D11_SUBRESOURCE_DATA init[IMAGE_MAX_SUBRESOURCES];
	const int format = image->format;
	const unsigned int sliceCount =
	    image->mapType == MAPTYPE_2D_ARRAY || image->mapType == MAPTYPE_CUBE_ARRAY ? image->depth : 1;
	const unsigned int faceCount = image->mapType == MAPTYPE_CUBE || image->mapType == MAPTYPE_CUBE_ARRAY ? 6 : 1;
	const unsigned int depth = image->mapType == MAPTYPE_3D ? image->depth : 1;
	const unsigned int levelCount = image->levelCount;
	const unsigned char *pixels = image->pixels;
	for (unsigned int level = 0; level < levelCount; level++)
	{
		for (unsigned int face = 0; face < faceCount; face++)
		{
			if (!sliceCount)
				continue;
			unsigned int width = (unsigned int)image->width >> (level & 31);
			unsigned int height = (unsigned int)image->height >> (level & 31);
			unsigned int levelDepth = depth >> (level & 31);
			if (width <= 1)
				width = 1;
			if (height <= 1)
				height = 1;
			if (levelDepth <= 1)
				levelDepth = 1;
			const unsigned int rowPitch = (unsigned int)sub_141DA6B30(format, width, 1, 1);
			const unsigned int slicePitch = (unsigned int)sub_141DA6B30(format, width, height, 1);
			const unsigned int size = (unsigned int)sub_141DA6B30(format, width, height, levelDepth);
			int index = (int)(face * levelCount + level);
			for (unsigned int slice = 0; slice < sliceCount; slice++)
			{
				init[index].pSysMem = pixels;
				init[index].SysMemPitch = rowPitch;
				init[index].SysMemSlicePitch = slicePitch;
				pixels += size;
				index += (int)(levelCount * faceCount);
			}
		}
	}
	switch (image->mapType)
	{
	case MAPTYPE_2D:
		Image_Create2DTextureArray(image, image->width, image->height, 1, levelCount, 0, format, init);
		break;
	case MAPTYPE_2D_ARRAY:
		Image_Create2DTextureArray(image, image->width, image->height, image->depth, levelCount, 0, format, init);
		break;
	case MAPTYPE_3D:
		Image_Create3DTexture(image, image->width, image->height, image->depth, levelCount, 0, format, init);
		break;
	case MAPTYPE_CUBE:
		Image_CreateCubeTexture(image, image->width, levelCount, 0, format, init);
		break;
	case MAPTYPE_CUBE_ARRAY:
		Image_CreateCubeTextureArray(image, image->width, levelCount, image->depth, 0, format, init);
		break;
	}
}

// 141DEBAB0  gfx_d3d/r_image.cpp (file unknown)
// Makes an immutable 2D texture of one mip level from pixels and returns its shader view through `view`; nothing
// without pixels. What the creations return is not looked at.
void sub_141DEBAB0(void **view, const void *pixels, int width, int height, int rowPitch, int format)
{
	if (!pixels)
		return;
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = (unsigned int)width;
	desc.Height = (unsigned int)height;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = (unsigned int)format;
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	D3D11_SUBRESOURCE_DATA init;
	init.pSysMem = pixels;
	init.SysMemPitch = (unsigned int)rowPitch;
	init.SysMemSlicePitch = 0;
	void *texture = nullptr;
	ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, &init, &texture);
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)format;
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = 0xFFFFFFFF;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, view);
	sub_141DD3220(*view, &desc, MEMORY_TEXTURES);
	ComCall<unsigned long>(texture, UNK_Release);
}

static void ShareTexture(void **to, void *texture)
{
	*to = texture;
	ComCall<unsigned long>(texture, UNK_AddRef);
	sub_141DD35D0(*to, MEMORY_TEXTURES);
}

// 141DA60E0  gfx_d3d/r_image.cpp
// Gives an image another's textures, in place of its own. False, and nothing done, when the other has none.
bool sub_141DA60E0(GfxImage *image, const GfxImage *from)
{
	if (!from || !from->texture)
		return false;
	char *old = (char *)image->texture;
	if (old && (old < unk_144F55D60 || old >= unk_144F55D60 + sizeof(unk_144F55D60)))
	{
		sub_141DD3730(old, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->texture, UNK_Release);
	}
	ShareTexture(&image->texture, from->texture);
	if (image->fallbackTexture)
	{
		sub_141DD3730(image->fallbackTexture, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->fallbackTexture, UNK_Release);
		image->fallbackTexture = nullptr;
	}
	if (from->fallbackTexture)
		ShareTexture(&image->fallbackTexture, from->fallbackTexture);
	return true;
}

// 141DA7180  gfx_d3d (file unknown)
// Copies an image's levels into a part of a larger one, at x, y of its first level: how small textures are packed into arrays.
// From `firstLevel` on, until a side is under four texels. The larger image's part is halved with each level.
void sub_141DA7180(void *, GfxImage *image, int x, int y, int firstSlice, GfxImage *from, int firstLevel, int, int, int, int width,
                   int height, int sliceCount, int levelCount)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	void *context = *(void **)(gfxCmdBufSourceState + STATE_DEVICE);
	if (from && image)
	{
		width >>= firstLevel;
		height >>= firstLevel;
		void *dest;
		void *source;
		ComCall<void>(image->texture, VIEW_GetResource, &dest);
		ComCall<void>(from->texture, VIEW_GetResource, &source);
		unsigned int side = (unsigned int)(height < width ? height : width);
		for (int level = 0; level < levelCount && side >= 4; level++)
		{
			const D3D11_BOX box = {0, 0, 0, (unsigned int)width, (unsigned int)height, 1};
			for (int slice = 0; slice < sliceCount; slice++)
				ComCall<void>(context, CTX_CopySubresourceRegion, dest, (firstSlice + slice) * image->levelCount + level, x, y, 0u,
				              source, from->levelCount * slice + level + firstLevel, &box);
			side >>= 1;
			x >>= 1;
			y >>= 1;
			width >>= 1;
			height >>= 1;
		}
		ComCall<unsigned long>(dest, UNK_Release);
		ComCall<unsigned long>(source, UNK_Release);
	}
	ScopedCriticalSection_Destruct(&lock);
}

static unsigned int LevelCountOf(void *view, void **texture)
{
	D3D11_TEXTURE2D_DESC desc = {};
	ComCall<void>(view, VIEW_GetResource, texture);
	ComCall<void>(*texture, TEXTURE2D_GetDesc, &desc);
	return desc.MipLevels;
}

// 141D6F000  gfx_d3d (file unknown)
// A streamed image takes a texture with more levels or fewer: the levels both have are copied from the old one, those it is
// missing from `newLevel`, a texture of one level (the same one for each of them, B0121). `step` -1 lets go of the texture
// instead, back to the small copy; 0 leaves the missing levels alone. The old texture is released when the GPU is done with it.
void sub_141D6F000(GfxImage *image, int step, void *view, void *newLevel)
{
	if (!image->streaming)
		return;
	void *old = image->texture;
	image->texture = nullptr;
	if (step == -1)
	{
		image->useFallback = image->fallbackTexture != nullptr;
	}
	else
	{
		void *oldTexture = nullptr;
		const unsigned int oldCount = old ? LevelCountOf(old, &oldTexture) : 0;
		image->texture = view;
		void *texture = nullptr;
		const unsigned int count = LevelCountOf(view, &texture);
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		const unsigned int kept = oldCount < count ? oldCount : count;
		unsigned int from = oldCount - kept;
		for (unsigned int level = count - kept; level < count; level++, from++)
			ComCall<void>(dx_context, CTX_CopySubresourceRegion, texture, level, 0u, 0u, 0u, oldTexture, from, (void *)nullptr);
		if (oldTexture)
			ComCall<unsigned long>(oldTexture, UNK_Release);
		if (newLevel && step && count > oldCount)
		{
			for (unsigned int level = 0; level < count - oldCount; level++)
				ComCall<void>(dx_context, CTX_CopySubresourceRegion, texture, level, 0u, 0u, 0u, newLevel, 0u, (void *)nullptr);
		}
		if (texture)
			ComCall<unsigned long>(texture, UNK_Release);
		image->useFallback = 0;
		ScopedCriticalSection_Destruct(&lock);
	}
	if (old)
		sub_141DA5310(old, 1);
	if (newLevel)
		ComCall<unsigned long>(newLevel, UNK_Release);
}

// 141D6F310  gfx_d3d/r_image.cpp (file unknown)
// Makes the texture of a cube array from its pixels, which hold every face of a level before the next level, leaving out the
// largest levels when a dvar says so; or, when they have gone, only lets go of the one there was. Nothing checks that the
// levels fit the table (B0111).
void sub_141D6F310(const GfxStreamedCubes *streamed, unsigned char loaded)
{
	GfxImage *image = streamed->image;
	void *old = image->texture;
	image->texture = nullptr;
	if (loaded)
	{
		D3D11_SUBRESOURCE_DATA init[IMAGE_MAX_SUBRESOURCES];
		const int first = cubes::FirstLevel(image);
		cubes::Describe(image, first, init);
		const int format = image->format;
		const unsigned int cubeCount = image->depth;
		D3D11_TEXTURE2D_DESC desc;
		desc.Width = cubes::LevelSize(image, first);
		desc.Height = desc.Width;
		desc.MipLevels = (unsigned int)(image->levelCount - first);
		desc.ArraySize = cubeCount * 6;
		desc.Format = (unsigned int)(format == DXGI_FORMAT_D16_UNORM ? (int)DXGI_FORMAT_R16_TYPELESS : format);
		desc.SampleCount = 1;
		desc.SampleQuality = 0;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		desc.CPUAccessFlags = 0;
		desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
		void *texture;
		R_CreateTexture2DEx(&desc, init, &texture, 1);
		D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
		viewDesc.Format = (unsigned int)(format == DXGI_FORMAT_D16_UNORM ? (int)DXGI_FORMAT_R16_UNORM : format);
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
		viewDesc.TextureCubeArray.MostDetailedMip = 0;
		viewDesc.TextureCubeArray.MipLevels = 0xFFFFFFFF;
		viewDesc.TextureCubeArray.First2DArrayFace = 0;
		viewDesc.TextureCubeArray.NumCubes = cubeCount;
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &image->texture);
		sub_141DD3220(image->texture, &desc, MEMORY_TEXTURES);
		ComCall<unsigned long>(texture, UNK_Release);
	}
	if (old)
	{
		sub_141DD3730(old, MEMORY_TEXTURES);
		ComCall<unsigned long>(old, UNK_Release);
	}
}
