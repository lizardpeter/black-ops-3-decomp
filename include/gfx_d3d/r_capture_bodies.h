// gfx_d3d/r_capture_bodies.h (reconstructed): the bodies of r_capture.cpp's functions, with the calls to the device in a class,
// `Device`: Direct3D's in src/gfx_d3d/r_capture.cpp, Vulkan's in enhanced/gfx_vk/layer_capture.cpp. File name descriptive.
//
//   static bool CaptureFits(int width, int height);            whether the capture's texture can be kept
//   static void MakeCapture(int width, int height);            in unk_14D818670
//   static const unsigned char *MapCapture(unsigned int *rowPitch);
//   static void UnmapCapture();
//   static unsigned char *MapThumbnail(GfxCodeImage *image, int width, int *rowPitch);   somewhere to write an image's pixels
//   static void FinishThumbnail(GfxCodeImage *image, int rowPitch);                      puts them into it
//   CAPTURE_CAN_FAIL                                           MapCapture can return null, and nothing is read then
//   CAPTURE_KEEPS_INSIDE                                       a texel past the picture's edge is the one at the edge. The original
//                                                              reads what is in memory there (B0140)
//   static void CaptureSize(int *width, int *height);          of the picture; only asked for with CAPTURE_KEEPS_INSIDE
//   static void *TextureFromPixels(const void *pixels, unsigned int width, unsigned int height);   BGRX; its shader view
//   static void *ModelTexture(const void *pixels, unsigned int width, unsigned int height);        RGBA; its shader view
#pragma once

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_capture.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"

// ---- the video capture ----------------------------------------------------------------------------------------------
extern int unk_14D818660;              // the size asked for last
extern int unk_14D818664;
extern int unk_14D818668;
extern int unk_14D81866C;
extern bool unk_14D818678;             // the event is made
extern void *unk_14D818688;            // room for a frame in the encoder's format
extern bool unk_14D818690;
extern int unk_14D818694;
extern int unk_14D818698;
extern float unk_14D8186A8;

// ---- thumbnails -------------------------------------------------------------------------------------------------------
enum
{
	THUMBNAIL_SLOTS = 32,
	CRITSECT_THUMBNAILS = 6,
	THUMBNAIL_IMAGE_FLAGS = 4,
};
extern int cl_gamestateMode;
extern const dvar_t *ui_level_sv;
extern bool s_runningUILevel;
extern bool unk_149ABF738;
extern char *unk_149ABF730;
extern char *unk_1599AE178;
extern unsigned long long unk_1490FFD78;  // the memory the JPEG decoder works in: its size, where it is, how much is used
extern char *unk_1490FFD80;
extern unsigned long long unk_1490FFD88;
extern GfxCodeImage *unk_1490FFD90[THUMBNAIL_SLOTS];
extern void *unk_1490FFE90;               // the texture the pixels are written to on their way
void *sub_141DAE450(const char *data, int size, int *width, int *height, int *format);  // opens a JPEG file; null when it isn't one
bool sub_141DAE720(void *jpeg, unsigned char *out, int rowPitch, unsigned int rows);    // decodes and closes it
bool sub_141DAE8F0(void *jpeg);                                                         // closes it

// ---- pictures through Windows' own decoders (wincodec.h) ----------------------------------------------------------------
enum WicSlot : unsigned int
{
	WICFACTORY_CreateDecoderFromFilename = 3,  // 1421F0B20 `call [rax+0x18]`
	WICDECODER_GetFrame = 13,                  // 1421F0B3A `call [rax+0x68]`
	WICSOURCE_GetSize = 3,                     // 1421F0B57 `call [rax+0x18]`
	WICSOURCE_GetPixelFormat = 4,              // 1421F0B78 `call [rax+0x20]`
	WICSOURCE_CopyPixels = 7,                  // 1421F0BDC `call [r10+0x38]`
};
extern const GUID CLSID_WICImagingFactory;
extern const GUID IID_IWICImagingFactory;
extern const GUID GUID_WICPixelFormat32bppBGR;
extern "C" int CoCreateInstance(const GUID &clsid, void *outer, unsigned int context, const GUID &iid, void **out);
extern "C" int WICConvertBitmapSource(const GUID &format, void *source, void **out);
extern "C" int mbstowcs_s(size_t *converted, wchar_t *out, size_t outCount, const char *in, size_t count);

