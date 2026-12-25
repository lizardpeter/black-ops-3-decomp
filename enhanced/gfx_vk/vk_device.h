// gfx_vk/vk_device.h: the Vulkan device under the renderer: instance, device, memory, frames, the swap chain, and the
// objects the engine's resources become. docs/vulkan.md has the design; this is only what the code needs to share.
#pragma once

#include "vk_api.h"
#include "vk_latency.h"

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
	GFXVK_PRESENTS = 8,                  // the last ones, for GfxVk_WaitForDisplay
	GFXVK_EXCLUSIVE_RETRY = 100,         // presents between two tries to get the monitor back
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

// `optional`: that there is none like this is no error.
bool GfxVkMemory_Alloc(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out, bool optional = false);
// How much of the GPU's memory what the CPU writes for each frame may take: an eighth where the CPU reaches all of it, else none.
VkDeviceSize GfxVkMemory_UploadRoom(const VkPhysicalDeviceMemoryProperties *memory);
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

// Where a buffer lives. All but the first can be written by the CPU, and are mapped for as long as they live.
enum GfxVkMemoryKind : u32
{
	GFXVK_MEMORY_GPU,              // the GPU's own memory
	GFXVK_MEMORY_UPLOAD,           // written by the CPU, never read by it: the GPU's own memory where the CPU can reach all of it
	                               // (Resizable BAR; P0107), else the computer's
	GFXVK_MEMORY_STAGING,          // the computer's: what the GPU copies from once
	GFXVK_MEMORY_SHARED,           // the computer's, in the CPU's caches: what both look at
};
bool GfxVkBuffer_Create(GfxVkBuffer *buffer, VkDeviceSize size, VkBufferUsageFlags usage, GfxVkMemoryKind kind);
void GfxVkBuffer_Destroy(GfxVkBuffer *buffer);       // deferred until the GPU is done with it
// A view of a buffer as texels: the buffer needs a texel-buffer usage, and the caller destroys the view after the GPU is
// done with it.
VkBufferView GfxVkBuffer_CreateView(GfxVkBuffer *buffer, VkFormat format, VkDeviceSize offset, VkDeviceSize range);
bool GfxVkImage_Create(GfxVkImage *image, const GfxVkImageParms *parms);
void GfxVkImage_Destroy(GfxVkImage *image);          // deferred likewise
VkImageView GfxVkImage_CreateView(GfxVkImage *image, VkImageViewType type, u32 firstMip, u32 mipCount,
	u32 firstLayer, u32 layerCount);
void GfxVkImage_Transition(VkCommandBuffer cmd, GfxVkImage *image, VkImageLayout layout);
// Copies mip levels of the first slices between images already in the transfer layouts.
void GfxVkImage_RecordLevels(VkCommandBuffer cmd, GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count,
	u32 sliceCount = 1, u32 toSlice = 0);
VkSampler GfxVkSampler_Create(const VkSamplerCreateInfo *info);
void GfxVkQueries_Destroy(VkQueryPool queries);                                // deferred likewise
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
bool GfxVkImage_LoadLevels(GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count, u32 toSlice = 0);
// The same for parts of any slices and levels.
bool GfxVkImage_LoadParts(GfxVkImage *to, GfxVkImage *from, u32 count, const VkImageCopy *parts);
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

// A descriptor set for the frame being recorded, on the thread that records. The frame gets another pool when one is full.
bool GfxVkDescriptors_Alloc(VkDescriptorSetLayout layout, VkDescriptorSet *out);

// ---- frames and the device -------------------------------------------------------------------------------------
struct GfxVkRetired
{
	VkBuffer buffer;
	VkImage image;
	VkImageView view;
	VkBufferView bufferView;
	VkQueryPool queries;
	GfxVkAllocation allocation;
};

struct GfxVkFrame
{
	VkCommandPool pool;
	VkCommandBuffer *parts;        // a frame's commands, in as many pieces as it was sent to the GPU in
	u32 partCount, partCapacity;
	VkCommandBuffer cmd;           // the one being recorded
	u64 done;                      // what the GPU's count of finished parts is once it is through the frame, 0 for none
	VkDescriptorPool *descriptorPools;  // as many as the busiest frame took
	u32 descriptorPoolCount, descriptorPool;  // and the one being filled
	GfxVkBuffer upload[GFXVK_MAX_UPLOAD_CHUNKS];
	u32 uploadChunk;               // the one being filled
	VkDeviceSize uploadUsed;       // of it
	GfxVkRetired *retired;
	u32 retiredCount, retiredCapacity;
};

// How far the GPU has got: a count it raises with every submission of one kind.
struct GfxVkTimeline
{
	VkSemaphore semaphore;
	volatile u64 submitted;        // the count once everything sent is done
	volatile u64 reached;          // the count when last asked
};

struct GfxVkPresent
{
	u64 id;                        // counted up from 1 over all swap chains
	u64 number;                    // what the driver knows it by (vk_latency.h)
	u64 point;                     // the GPU has drawn it once it is past this
};

