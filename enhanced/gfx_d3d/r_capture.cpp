// gfx_d3d/r_capture.cpp, enhanced: pictures and models from outside the fastfiles are checked before they are used, and pictures of the
// screen are not read past their edges. The bodies are shared (gfx_d3d/r_capture_bodies.h, r_capture_fixed.h), with the Vulkan versions
// too.

#include "r_capture_fixed.h"

#include "gfx_d3d/r_capture_d3d.h"

struct Direct3DCaptureFixed : Direct3DCapture
{
	enum { CAPTURE_CAN_FAIL = 1, CAPTURE_KEEPS_INSIDE = 1, CAPTURE_CHECKS_FILES = 1 };
	static void CaptureSize(int *width, int *height)
	{
		D3D11_TEXTURE2D_DESC desc;
		ComCall<void>(unk_14D818670, TEXTURE2D_GetDesc, &desc);
		*width = (int)desc.Width;
		*height = (int)desc.Height;
	}
	static bool CaptureFits(int width, int height)
	{
		int hasWidth, hasHeight;
		CaptureSize(&hasWidth, &hasHeight);
		return hasWidth == width && hasHeight == height;
	}
	static const unsigned char *MapCapture(unsigned int *rowPitch)
	{
		D3D11_MAPPED_SUBRESOURCE mapped;
		if (!unk_14D818670 || ComCall<int>(dx_context, CTX_Map, unk_14D818670, 0u, (unsigned int)D3D11_MAP_READ, 0u, &mapped) < 0)
			return nullptr;
		*rowPitch = mapped.RowPitch;
		return (const unsigned char *)mapped.pData;
	}

	static void FillImage(GfxCodeImage *image, const void *pixels, unsigned int rowPitch)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		void *texture = nullptr;
		ComCall<void>(image->image.texture, VIEW_GetResource, &texture);
		ComCall<void>(dx_context, CTX_UpdateSubresource, texture, 0u, (const D3D11_BOX *)nullptr, pixels, rowPitch, 0u);
		ComCall<unsigned long>(texture, UNK_Release);
		ScopedCriticalSection_Destruct(&lock);
	}

	// Null when Direct3D makes none
	static void *PictureView(const void *pixels, unsigned int width, unsigned int height, unsigned int format)
	{
		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = width;
		desc.Height = height;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = format;
		desc.SampleCount = 1;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		const D3D11_SUBRESOURCE_DATA init = {pixels, width * 4, width * height * 4};
		void *texture = nullptr, *view = nullptr;
		if (ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, &init, &texture) < 0)
			return nullptr;
		if (ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, (const void *)nullptr, &view) < 0)
			view = nullptr;
		if (view)
			sub_141DD3220(view, &desc, MEMORY_TEXTURES);  // by the view, which is what is asked for when it is released (B0142)
		ComCall<unsigned long>(texture, UNK_Release);
		return view;
	}
	static void *TextureFromPixels(const void *pixels, unsigned int width, unsigned int height)
	{
		return PictureView(pixels, width, height, DXGI_FORMAT_B8G8R8X8_UNORM);
	}
	static void *ModelTexture(const void *pixels, unsigned int width, unsigned int height)
	{
		return PictureView(pixels, width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
	}
};

// 1426848D0  file unknown
// P0080 (B0139): whether the capture's texture can be kept goes by the size it has, not by the size of the video asked for last.
bool sub_1426848D0(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48)
{
	ScopedCriticalSection lock;  // the render thread may be copying to the old one
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	const bool ready = capture::Begin<Direct3DCaptureFixed>(width, height, unknown08, unknown0C, unknown34, unknown38, unknown48);
	ScopedCriticalSection_Destruct(&lock);
	return ready;
}

// 142685220  file unknown
// P0081 (B0140): a texel past the picture's edge is the one at the edge.
void sub_142685220(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	void *, char filtered)
{
	capture::Read<Direct3DCaptureFixed>(out, width, height, x, y, regionWidth, regionHeight, tileX, tileY, filtered);
}

// 1421F0A70  file unknown
// P0089 (B0144): a picture that is too large for a texture, or can't be read, gives none.
void *Gfx_LoadTextureFromPng(const char *path)
{
	return capture::TextureFromPicture<Direct3DCaptureFixed>(path);
}

// 1423771C0  file unknown
// P0079 (B0137, B0138): each picture is decoded into memory of its own size, whatever was in the slot before.
void sub_1423771C0(void *, GfxThumbnail *thumbnail)
{
	capture::LoadThumbnailFixed<Direct3DCaptureFixed>(thumbnail);
}

// 141DE80C0  file unknown
// P0082 (B0141): no more is read than the window shows; what is asked for beyond that stays as it is.
bool sub_141DE80C0(int, int, int width, int height, int, unsigned char *out)
{
	return capture::Screenshot<Direct3DCaptureFixed>(width, height, out);
}

// 14241BB40  file unknown
// P0078 (B0136, B0142): nothing is done with a file that doesn't hold what it says it does.
void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size)
{
	capture::LoadUgcModelFixed<Direct3DCaptureFixed>(model, file, size);
}