namespace capture
{
enum
{
	RT_CAPTURED_SIZE = 10,                 // the target whose size the capture's texture gets
	BLOCK_MARGIN = 16,
};

template <typename Device>
inline bool Begin(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48)  // 1426848D0
{
	const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + RT_CAPTURED_SIZE;
	const GfxResolutionParts *parts = &target->resolutions[target->isSceneSized ? gfx_resolutionInUse : 0];
	const int targetWidth = parts->width, targetHeight = parts->height;
	if (unk_14D818670 && !Device::CaptureFits(targetWidth, targetHeight))
	{
		ComCall<unsigned long>(unk_14D818670, UNK_Release);
		unk_14D818670 = nullptr;
	}
	if (!unk_14D818670)
		Device::MakeCapture(targetWidth, targetHeight);
	if (!unk_14D818678)
	{
		unk_14D818680 = CreateEventA(nullptr, 0, 0, nullptr);
		unk_14D818678 = true;
	}
	if (unk_14D818688 && (unk_14D818660 != width || unk_14D818664 != height))
	{
		free(unk_14D818688);
		unk_14D818688 = nullptr;
	}
	if (!unk_14D818688)
	{
		const int columns = (int)((unsigned int)width + BLOCK_MARGIN), rows = (int)((unsigned int)height + BLOCK_MARGIN);
		const int quarter = (int)((unsigned int)(columns / 2) * (unsigned int)rows) / 2;
		unk_14D818688 = malloc((size_t)(long long)(int)((unsigned int)rows * (unsigned int)columns + (unsigned int)quarter * 2));
	}
	unk_14D818660 = width;
	unk_14D818664 = height;
	unk_14D818668 = unknown08;
	unk_14D81866C = unknown0C;
	unk_14D818690 = false;
	unk_14D818694 = unknown34;
	unk_14D818698 = unknown38;
	unk_14D8186A8 = unknown48;
	return true;
}

// The compares are written so that a value that is no number passes through, as in the exe.
inline unsigned char ToByte(float value)
{
	float clamped = value;
	if (value - 1.0f >= 0.0f)
		clamped = 1.0f;
	if (0.0f - value >= 0.0f)
		clamped = 0.0f;
	return (unsigned char)(int)(clamped * 255.0f);
}

struct Frame
{
	const unsigned char *pixels;
	unsigned int rowPitch;
	int width, height;                     // with CAPTURE_KEEPS_INSIDE
};

template <typename Device>
inline const unsigned char *Texel(const Frame *frame, int x, int y)
{
	if (Device::CAPTURE_KEEPS_INSIDE)
	{
		x = x < 0 ? 0 : x >= frame->width ? frame->width - 1 : x;
		y = y < 0 ? 0 : y >= frame->height ? frame->height - 1 : y;
	}
	return frame->pixels + ((unsigned int)y * frame->rowPitch + (unsigned int)x * 4);
}

// Part of a frame scaled to `width` by `height`. When that is larger than the part, the picture is put together from several
// frames ("tiles"), each drawn a fraction of a texel further on: this frame is number tileX, tileY of them, and gives every so
// many-th texel of the whole. `filtered`: each texel is spread over those it covers and added to what earlier tiles left there;
// otherwise each pixel is its nearest texel, and only those this tile has are written, one after the other.
template <typename Device>
inline void Read(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	char filtered)  // 142685220
{
	WaitForSingleObject(unk_14D818680, INFINITE);
	const int tilesX = (int)((regionWidth + (float)width - 1.0f) / regionWidth);
	const int tilesY = (int)(((float)height + regionHeight - 1.0f) / regionHeight);
	regionWidth *= (float)tilesX;
	regionHeight *= (float)tilesY;
	x *= (float)tilesX;
	y *= (float)tilesY;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	Frame frame = {};
	frame.pixels = Device::MapCapture(&frame.rowPitch);
	if (Device::CAPTURE_CAN_FAIL && !frame.pixels)
	{
		ScopedCriticalSection_Destruct(&lock);
		return;
	}
	if (Device::CAPTURE_KEEPS_INSIDE)
		Device::CaptureSize(&frame.width, &frame.height);
	if (!filtered)
	{
		const float stepX = regionWidth / (float)width, stepY = regionHeight / (float)height;
		for (int row = 0; row < height; row++)
		{
			if (width <= 0)
				continue;
			const int right = (int)ceilf(x + regionWidth), left = (int)floorf(x);
			const int bottom = (int)ceilf(regionHeight + y), top = (int)floorf(y);
			int fromY = (int)floorf((float)row * stepY + y + 0.5f);
			if (fromY >= bottom)
				fromY = bottom;
			if (top >= fromY)
				fromY = top;
			for (int column = 0; column < width; column++)
			{
				int fromX = (int)floorf((float)column * stepX + x + 0.5f), texelY = fromY;
				if (fromX >= right)
					fromX = right;
				if (left >= fromX)
					fromX = left;
				if (tilesX > 1)
				{
					if (fromX % tilesX != tileX)
						continue;
					fromX /= tilesX;
				}
				if (tilesY > 1)
				{
					if (texelY % tilesY != tileY)
						continue;
					texelY /= tilesY;
				}
				const unsigned char *texel = Texel<Device>(&frame, fromX, texelY);
				out[0] = texel[0];
				out[1] = texel[1];
				out[2] = texel[2];
				out[3] = texel[3];
				out += 4;
			}
		}
	}
	else
	{
		if (!tileX && !tileY)
			memset(out, 0, (size_t)(long long)(int)((unsigned int)height * (unsigned int)width * 4));
		const int firstX = (int)floorf((float)tileX + x);
		const int endX = (int)ceilf(regionWidth + x - (float)firstX) + firstX;
		const int firstY = (int)floorf((float)tileY + y);
		const int endY = (int)ceilf(regionHeight + y - (float)firstY) + firstY;
		const float scaleX = (float)width / regionWidth, scaleY = (float)height / regionHeight;
		int lastColumn = -1, lastRow = -1;  // the pixel `sum` is of: kept as it is before rounding
		float sum[4] = {};
		for (int fromY = firstY; fromY < endY; fromY += tilesY)
		{
			const float up = ((float)fromY - y) * scaleY, down = ((float)fromY - y + 1.0f) * scaleY;
			for (int fromX = firstX; fromX < endX; fromX += tilesX)
			{
				const unsigned char *texel = Texel<Device>(&frame, fromX / tilesX, fromY / tilesY);
				const float start = ((float)fromX - x) * scaleX, end = ((float)fromX - x + 1.0f) * scaleX;
				for (int row = (int)floorf(up); row < (int)ceilf(down); row++)
				{
					if (row < 0 || row >= height)
						continue;
					float coveredY = 1.0f;
					if (up > (float)row)
						coveredY -= up - (float)row;
					if ((float)(row + 1) > down)
						coveredY -= (float)(row + 1) - down;
					for (int column = (int)floorf(start); column < (int)ceilf(end); column++)
					{
						if (column < 0 || column >= width)
							continue;
						float coveredX = 1.0f;
						if (start > (float)column)
							coveredX -= start - (float)column;
						if ((float)(column + 1) > end)
							coveredX -= (float)(column + 1) - end;
						unsigned char *pixel = out + (int)(((unsigned int)column + (unsigned int)row * (unsigned int)width) * 4);
						if (lastColumn != column || lastRow != row)
						{
							for (int i = 0; i < 4; i++)
								sum[i] = (float)pixel[i] / 255.0f;
							lastColumn = column;
							lastRow = row;
						}
						for (int i = 0; i < 4; i++)
						{
							sum[i] += (float)texel[i] / 255.0f * coveredX * coveredY;
							pixel[i] = ToByte(sum[i]);
						}
					}
				}
			}
		}
	}
	Device::UnmapCapture();
	ScopedCriticalSection_Destruct(&lock);
}

// Rows of RGBA to rows of BGR without gaps. A row's rest is skipped as a signed number, as in the exe.
inline void ToBgr(unsigned char *out, const unsigned char *pixels, unsigned int rowPitch, int width, int height)
{
	const int rest = (int)(rowPitch - (unsigned int)width * 4);
	for (int row = 0; row < height; row++, pixels += rest)
	{
		for (int column = 0; column < width; column++, pixels += 4, out += 3)
		{
			out[0] = pixels[2];
			out[1] = pixels[1];
			out[2] = pixels[0];
		}
	}
}

// The same of a picture that may be smaller than what is asked for. What it doesn't cover stays as it is.
inline void ToBgrWithin(unsigned char *out, const unsigned char *pixels, unsigned int rowPitch, int pictureWidth, int pictureHeight,
	int width, int height)
{
	for (int row = 0; row < height && row < pictureHeight; row++)
		ToBgr(out + (size_t)row * (unsigned int)width * 3, pixels + (size_t)row * rowPitch, 0, width < pictureWidth ? width : pictureWidth, 1);
}

// ---- thumbnails -------------------------------------------------------------------------------------------------------
// An image for a thumbnail that has none yet, in a free slot. False when there is no slot or no image.
inline bool FindSlot(GfxThumbnail *thumbnail)
{
	for (int i = 0; i < THUMBNAIL_SLOTS; i++)
	{
		if (unk_1490FFD90[i])
			continue;
		char name[32];
		sprintf(name, "%s%02d", "ui_screenshot", i);
		unk_1490FFD90[i] = R_CodeImage_Create((unsigned int)thumbnail->width, (unsigned int)thumbnail->height, DXGI_FORMAT_R8G8B8A8_UNORM,
			THUMBNAIL_IMAGE_FLAGS, name);
		thumbnail->slot = unk_1490FFD90[i] ? i : -1;
		return thumbnail->slot >= 0;
	}
	thumbnail->slot = -1;
	return false;
}

// Where the JPEG decoder is to work: there are places for it in a film and in the menus.
inline void SetDecoderMemory()
{
	if (cl_gamestateMode == 2)
	{
		unk_1490FFD80 = unk_149ABF738 ? unk_149ABF730 + 0x6304A0 : nullptr;
		unk_1490FFD78 = 0x40000;
	}
	else if (Dvar_GetBool(ui_level_sv) && s_runningUILevel)
	{
		unk_1490FFD80 = unk_1599AE178;
		unk_1490FFD78 = 0x1C0000;
	}
	else
	{
		unk_1490FFD80 = nullptr;
		unk_1490FFD78 = 0;
	}
	unk_1490FFD88 = 0;
}

template <typename Device>
inline void LoadThumbnail(GfxThumbnail *thumbnail)  // 1423771C0
{
	SetDecoderMemory();
	int format;
	void *jpeg = sub_141DAE450(thumbnail->data, thumbnail->size, &thumbnail->width, &thumbnail->height, &format);
	if (!jpeg)
	{
		thumbnail->state = THUMBNAIL_FAILED;
		return;
	}
	if ((thumbnail->slot < 0 && !FindSlot(thumbnail)) || (unsigned int)thumbnail->slot >= THUMBNAIL_SLOTS ||
	    !unk_1490FFD90[thumbnail->slot])
	{
		sub_141DAE8F0(jpeg);
		return;
	}
	GfxCodeImage *const *slot = &unk_1490FFD90[thumbnail->slot];
	GfxCodeImage *image = *slot;
	thumbnail->image = image;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, (CriticalSection)CRITSECT_THUMBNAILS, SCOPED_CRITSECT_NORMAL);
	int rowPitch;
	unsigned char *pixels = Device::MapThumbnail(image, thumbnail->width, &rowPitch);
	if (!pixels)
	{
		sub_141DAE8F0(jpeg);
		ScopedCriticalSection_Destruct(&lock);
		return;
	}
	const bool decoded = sub_141DAE720(jpeg, pixels, rowPitch, image->image.height);
	Device::FinishThumbnail(*slot, rowPitch);
	if (!decoded)
		thumbnail->state = THUMBNAIL_FAILED;
	ScopedCriticalSection_Destruct(&lock);
	if (decoded)
		thumbnail->state = THUMBNAIL_DONE;
}