struct GfxVkSwapChain
{
	VkSurfaceKHR surface;
	VkSwapchainKHR swapchain;
	VkSurfaceFormatKHR format;
	VkPresentModeKHR presentMode;
	VkExtent2D extent;
	bool sizedByUs;                // the window doesn't say how large its images must be
	bool vsync;
	bool stale;                    // the window changed: make it again before the next present
	void *fullscreenMonitor;       // made to have this monitor to itself, null for a window like any other
	bool controlsMonitor;          // the driver lets it
	bool exclusive;                // and it has it
	u32 presentsWithout;           // since that was last asked for
	GfxVkPresent presents[GFXVK_PRESENTS];  // what this swap chain was given last, by id
	volatile u64 presented;        // the last one's id, 0 before the first
	u32 imageCount;
	GfxVkImage images[GFXVK_MAX_SWAP_IMAGES];
	VkSemaphore acquired[GFXVK_FRAMES];
	// One per swap chain image, not per frame: the presentation engine can hold a present's semaphore until that
	// image is acquired again, which is not when the frame slot comes round.
	VkSemaphore rendered[GFXVK_MAX_SWAP_IMAGES];
};

struct GfxVkInitParms
{
	bool presents;                // a window will be attached (the renderer's own tests draw off screen)
	bool validation;              // ask for the Khronos validation layer when it is installed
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
	bool presentWait;             // VK_KHR_present_wait: it says when a picture is on screen
	bool memoryBudget;            // VK_EXT_memory_budget likewise
	bool bufferAddresses;         // shaders can be given a buffer's address
	VkDeviceSize uploadRoom;      // how much of the GPU's memory uploads may take, 0 without Resizable BAR
	VkFormat depth24Stencil8;     // the GPU's format for it: AMD's have no 24-bit depth, and use 32 bits
	GfxVkFrame frames[GFXVK_FRAMES];
	u32 frame;                    // the frame being recorded
	u64 frameNumber;
	volatile bool recording;      // a frame is
	u32 recordingThread;          // the thread that began it
	GfxVkTimeline frameTimeline, loadTimeline;
	bool canBeExclusive;          // VK_EXT_full_screen_exclusive
	void *volatile monitorWanted;  // the monitor the window is to have to itself, or null (GfxVk_SetFullscreen)
	bool lost;                    // the GPU is gone (removed, reset or hung): nothing works any more
	GfxVkSwapChain swap;
	GfxVkLatency latency;
	VkSampler nullSampler;         // for an empty sampler slot: samplers have no null descriptor
	VkDescriptorSetLayout emptySetLayout;
	VkPipelineCache pipelineCache;  // the driver's compiled pipelines (disk_cache.h), or null
	volatile u32 pipelinesMade;   // so far, of every kind
	char error[256];              // why the last call that failed did
};

extern GfxVkContext gfxVk;

bool GfxVk_Init(const GfxVkInitParms *parms);
void GfxVk_Shutdown();
// The window frames are shown in. The engine makes its device before the window.
bool GfxVk_AttachWindow(void *window);
void GfxVk_DetachWindow();           // before the window is destroyed
// Exclusive fullscreen: the window, which has to cover the monitor (an HMONITOR), is to have it to itself; with null, no longer.
// From any thread; the swap chain follows at the next present. Where the driver can't or won't, frames are shown as in any
// other window, and it is asked again now and then.
void GfxVk_SetFullscreen(void *monitor);

// Starts recording a frame: waits for the GPU to finish the one recorded GFXVK_FRAMES ago, frees what that frame
// retired, and returns the command buffer.
VkCommandBuffer GfxVk_BeginFrame();
// Sends what the frame has recorded so far to the GPU and returns the command buffer for the rest of it.
VkCommandBuffer GfxVk_SubmitPart();
// Sends the rest of the frame. With an image, then copies it to the window (scaled when their sizes differ) and presents.
// The image for it is only asked of the window here, after the GPU has the frame's work, so a wait for the display holds up
// nothing. A window that can't be drawn to (minimised) is no error: nothing is presented. V-Sync off presents at once,
// tearing allowed.
bool GfxVk_EndFrame(GfxVkImage *present = nullptr, bool vsync = false);
bool GfxVk_LastPresented();          // whether that showed anything

// Waits until no more than `ahead` pictures are on their way to the screen, so that a frame begun after it isn't drawn long before it
// can be seen. With V-Sync that is when they are shown; without it, or on a driver that can't say, when the GPU has drawn them. From any
// thread. False when it took longer than the timeout, in milliseconds; those pictures aren't waited for again.
bool GfxVk_WaitForDisplay(u32 ahead, u32 timeout);

// A point in the GPU's work: after everything recorded up to now. From any thread.
u64 GfxVk_Point();
bool GfxVk_PointReached(u64 point);  // whether the GPU is past it; asks only once it has been sent
bool GfxVk_PointSent(u64 point);
void GfxVk_WaitForPoint(u64 point);  // one that has been sent
void GfxVk_SetError(const char *what, int result);
