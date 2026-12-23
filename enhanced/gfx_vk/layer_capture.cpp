// Pictures going in and out of the renderer outside its own drawing, on Vulkan: the functions of r_capture.cpp (layer.h); and two
// that ask the device for little: applying the settings (r_settings.cpp) and the glass renderer (glass_renderer.cpp). Their
// bodies are the original's (gfx_d3d/r_capture_bodies.h), but for the screenshot's, which was nearly all Direct3D.
//
// A picture comes back from the GPU in a GfxReadBackObject. The thread that records copies to it and sends the copy off at once,
// so that any thread can wait for it.

#include "layer.h"

#include <stdlib.h>
#include <string.h>

#include "gfx_d3d/r_capture_bodies.h"
#include "gfx_d3d/r_rendercmds.h"
#include "gfx_d3d/r_settings_bodies.h"
#include "gfx_format.h"
#include "glass/glass_renderer_bodies.h"

namespace gfxvk
{
enum
{
	TEXTURE_MAX_SIZE = 16384,              // Direct3D 11's own limit
};

static void BufferBarrier(VkCommandBuffer cmd, const GfxVkBuffer *buffer, VkPipelineStageFlags2 stage, VkAccessFlags2 access)
{
	VkBufferMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	barrier.dstStageMask = stage;
	barrier.dstAccessMask = access;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.buffer = buffer->buffer;
	barrier.size = VK_WHOLE_SIZE;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.bufferMemoryBarrierCount = 1;
	dependency.pBufferMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(cmd, &dependency);
}

// On the thread that records. As Direct3D, nothing is copied when the two aren't alike.
static bool CopyBack(GfxReadBackObject *to, GfxTextureObject *texture)
{
	GfxContext *context = GfxObject_As<GfxContext>(dx_context);
	if (!context || !to || !texture)
		return false;
	GfxVkImage *image = &texture->image;
	if (image->extent.width != to->width || image->extent.height != to->height || GfxVkFormat_Block(image->format).bytes != 4)
		return false;
	context->device.EndPass();
	BufferBarrier(context->device.Commands(), &to->buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	context->device.CopyImageToBuffer(image, &to->buffer);
	BufferBarrier(context->device.Commands(), &to->buffer, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
	const u64 point = GfxVk_Point();
	context->Submit();
	__atomic_store_n(&to->point, point, __ATOMIC_RELEASE);
	return true;
}

// Waits for the last copy; null when the GPU is gone.
static const u8 *Pixels(GfxReadBackObject *object)
{
	if (!object)
		return nullptr;
	GfxVk_WaitForPoint(__atomic_load_n(&object->point, __ATOMIC_ACQUIRE));
	return gfxVk.lost ? nullptr : (const u8 *)object->buffer.allocation.mapped;
}

// Called with the lock the reader holds while it reads (backend::FinishFrame).
void CopyCapture(void *targetView)
{
	GfxTargetObject *target = GfxObject_As<GfxTargetObject>(targetView);
	CopyBack(GfxObject_As<GfxReadBackObject>(unk_14D818670), target ? target->texture : nullptr);
}

static void *PictureView(const void *pixels, u32 width, u32 height, int format)
{
	if (!width || !height || width > TEXTURE_MAX_SIZE || height > TEXTURE_MAX_SIZE)
		return nullptr;
	void *view = nullptr;
	gfxvk::sub_141DEBAB0(&view, pixels, (int)width, (int)height, (int)(width * 4), format);
	return view;
}

struct VulkanCapture
{
	enum { CAPTURE_CAN_FAIL = 1 };
	// By the size it has. The original goes by the size asked for last, and can keep one that doesn't fit (B0139).
	static bool CaptureFits(int width, int height)
	{
		const GfxReadBackObject *object = GfxObject_As<GfxReadBackObject>(unk_14D818670);
		return object && object->width == (u32)width && object->height == (u32)height;
	}
	static void MakeCapture(int width, int height)
	{
		unk_14D818670 = GfxReadBackObject_Create((u32)width, (u32)height);
	}
	static const unsigned char *MapCapture(unsigned int *rowPitch)
	{
		GfxReadBackObject *object = GfxObject_As<GfxReadBackObject>(unk_14D818670);
		*rowPitch = object ? object->rowPitch : 0;
		return Pixels(object);
	}
	static void UnmapCapture()
	{
	}

	// Plain memory, with room for the file's rows also when an image of another size is used again.
	static unsigned char *MapThumbnail(GfxCodeImage *image, int width, int *rowPitch)
	{
		const int columns = width > image->image.width ? width : image->image.width;
		*rowPitch = columns * 4;
		const size_t size = (size_t)columns * 4 * image->image.height;
		unk_1490FFE90 = malloc(size);
		if (unk_1490FFE90)
			memset(unk_1490FFE90, 0, size);
		return (unsigned char *)unk_1490FFE90;
	}
	// Goes to the GPU ahead of the frame, from whichever thread: nothing but shaders uses these images.
	static void FinishThumbnail(GfxCodeImage *image, int rowPitch)
	{
		GfxViewObject *view = GfxObject_As<GfxViewObject>(image->image.texture);
		GfxTextureObject *texture = view ? (GfxTextureObject *)GfxObject_Check(view->resource, GFXOBJ_TEXTURE) : nullptr;
		if (texture && unk_1490FFE90)
		{
			const GfxVkPixels pixels = {unk_1490FFE90, (u32)rowPitch, 0};
			GfxVkImage_Load(&texture->image, &pixels);
		}
		free(unk_1490FFE90);
		unk_1490FFE90 = nullptr;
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

bool sub_1426848D0(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48)
{
	ScopedCriticalSection lock;  // the render thread may be copying to the old one
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	const bool ready = capture::Begin<VulkanCapture>(width, height, unknown08, unknown0C, unknown34, unknown38, unknown48);
	ScopedCriticalSection_Destruct(&lock);
	return ready;
}

void sub_142685220(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	void *, char filtered)
{
	capture::Read<VulkanCapture>(out, width, height, x, y, regionWidth, regionHeight, tileX, tileY, filtered);
}

// The back buffer is an image of our own that keeps the last frame. The screenshot commands run on the main thread; once the render
// thread has finished its frame, nobody else records. What the back buffer doesn't cover stays as it is.
bool sub_141DE80C0(int, int, int width, int height, int, unsigned char *out)
{
	R_SyncRenderThread();
	GfxTextureObject *backBuffer = GfxObject_As<GfxTextureObject>(dx_backBuffer);
	if (!backBuffer)
		return false;
	GfxReadBackObject *copy = GfxReadBackObject_Create(backBuffer->image.extent.width, backBuffer->image.extent.height);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	const bool copied = CopyBack(copy, backBuffer);
	ScopedCriticalSection_Destruct(&lock);
	const u8 *pixels = copied ? Pixels(copy) : nullptr;
	for (u32 row = 0; pixels && (int)row < height && row < copy->height; row++)
		capture::ToBgr(out + (size_t)row * (u32)width * 3, pixels + (size_t)row * copy->rowPitch, 0, width < (int)copy->width ? width : (int)copy->width, 1);
	GfxObject_Release(copy);
	return pixels != nullptr;
}

void sub_1423771C0(void *, GfxThumbnail *thumbnail)
{
	capture::LoadThumbnail<VulkanCapture>(thumbnail);
}

void *Gfx_LoadTextureFromPng(const char *path)
{
	return capture::TextureFromPicture<VulkanCapture>(path);
}

// ---- r_settings.cpp --------------------------------------------------------------------------------------------
// What was let go of is freed by the frames as they come round. The number of frames DXGI may queue has no counterpart: the device
// has no IDXGIDevice1, and the original then leaves it.
struct VulkanSettings
{
	static void Flush()
	{
	}
};

bool sub_141DCC390()
{
	return settings::Apply<VulkanSettings>();
}

// ---- a model file --------------------------------------------------------------------------------------------------
// Whether a model file holds all that it says it does. The original doesn't look (B0136).
static bool IsWhole(const UgcModelFile *file, unsigned long long size)
{
	unsigned long long at = offsetof(UgcModelFile, vertices);
	if (size < at)
		return false;
	at += file->vertexCount * (unsigned long long)sizeof(UgcModelVertex);
	for (int i = 0; i < capture::UGC_MODEL_TEXTURES; i++)
	{
		if (size < at + 8)
			return false;
		u32 extent[2];
		memcpy(extent, (const char *)file + at, sizeof(extent));
		if (extent[0] > TEXTURE_MAX_SIZE || extent[1] > TEXTURE_MAX_SIZE)
			return false;
		at += 8 + (unsigned long long)extent[0] * extent[1] * 4;
	}
	return size >= at;
}

void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size)
{
	if (file && IsWhole(file, size))
		capture::LoadUgcModel<VulkanCapture>(model, file, size);
}

// ---- glass_renderer.cpp -----------------------------------------------------------------------------------------------
struct VulkanGlass
{
	static void CreateStructuredView(void *buffer, unsigned int, void **view)
	{
		GfxBufferObject *object = GfxObject_As<GfxBufferObject>(buffer);
		*view = object ? GfxViewObject_CreateBuffer(object, VK_FORMAT_UNDEFINED, 0, object->size, false) : nullptr;
	}
};

void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses)
{
	return glass::Construct<VulkanGlass>(self, glasses);
}
}
