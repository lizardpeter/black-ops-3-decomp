// gfx_vk/vk_device.h: the Vulkan device under the renderer: instance, device, memory, frames, the swap chain, and the
// objects the engine's resources become. docs/vulkan.md has the design; this is only what the code needs to share.
#pragma once

#include "vk_api.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

enum
{
	GFXVK_FRAMES = 2,                    // frames the CPU may be ahead of the GPU: one being recorded, one in flight
	GFXVK_MEMORY_BLOCK = 64 << 20,       // device memory is taken from the driver in blocks of this size
	GFXVK_MAX_BLOCKS = 512,
	GFXVK_UPLOAD_CHUNK = 32 << 20,       // per frame: constants and dynamic vertex data, in as many of these as it takes
	GFXVK_MAX_UPLOAD_CHUNKS = 32,
	GFXVK_LOADS = 4,                     // batches of resources' first contents on their way to the GPU
	GFXVK_MAX_COLOR_TARGETS = 8,
	GFXVK_MAX_SWAP_IMAGES = 8,
};

// ---- memory ------------------------------------------------------------------------------------------------
struct GfxVkAllocation
{
	VkDeviceMemory memory;
	VkDeviceSize offset;
	VkDeviceSize size;
	void *mapped;      // for host-visible memory: the address of `offset`
	u32 block;         // index + 1 of the block it was cut from
};

bool GfxVkMemory_Alloc(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out);
void GfxVkMemory_Free(GfxVkAllocation *allocation);
u64 GfxVkMemory_BytesInUse();
u64 GfxVkMemory_BytesReserved();

// ---- resources ---------------------------------------------------------------------------------------------
struct GfxVkBuffer
{
	VkBuffer buffer;
	VkDeviceSize size;
	VkBufferUsageFlags usage;
	GfxVkAllocation allocation;
};

struct GfxVkImage
{
	VkImage image;
	VkImageView view;              // the whole image, as shaders sample it
	VkFormat format;
	VkExtent3D extent;
	u32 mipLevels;
	u32 arrayLayers;
	VkSampleCountFlagBits samples;
	VkImageAspectFlags aspect;
	VkImageUsageFlags usage;
	VkImageLayout layout;          // what the whole image is in, as of the commands recorded so far
	GfxVkAllocation allocation;
	bool ownsImage;                // false for swap chain images
};

struct GfxVkImageParms
{
	VkFormat format;
	u32 width, height, depth;      // depth > 1: a 3D image
	u32 mipLevels, arrayLayers;
	VkSampleCountFlagBits samples;
	VkImageUsageFlags usage;
	bool cube;
	bool volume;                   // a 3D image even when it is one texel deep
	bool mutableFormat;            // its views can have other formats of the same size...
	const VkFormat *viewFormats;   // ...these, when they are known: the driver can keep the image compressed
	u32 viewFormatCount;
};

// What a shader slot holds: an image, or a range of a buffer (the engine's GfxTexture and GfxBuffer each carry one).
struct GfxVkView
{
	GfxVkImage *image;
	VkImageView imageView;
	GfxVkBuffer *buffer;
	VkDeviceSize offset, range;
	VkBufferView bufferView;       // a buffer the shader reads as texels of a format
	GfxVkBuffer *counter;          // a read-write structured buffer's hidden counter (Direct3D's append and consume)
};

