// gfx_d3d/r_capture_d3d.h (reconstructed): Direct3D's side of r_capture_bodies.h. File name descriptive.
#pragma once

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_capture_bodies.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_resource_desc.h"

extern const GUID IID_ID3D11Texture2D;

struct Direct3DCapture
{
	enum { CAPTURE_CAN_FAIL = 0, CAPTURE_KEEPS_INSIDE = 0, CAPTURE_CHECKS_FILES = 0 };
	// Compares the size asked for last time, not the texture's (B0139)
	static bool CaptureFits(int width, int height)
	{
		return unk_14D818660 == width && unk_14D818664 == height;
	}
	static void CaptureSize(int *, int *) {}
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

namespace capture
{
template <typename Device>
inline bool Screenshot(int width, int height, unsigned char *out)  // 141DE80C0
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
	if (Device::CAPTURE_KEEPS_INSIDE)
		ToBgrWithin(out, (const unsigned char *)mapped.pData, mapped.RowPitch, (int)desc.Width, (int)desc.Height, width, height);
	else
		ToBgr(out, (const unsigned char *)mapped.pData, mapped.RowPitch, width, height);  // however large it is (B0141)
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<void>(dx_context, CTX_Unmap, copy, 0u);
	ScopedCriticalSection_Destruct(&lock);
	ComCall<unsigned long>(copy, UNK_Release);
	return true;
}
}