// ---- files --------------------------------------------------------------------------------------------------------------
enum
{
	TEXTURE_SIZE_MAX = 16384,              // of a side; Direct3D 11's own limit
};

inline bool IsTextureSize(unsigned int width, unsigned int height)
{
	return width && height && width <= TEXTURE_SIZE_MAX && height <= TEXTURE_SIZE_MAX;
}

// With CAPTURE_CHECKS_FILES a picture of a size no texture can have, or one that can't be read, gives none (B0144).
template <typename Device>
inline void *TextureFromPicture(const char *path)  // 1421F0A70
{
	void *view = nullptr, *factory = nullptr, *decoder = nullptr, *frame = nullptr, *converted = nullptr;
	wchar_t widePath[0x104];
	size_t length;
	mbstowcs_s(&length, widePath, 0x104, path, (size_t)-1);
	if (CoCreateInstance(CLSID_WICImagingFactory, nullptr, 1, IID_IWICImagingFactory, &factory) < 0)
		return view;
	if (ComCall<int>(factory, WICFACTORY_CreateDecoderFromFilename, widePath, (const GUID *)nullptr, 0x80000000u, 0, &decoder) >= 0)
	{
		if (ComCall<int>(decoder, WICDECODER_GetFrame, 0u, &frame) >= 0)
		{
			unsigned int width, height;
			bool usable = ComCall<int>(frame, WICSOURCE_GetSize, &width, &height) >= 0;
			usable = !Device::CAPTURE_CHECKS_FILES || (usable && IsTextureSize(width, height));
			GUID format = {};
			ComCall<int>(frame, WICSOURCE_GetPixelFormat, &format);
			if (usable && WICConvertBitmapSource(GUID_WICPixelFormat32bppBGR, frame, &converted) >= 0)
			{
				unsigned char *pixels = new unsigned char[width * height * 4];
				const int copied = ComCall<int>(converted, WICSOURCE_CopyPixels, (const void *)nullptr, width * 4, width * height * 4, pixels);
				ComCall<unsigned long>(converted, UNK_Release);
				if (!Device::CAPTURE_CHECKS_FILES || copied >= 0)  // else a file that breaks off
					view = Device::TextureFromPixels(pixels, width, height);
				delete[] pixels;
			}
			ComCall<unsigned long>(frame, UNK_Release);
		}
		ComCall<unsigned long>(decoder, UNK_Release);
	}
	ComCall<unsigned long>(factory, UNK_Release);
	return view;
}