bool GfxVkBuffer_Create(GfxVkBuffer *buffer, VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
void GfxVkBuffer_Destroy(GfxVkBuffer *buffer);       // deferred until the GPU is done with it
// A view of a buffer as texels: the buffer needs a texel-buffer usage, and the caller destroys the view after the GPU is
// done with it.
VkBufferView GfxVkBuffer_CreateView(GfxVkBuffer *buffer, VkFormat format, VkDeviceSize offset, VkDeviceSize range);
bool GfxVkImage_Create(GfxVkImage *image, const GfxVkImageParms *parms);
void GfxVkImage_Destroy(GfxVkImage *image);          // deferred likewise
VkImageView GfxVkImage_CreateView(GfxVkImage *image, VkImageViewType type, u32 firstMip, u32 mipCount,
	u32 firstLayer, u32 layerCount);
void GfxVkImage_Transition(VkCommandBuffer cmd, GfxVkImage *image, VkImageLayout layout);
// Copies mip levels of the first slice between images already in the transfer layouts.
void GfxVkImage_RecordLevels(VkCommandBuffer cmd, GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count);
VkSampler GfxVkSampler_Create(const VkSamplerCreateInfo *info);
void GfxVkViews_Destroy(VkImageView imageView, VkBufferView bufferView);  // deferred likewise; either may be null

// A new resource's first contents. From any thread, at any time, in a frame or not: the copies go to the GPU in batches of
// their own, ahead of the next frame's work. Pixels are given per mip level of each slice, slice by slice.
struct GfxVkPixels
{
	const void *data;
	u32 rowPitch;                  // bytes from one row (of blocks, for compressed formats) to the next
	u32 slicePitch;                // 3D images: from one depth slice to the next
};
// Without data the resource is zeroed, which Direct3D's drivers do: our memory is used again and has old contents.
bool GfxVkBuffer_Load(GfxVkBuffer *buffer, const void *data, VkDeviceSize size);
bool GfxVkImage_Load(GfxVkImage *image, const GfxVkPixels *pixels);  // leaves the image as shaders read it
// Copies mip levels of the first slice between images that only shaders read, in the same batches: both keep the layout they
// are read in, so the frame being recorded doesn't notice.
bool GfxVkImage_LoadLevels(GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count);
VkImageLayout GfxVkImage_ReadLayout(const GfxVkImage *image);  // the layout shaders sample it in
bool GfxVk_FlushLoads();             // sends what is waiting; GfxVk_EndFrame does it too

// ---- the per-frame upload ring --------------------------------------------------------------------------------
struct GfxVkUpload
{
	VkBuffer buffer;
	VkDeviceSize offset;
	void *data;
};

// Space in the frame being recorded, valid until that frame is recorded again, from any thread. The frame gets another
// chunk when it runs out; false only when memory does.
bool GfxVkUpload_Alloc(VkDeviceSize size, VkDeviceSize alignment, GfxVkUpload *out);

// ---- frames and the device -------------------------------------------------------------------------------------
struct GfxVkRetired
{
	VkBuffer buffer;
	VkImage image;
	VkImageView view;
	VkBufferView bufferView;
	GfxVkAllocation allocation;
};

struct GfxVkFrame
{
	VkCommandPool pool;
	VkCommandBuffer cmd;
	VkFence fence;
	VkDescriptorPool descriptors;
	GfxVkBuffer upload[GFXVK_MAX_UPLOAD_CHUNKS];
	u32 uploadChunk;               // the one being filled
	VkDeviceSize uploadUsed;       // of it
	GfxVkRetired *retired;
	u32 retiredCount, retiredCapacity;
	bool submitted;
};

struct GfxVkSwapChain
{
	VkSurfaceKHR surface;
	VkSwapchainKHR swapchain;
	VkSurfaceFormatKHR format;
	VkPresentModeKHR presentMode;
	VkExtent2D extent;
	u32 imageCount;
	u32 current;
	GfxVkImage images[GFXVK_MAX_SWAP_IMAGES];
	VkSemaphore acquired[GFXVK_FRAMES];
	// One per swap chain image, not per frame: the presentation engine can hold a present's semaphore until that
	// image is acquired again, which is not when the frame slot comes round.
	VkSemaphore rendered[GFXVK_MAX_SWAP_IMAGES];
};

struct GfxVkInitParms
{
	void *window;                 // null: no surface, no swap chain (the renderer's own tests draw off screen)
	const char *surfaceExtension; // overrides the platform's (tests: VK_EXT_headless_surface), or null
	u32 width, height;
	bool validation;              // ask for the Khronos validation layer when it is installed
	bool vsync;                   // false (the default the game uses): present immediately, tearing allowed
};

struct GfxVkContext
{
	VkInstance instance;
	VkPhysicalDevice gpu;
	VkDevice device;
	VkQueue queue;
	u32 queueFamily;
	VkPhysicalDeviceProperties properties;
	VkPhysicalDeviceMemoryProperties memory;
	VkPhysicalDeviceFeatures enabled;
	bool lowLatency2;             // VK_NV_low_latency2 (Reflex) is there to use
	bool memoryBudget;            // VK_EXT_memory_budget likewise
	VkFormat depth24Stencil8;     // the GPU's format for it: AMD's have no 24-bit depth, and use 32 bits
	GfxVkFrame frames[GFXVK_FRAMES];
	u32 frame;                    // the frame being recorded
	u64 frameNumber;
	GfxVkSwapChain swap;
	bool hasSwapChain;
	VkSampler nullSampler;         // for an empty sampler slot: samplers have no null descriptor
	VkDescriptorSetLayout emptySetLayout;
	char error[256];              // why the last call that failed did
};

extern GfxVkContext gfxVk;

bool GfxVk_Init(const GfxVkInitParms *parms);
void GfxVk_Shutdown();
// Starts recording a frame: waits for the GPU to finish the one recorded GFXVK_FRAMES ago, frees what that frame
// retired, and returns the command buffer. With a swap chain, also acquires the image to present.
VkCommandBuffer GfxVk_BeginFrame();
// Submits the frame; with a swap chain, presents it.
bool GfxVk_EndFrame();
bool GfxVk_ResizeSwapChain(u32 width, u32 height, bool vsync);
GfxVkImage *GfxVk_BackBuffer();
void GfxVk_SetError(const char *what, int result);
