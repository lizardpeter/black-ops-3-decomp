// Pictures going in and out of the renderer outside its own drawing: the video capture's frames, screenshots, thumbnails, and
// textures made from files. Of the original files only r_screenshot.cpp's name is known, from the PS4 builds, which have none of
// these functions; this file's name is descriptive.

#include "gfx_d3d/r_capture.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_capture_bodies.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_resource_desc.h"

extern const GUID IID_ID3D11Texture2D;

struct Direct3DCapture
{
	enum { CAPTURE_CAN_FAIL = 0 };
	// Compares the size asked for last time, not the texture's (B0139)
	static bool CaptureFits(int width, int height)
	{
		return unk_14D818660 == width && unk_14D818664 == height;
	}
	static void MakeCapture(int width, int height)
	{
		D3D11_TEXTURE2D_DESC desc;
		desc.Width = (unsigned int)width;
		desc.Height = (unsigned int)height;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleCount = 1;
		desc.SampleQuality = 0;
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		desc.MiscFlags = 0;
		ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, (const void *)nullptr, &unk_14D818670);
	}
	static const unsigned char *MapCapture(unsigned int *rowPitch)
	{
		D3D11_MAPPED_SUBRESOURCE mapped;
		ComCall<int>(dx_context, CTX_Map, unk_14D818670, 0u, (unsigned int)D3D11_MAP_READ, 0u, &mapped);
		*rowPitch = mapped.RowPitch;
		return (const unsigned char *)mapped.pData;
	}
	static void UnmapCapture()
	{
		ComCall<void>(dx_context, CTX_Unmap, unk_14D818670, 0u);
	}

	// The staging texture is one to read from, and is written to (B0138).
	static unsigned char *MapThumbnail(GfxCodeImage *image, int, int *rowPitch)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		void *texture = nullptr;
		ComCall<void>(image->image.texture, VIEW_GetResource, &texture);
		D3D11_TEXTURE2D_DESC desc;
		ComCall<void>(texture, TEXTURE2D_GetDesc, &desc);
		ComCall<unsigned long>(texture, UNK_Release);
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		desc.MiscFlags = 0;
		void *staging;
		ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, (const void *)nullptr, &staging);
		D3D11_MAPPED_SUBRESOURCE mapped;
		ComCall<int>(dx_context, CTX_Map, staging, 0u, (unsigned int)D3D11_MAP_READ, 0u, &mapped);
		unk_1490FFE90 = staging;
		*rowPitch = (int)mapped.RowPitch;
		unsigned char *pixels = (unsigned char *)mapped.pData;
		ScopedCriticalSection_Destruct(&lock);
		return pixels;
	}
	// The image's texture is not let go of again (B0138).
	static void FinishThumbnail(GfxCodeImage *image, int)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		if (unk_1490FFE90)
		{
			void *texture = nullptr;
			ComCall<void>(image->image.texture, VIEW_GetResource, &texture);
			ComCall<void>(dx_context, CTX_CopyResource, texture, unk_1490FFE90);
			ComCall<void>(dx_context, CTX_Unmap, unk_1490FFE90, 0u);
			ComCall<unsigned long>(unk_1490FFE90, UNK_Release);
			unk_1490FFE90 = nullptr;
		}
		ScopedCriticalSection_Destruct(&lock);
	}

	static void *MakeTexture(const void *pixels, unsigned int width, unsigned int height, unsigned int format, void **view,
		D3D11_TEXTURE2D_DESC *desc)
	{
		desc->Width = width;
		desc->Height = height;
		desc->MipLevels = 1;
		desc->ArraySize = 1;
		desc->Format = format;
		desc->SampleCount = 1;
		desc->SampleQuality = 0;
		desc->Usage = D3D11_USAGE_DEFAULT;
		desc->BindFlags = D3D11_BIND_SHADER_RESOURCE;
		desc->CPUAccessFlags = 0;
		desc->MiscFlags = 0;
		const D3D11_SUBRESOURCE_DATA init = {pixels, width * 4, width * height * 4};
		void *texture;
		ComCall<int>(dx_device, DEV_CreateTexture2D, desc, &init, &texture);
		D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
		viewDesc.Format = format;
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		viewDesc.Texture.MostDetailedMip = 0;
		viewDesc.Texture.MipLevels = 0xFFFFFFFF;
		viewDesc.Texture.FirstArraySlice = 0;
		viewDesc.Texture.ArraySize = 0;
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, view);
		return texture;
	}
	static void *TextureFromPixels(const void *pixels, unsigned int width, unsigned int height)
	{
		void *view = nullptr;
		D3D11_TEXTURE2D_DESC desc;
		void *texture = MakeTexture(pixels, width, height, DXGI_FORMAT_B8G8R8X8_UNORM, &view, &desc);
		sub_141DD3220(view, &desc, MEMORY_TEXTURES);
		ComCall<unsigned long>(texture, UNK_Release);
		return view;
	}
	// The statistics are given the texture, where everything else gives them the view (B0142).
	static void *ModelTexture(const void *pixels, unsigned int width, unsigned int height)
	{
		void *view;
		D3D11_TEXTURE2D_DESC desc;
		void *texture = MakeTexture(pixels, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, &view, &desc);
		sub_141DD3220(texture, &desc, MEMORY_TEXTURES);
		ComCall<unsigned long>(texture, UNK_Release);
		return view;
	}
};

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
	void *source;
	if (ComCall<int>(dx_swapChain, SWAPCHAIN_GetBuffer, 0u, &IID_ID3D11Texture2D, &source) < 0)
		return false;
	D3D11_TEXTURE2D_DESC desc;
	unsigned int dimension;
	ComCall<void>(source, TEXTURE2D_GetDesc, &desc);
	ComCall<void>(source, RESOURCE_GetType, &dimension);
	if (desc.SampleCount > 1)
	{
		D3D11_TEXTURE2D_DESC resolvedDesc = desc;
		resolvedDesc.SampleCount = 1;
		resolvedDesc.SampleQuality = 0;
		resolvedDesc.Usage = D3D11_USAGE_DEFAULT;
		resolvedDesc.BindFlags = 0;
		resolvedDesc.CPUAccessFlags = 0;
		void *resolved;
		if (ComCall<int>(dx_device, DEV_CreateTexture2D, &resolvedDesc, (const void *)nullptr, &resolved) < 0)
		{
			ComCall<unsigned long>(source, UNK_Release);
			return false;
		}
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		ComCall<void>(dx_context, CTX_ResolveSubresource, resolved, 0u, source, 0u, desc.Format);
		ScopedCriticalSection_Destruct(&lock);
		ComCall<void>(resolved, TEXTURE2D_GetDesc, &desc);
		ComCall<unsigned long>(source, UNK_Release);
		source = resolved;
	}
	void *copy = nullptr;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.BindFlags = 0;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, (const void *)nullptr, &copy) < 0 || !copy)
	{
		ComCall<unsigned long>(source, UNK_Release);
		return false;
	}
	D3D11_MAPPED_SUBRESOURCE mapped;
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		ComCall<void>(dx_context, CTX_CopyResource, copy, source);
		ComCall<unsigned long>(source, UNK_Release);
		const int result = ComCall<int>(dx_context, CTX_Map, copy, 0u, (unsigned int)D3D11_MAP_READ, 0u, &mapped);
		ScopedCriticalSection_Destruct(&lock);
		if (result < 0)
		{
			ComCall<unsigned long>(copy, UNK_Release);
			return false;
		}
	}
	capture::ToBgr(out, (const unsigned char *)mapped.pData, mapped.RowPitch, width, height);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<void>(dx_context, CTX_Unmap, copy, 0u);
	ScopedCriticalSection_Destruct(&lock);
	ComCall<unsigned long>(copy, UNK_Release);
	return true;
}

// 14241BB40  file unknown
// Puts a model file from outside the fastfiles into a model that is loaded: the mesh in place of its first surface's, the two
// textures in place of its first material's.
void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size)
{
	capture::LoadUgcModel<Direct3DCapture>(model, file, size);
}