enum : unsigned long long
{
	UGC_MODEL_MAGIC = 0x204347552D334F42,  // "BO3-UGC "
};
enum
{
	UGC_MODEL_VERSION = 0x101,
	UGC_MODEL_TEXTURES = 2,
	MODEL_LOD = 0x88,
	MODEL_MATERIALS = 0xC8,
	MODEL_BOUNDS = 0xF4,
	LOD_SURFACE = 0x68,
	LOD_BUFFERS = 0x70,
	MATERIAL_IMAGES = 0x280,

	// What LOD_BUFFERS points at: flags first. The mesh owns the buffers, which 141D6EEF0 releases when it is unloaded
	MESH_BLENDS_SHARED = 8,                // the blend buffer is not the mesh's
	MESH_POSITIONS = 0x30,
	MESH_PACKED = 0x38,
	MESH_BLENDS = 0x40,
	MESH_INDICES = 0x48,
};

inline void MakeModelBuffer(void **buffer, const void *data, unsigned int size, unsigned int bindFlags)
{
	D3D11_BUFFER_DESC desc;
	desc.ByteWidth = size;
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = bindFlags;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	desc.StructureByteStride = 0;
	const D3D11_SUBRESOURCE_DATA init = {data, 0, 0};
	R_CreateBufferEx(&desc, &init, buffer, 0);
	sub_141DD34C0(*buffer, &desc, MEMORY_INDEX_BUFFERS);
}

// The mesh's buffers, of what the file has: positions, the rest of each vertex, blends (all to the first bone) and indices.
inline void MakeModelBuffers(const UgcModelFile *file, void **positionBuffer, void **packedBuffer, void **blendBuffer, void **indexBuffer)
{
	const unsigned int count = file->vertexCount;
	float(*positions)[3] = new float[count][3];
	unsigned int(*packed)[4] = new unsigned int[count][4];
	for (unsigned int i = 0; i < count; i++)
	{
		const UgcModelVertex *vertex = &file->vertices[i];
		memcpy(positions[i], vertex->position, sizeof(positions[i]));
		memcpy(packed[i], vertex->packed, sizeof(packed[i]));
		packed[i][3] |= vertex->binormalSign >= 0.0f ? 0xC0000000 : 0;
	}
	MakeModelBuffer(positionBuffer, positions, count * 12, D3D11_BIND_VERTEX_BUFFER);
	MakeModelBuffer(packedBuffer, packed, count * 16, D3D11_BIND_VERTEX_BUFFER);
	unsigned char *blends = (unsigned char *)malloc(count * 12ull);
	memset(blends, 0, count * 12ull);
	for (unsigned int i = 0; i < count; i++)
		blends[i * 12ull] = 0xFF;
	MakeModelBuffer(blendBuffer, blends, count * 12, D3D11_BIND_VERTEX_BUFFER);
	free(blends);
	unsigned short *indices = (unsigned short *)malloc(count * 2ull);
	for (unsigned int i = 0; i < count; i++)
		indices[i] = (unsigned short)i;
	MakeModelBuffer(indexBuffer, indices, count * 2, D3D11_BIND_INDEX_BUFFER);
	free(indices);
	delete[] packed;
	delete[] positions;
}

inline char *ModelMesh(char *model)
{
	return *(char **)(*(char **)(model + MODEL_LOD) + LOD_BUFFERS);
}

// The model's bounds and its first surface's counts
inline void SetModelCounts(char *model, const UgcModelFile *file)
{
	const unsigned int count = file->vertexCount;
	memcpy(model + MODEL_BOUNDS, file->bounds, sizeof(file->bounds));
	char *surface = *(char **)(*(char **)(model + MODEL_LOD) + LOD_SURFACE);
	*(unsigned short *)(surface + 4) = (unsigned short)count;
	*(unsigned short *)(surface + 6) = (unsigned short)((unsigned short)count / 3u);
	char *mesh = ModelMesh(model);
	*(unsigned int *)(mesh + 4) = count;
	*(unsigned int *)(mesh + 0xC) = count;
}

// The first material of the model takes the textures, its first level of detail the mesh.
template <typename Device>
inline void LoadUgcModel(char *model, const UgcModelFile *file, unsigned long long size)  // 14241BB40
{
	if (!model || !file || size < 0x20 || file->magic != UGC_MODEL_MAGIC || file->version != UGC_MODEL_VERSION)
		return;
	const unsigned char *at = (const unsigned char *)(file->vertices + file->vertexCount);
	void *views[UGC_MODEL_TEXTURES];
	for (int i = 0; i < UGC_MODEL_TEXTURES; i++)
	{
		const unsigned int width = ((const unsigned int *)at)[0], height = ((const unsigned int *)at)[1];
		at += 8;
		views[i] = Device::ModelTexture(at, width, height);
		at += width * height * 4;
	}
	SetModelCounts(model, file);
	char *mesh = ModelMesh(model);
	MakeModelBuffers(file, (void **)(mesh + MESH_POSITIONS), (void **)(mesh + MESH_PACKED), (void **)(mesh + MESH_BLENDS),
		(void **)(mesh + MESH_INDICES));
	for (int i = 0; i < UGC_MODEL_TEXTURES; i++)
	{
		const char *material = **(const char *const *const *)(*(const char *const *)(model + MODEL_MATERIALS) + 8);
		GfxImage *images = **(GfxImage *const *const *)(material + MATERIAL_IMAGES);
		images[i].texture = views[UGC_MODEL_TEXTURES - 1 - i];
	}
}
}
