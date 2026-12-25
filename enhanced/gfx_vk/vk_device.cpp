// The Vulkan device: start-up, device memory, frames and the swap chain (vk_device.h, docs/vulkan.md).

#include <string.h>

#include "vk_device.h"
#include "vk_latch.h"
#include "gfx_format.h"
#include "vk_platform.h"

GfxVkContext gfxVk;

// ---- small things ------------------------------------------------------------------------------------------
void GfxVk_SetError(const char *what, int result)
{
	char *out = gfxVk.error;
	char *end = gfxVk.error + sizeof(gfxVk.error) - 16;
	while (*what && out < end)
		*out++ = *what++;
	if (result)
	{
		*out++ = ' ';
		*out++ = '(';
		unsigned int value = (unsigned int)(result < 0 ? -result : result);
		if (result < 0)
			*out++ = '-';
		char digits[12];
		int count = 0;
		do
		{
			digits[count++] = (char)('0' + value % 10);
			value /= 10;
		} while (value);
		while (count)
			*out++ = digits[--count];
		*out++ = ')';
	}
	*out = 0;
	GfxVkPlatform_Log(gfxVk.error);
}

static bool Fail(const char *what, int result = 0)
{
	GfxVk_SetError(what, result);
	return false;
}

static bool HasName(const char *name, const VkExtensionProperties *list, u32 count)
{
	for (u32 i = 0; i < count; i++)
		if (!strcmp(list[i].extensionName, name))
			return true;
	return false;
}

// ---- device memory -----------------------------------------------------------------------------------------
// Memory comes from the driver in large blocks, one list of free ranges per block, first fit. An allocation larger
// than a block gets a block of its own. A block whose last allocation is freed goes back to the driver.
struct MemoryRange
{
	VkDeviceSize offset, size;
};

struct MemoryBlock
{
	VkDeviceMemory memory;
	VkDeviceSize size;
	u32 type;
	void *mapped;
	MemoryRange *free;
	u32 freeCount, freeCapacity;
	u32 live;
};

static MemoryBlock s_blocks[GFXVK_MAX_BLOCKS];
static GfxVkLock s_memoryLock;
static u64 s_bytesInUse, s_bytesReserved;

static VkDeviceSize AlignUp(VkDeviceSize value, VkDeviceSize alignment)
{
	return (value + alignment - 1) / alignment * alignment;
}

static bool AddFree(MemoryBlock *block, VkDeviceSize offset, VkDeviceSize size)
{
	// keep the list sorted by offset and merge with the neighbours
	u32 at = 0;
	while (at < block->freeCount && block->free[at].offset < offset)
		at++;
	if (at > 0 && block->free[at - 1].offset + block->free[at - 1].size == offset)
	{
		block->free[at - 1].size += size;
		if (at < block->freeCount && block->free[at].offset == offset + size)
		{
			block->free[at - 1].size += block->free[at].size;
			memmove(&block->free[at], &block->free[at + 1], (block->freeCount - at - 1) * sizeof(MemoryRange));
			block->freeCount--;
		}
		return true;
	}
	if (at < block->freeCount && block->free[at].offset == offset + size)
	{
		block->free[at].offset = offset;
		block->free[at].size += size;
		return true;
	}
	if (block->freeCount == block->freeCapacity)
	{
		u32 capacity = block->freeCapacity ? block->freeCapacity * 2 : 16;
		MemoryRange *grown = (MemoryRange *)GfxVkPlatform_Realloc(block->free, capacity * sizeof(MemoryRange));
		if (!grown)
			return false;
		block->free = grown;
		block->freeCapacity = capacity;
	}
	memmove(&block->free[at + 1], &block->free[at], (block->freeCount - at) * sizeof(MemoryRange));
	block->free[at].offset = offset;
	block->free[at].size = size;
	block->freeCount++;
	return true;
}

static bool TakeFromBlock(MemoryBlock *block, u32 index, VkDeviceSize size, VkDeviceSize alignment,
	GfxVkAllocation *out)
{
	for (u32 i = 0; i < block->freeCount; i++)
	{
		MemoryRange range = block->free[i];
		VkDeviceSize start = AlignUp(range.offset, alignment);
		if (start + size > range.offset + range.size)
			continue;
		// the range becomes what is left before and after
		memmove(&block->free[i], &block->free[i + 1], (block->freeCount - i - 1) * sizeof(MemoryRange));
		block->freeCount--;
		if (start > range.offset && !AddFree(block, range.offset, start - range.offset))
			return false;
		VkDeviceSize end = start + size;
		if (end < range.offset + range.size && !AddFree(block, end, range.offset + range.size - end))
			return false;
		block->live++;
		out->memory = block->memory;
		out->offset = start;
		out->size = size;
		out->mapped = block->mapped ? (char *)block->mapped + start : nullptr;
		out->block = index + 1;
		s_bytesInUse += size;
		return true;
	}
	return false;
}

// P0107: Resizable BAR. The CPU can always write to a 256 MB window of a graphics card's memory; with Resizable BAR (or on a
// GPU that shares the computer's) to all of it. Then what is written for every frame goes straight there, instead of the
// GPU fetching it over the bus while it draws. The small window stays the driver's.
static const VkMemoryPropertyFlags UPLOAD_MEMORY = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
	| VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
static VkDeviceSize s_uploadReserved;  // in such memory

static bool IsUploadMemory(u32 type)
{
	return gfxVk.uploadRoom && (gfxVk.memory.memoryTypes[type].propertyFlags & UPLOAD_MEMORY) == UPLOAD_MEMORY;
}

VkDeviceSize GfxVkMemory_UploadRoom(const VkPhysicalDeviceMemoryProperties *memory)
{
	for (u32 i = 0; i < memory->memoryTypeCount; i++)
	{
		const VkMemoryType *type = &memory->memoryTypes[i];
		const VkDeviceSize size = memory->memoryHeaps[type->heapIndex].size;
		if ((type->propertyFlags & UPLOAD_MEMORY) == UPLOAD_MEMORY && size > (VkDeviceSize)256 << 20)
			return size / 8;
	}
	return 0;
}

// `optional`: the caller has other memory to fall back on, so that there is none like this is no error.
static bool MemoryAllocLocked(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out, bool optional)
{
	u32 type = VK_MAX_MEMORY_TYPES;
	for (u32 i = 0; i < gfxVk.memory.memoryTypeCount; i++)
	{
		if ((requirements->memoryTypeBits >> i & 1)
			&& (gfxVk.memory.memoryTypes[i].propertyFlags & properties) == properties)
		{
			type = i;
			break;
		}
	}
	if (type == VK_MAX_MEMORY_TYPES)
		return optional ? false : Fail("no memory type for an allocation");
	// buffers and images share blocks, so everything keeps the granularity the device asks between the two
	VkDeviceSize alignment = requirements->alignment;
	if (alignment < gfxVk.properties.limits.bufferImageGranularity)
		alignment = gfxVk.properties.limits.bufferImageGranularity;
	VkDeviceSize size = AlignUp(requirements->size, alignment);
	u32 empty = GFXVK_MAX_BLOCKS;
	for (u32 i = 0; i < GFXVK_MAX_BLOCKS; i++)
	{
		MemoryBlock *block = &s_blocks[i];
		if (!block->memory)
		{
			if (empty == GFXVK_MAX_BLOCKS)
				empty = i;
			continue;
		}
		if (block->type == type && TakeFromBlock(block, i, size, alignment, out))
			return true;
	}
	if (empty == GFXVK_MAX_BLOCKS)
		return optional ? false : Fail("out of device memory blocks");
	MemoryBlock *block = &s_blocks[empty];
	VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
	info.allocationSize = size > GFXVK_MEMORY_BLOCK ? size : (VkDeviceSize)GFXVK_MEMORY_BLOCK;
	info.memoryTypeIndex = type;
	const bool upload = IsUploadMemory(type);
	if (upload && s_uploadReserved + info.allocationSize > gfxVk.uploadRoom && optional)
		return false;  // the rest of it is for what the game draws with
	VkMemoryAllocateFlagsInfo flags = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
	flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
	if (gfxVk.bufferAddresses)
		info.pNext = &flags;
	VkResult result = vk.AllocateMemory(gfxVk.device, &info, nullptr, &block->memory);
	if (result != VK_SUCCESS)
	{
		block->memory = VK_NULL_HANDLE;
		return optional ? false : Fail("vkAllocateMemory", result);
	}
	block->size = info.allocationSize;
	block->type = type;
	block->mapped = nullptr;
	block->freeCount = 0;
	block->live = 0;
	if (gfxVk.memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
	{
		result = vk.MapMemory(gfxVk.device, block->memory, 0, VK_WHOLE_SIZE, 0, &block->mapped);
		if (result != VK_SUCCESS)
		{
			vk.FreeMemory(gfxVk.device, block->memory, nullptr);
			block->memory = VK_NULL_HANDLE;
			return optional ? false : Fail("vkMapMemory", result);
		}
	}
	s_bytesReserved += block->size;
	if (upload)
		s_uploadReserved += block->size;
	if (!AddFree(block, 0, block->size) || !TakeFromBlock(block, empty, size, alignment, out))
		return Fail("device memory bookkeeping");
	return true;
}

bool GfxVkMemory_Alloc(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out, bool optional)
{
	Lock(&s_memoryLock);
	bool ok = MemoryAllocLocked(requirements, properties, out, optional);
	Unlock(&s_memoryLock);
	return ok;
}

void GfxVkMemory_Free(GfxVkAllocation *allocation)
{
	if (!allocation->block)
		return;
	Lock(&s_memoryLock);
	MemoryBlock *block = &s_blocks[allocation->block - 1];
	AddFree(block, allocation->offset, allocation->size);
	s_bytesInUse -= allocation->size;
	if (--block->live == 0)
	{
		vk.FreeMemory(gfxVk.device, block->memory, nullptr);  // unmaps it too
		s_bytesReserved -= block->size;
		if (IsUploadMemory(block->type))
			s_uploadReserved -= block->size;
		GfxVkPlatform_Free(block->free);
		memset(block, 0, sizeof(*block));
	}
	Unlock(&s_memoryLock);
	memset(allocation, 0, sizeof(*allocation));
}

u64 GfxVkMemory_BytesInUse()
{
	return s_bytesInUse;
}

u64 GfxVkMemory_BytesReserved()
{
	return s_bytesReserved;
}

// ---- retiring resources ------------------------------------------------------------------------------------
// A buffer or image the engine frees may still be read by commands already recorded or queued. It is put on the
// recording frame's list and destroyed when that frame slot comes round again, once the GPU is through that frame.
static GfxVkLock s_retireLock;

static void Retire(const GfxVkRetired *item)
{
	Lock(&s_retireLock);
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	if (frame->retiredCount == frame->retiredCapacity)
	{
		u32 capacity = frame->retiredCapacity ? frame->retiredCapacity * 2 : 64;
		GfxVkRetired *grown = (GfxVkRetired *)GfxVkPlatform_Realloc(frame->retired, capacity * sizeof(GfxVkRetired));
		if (!grown)
		{
			Unlock(&s_retireLock);
			Fail("out of memory retiring a resource");
			return;  // leaked rather than destroyed under the GPU
		}
		frame->retired = grown;
		frame->retiredCapacity = capacity;
	}
	frame->retired[frame->retiredCount++] = *item;
	Unlock(&s_retireLock);
}

static void DestroyRetired(GfxVkFrame *frame)
{
	Lock(&s_retireLock);  // other threads may be retiring into another frame's list, and this one was theirs a moment ago
	for (u32 i = 0; i < frame->retiredCount; i++)
	{
		GfxVkRetired *item = &frame->retired[i];
		if (item->view)
			vk.DestroyImageView(gfxVk.device, item->view, nullptr);
		if (item->bufferView)
			vk.DestroyBufferView(gfxVk.device, item->bufferView, nullptr);
		if (item->buffer)
			vk.DestroyBuffer(gfxVk.device, item->buffer, nullptr);
		if (item->image)
			vk.DestroyImage(gfxVk.device, item->image, nullptr);
		if (item->queries)
			vk.DestroyQueryPool(gfxVk.device, item->queries, nullptr);
		GfxVkMemory_Free(&item->allocation);
	}
	frame->retiredCount = 0;
	Unlock(&s_retireLock);
}

void GfxVkViews_Destroy(VkImageView imageView, VkBufferView bufferView)
{
	if (!imageView && !bufferView)
		return;
	GfxVkRetired item = {};
	item.view = imageView;
	item.bufferView = bufferView;
	Retire(&item);
}

void GfxVkQueries_Destroy(VkQueryPool queries)
{
	if (!queries)
		return;
	GfxVkRetired item = {};
	item.queries = queries;
	Retire(&item);
}

void GfxVkBuffer_Destroy(GfxVkBuffer *buffer)
{
	if (!buffer->buffer)
		return;
	GfxVkRetired item = {};
	item.buffer = buffer->buffer;
	item.allocation = buffer->allocation;
	Retire(&item);
	memset(buffer, 0, sizeof(*buffer));
}

void GfxVkImage_Destroy(GfxVkImage *image)
{
	if (!image->image)
		return;
	GfxVkRetired item = {};
	item.view = image->view;
	if (image->ownsImage)
	{
		item.image = image->image;
		item.allocation = image->allocation;
	}
	Retire(&item);
	memset(image, 0, sizeof(*image));
}

// ---- per-frame uploads -------------------------------------------------------------------------------------
static GfxVkLock s_uploadLock;

bool GfxVkUpload_Alloc(VkDeviceSize size, VkDeviceSize alignment, GfxVkUpload *out)
{
	Lock(&s_uploadLock);
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	VkDeviceSize start = AlignUp(frame->uploadUsed, alignment ? alignment : 1);
	while (!frame->upload[frame->uploadChunk].buffer || start + size > frame->upload[frame->uploadChunk].size)
	{
		if (frame->upload[frame->uploadChunk].buffer)
		{
			if (frame->uploadChunk + 1 == GFXVK_MAX_UPLOAD_CHUNKS)
			{
				Unlock(&s_uploadLock);
				return Fail("a frame with too much to upload");
			}
			frame->uploadChunk++;
			start = 0;
		}
		if (frame->upload[frame->uploadChunk].buffer)
			continue;  // from an earlier frame
		const VkBufferUsageFlags usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
			| VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
		if (!GfxVkBuffer_Create(&frame->upload[frame->uploadChunk],
			size > GFXVK_UPLOAD_CHUNK ? size : (VkDeviceSize)GFXVK_UPLOAD_CHUNK, usage, GFXVK_MEMORY_UPLOAD))
		{
			Unlock(&s_uploadLock);
			return false;
		}
	}
	const GfxVkBuffer *chunk = &frame->upload[frame->uploadChunk];
	frame->uploadUsed = start + size;
	out->buffer = chunk->buffer;
	out->offset = start;
	out->data = (char *)chunk->allocation.mapped + start;
	Unlock(&s_uploadLock);
	return true;
}

// ---- resources' first contents -----------------------------------------------------------------------------
// Direct3D takes a resource's contents when it is created. Here they are copied to host memory at once, so the caller's
// can go, and the GPU copies them into the resource in a batch submitted ahead of the next frame's commands (or at once
// when a batch grows large: loading a level makes no frames). A few batches go round.
struct LoadBatch
{
	VkCommandPool pool;
	VkCommandBuffer cmd;
	u64 done;                      // on the timeline of loads: 0 when it isn't with the GPU
	GfxVkBuffer *staging;
	u32 stagingCount, stagingCapacity;
	VkDeviceSize used;             // of the last staging buffer
	VkDeviceSize total;
};

static LoadBatch s_loads[GFXVK_LOADS];
static u32 s_load;                 // the batch being filled
static bool s_loadOpen;            // it has commands
static GfxVkLock s_loadLock;
static GfxVkLock s_queueLock;      // one thread at a time may submit

static bool CreateTimeline(GfxVkTimeline *timeline)
{
	VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
	type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
	VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	info.pNext = &type;
	const VkResult result = vk.CreateSemaphore(gfxVk.device, &info, nullptr, &timeline->semaphore);
	return result == VK_SUCCESS ? true : Fail("vkCreateSemaphore", result);
}

static void WaitFor(GfxVkTimeline *timeline, u64 value)
{
	if (!value || __atomic_load_n(&timeline->reached, __ATOMIC_ACQUIRE) >= value)
		return;
	VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
	wait.semaphoreCount = 1;
	wait.pSemaphores = &timeline->semaphore;
	const uint64_t values[1] = {value};
	wait.pValues = values;
	const VkResult result = vk.WaitSemaphores(gfxVk.device, &wait, ~0ull);
	if (result == VK_ERROR_DEVICE_LOST)
		gfxVk.lost = true;
	if (result != VK_SUCCESS)
		Fail("vkWaitSemaphores", result);
}

static bool Reached(GfxVkTimeline *timeline, u64 value)
{
	if (__atomic_load_n(&timeline->reached, __ATOMIC_ACQUIRE) >= value)
		return true;
	uint64_t reached = 0;
	const VkResult result = vk.GetSemaphoreCounterValue(gfxVk.device, timeline->semaphore, &reached);
	if (result == VK_ERROR_DEVICE_LOST)
		gfxVk.lost = true;
	if (result != VK_SUCCESS)
		return false;
	__atomic_store_n(&timeline->reached, (u64)reached, __ATOMIC_RELEASE);  // the count only grows; an older one only asks again
	return reached >= value;
}

// Sends one command buffer, which raises the timeline's count, and returns that count, or 0. Each timeline has one thread
// sending to it at a time. `wait` and `signal` are the swap chain's semaphores.
static u64 Submit(VkCommandBuffer commands, GfxVkTimeline *timeline, VkSemaphore wait = VK_NULL_HANDLE,
	VkSemaphore signal = VK_NULL_HANDLE)
{
	const u64 value = timeline->submitted + 1;
	VkCommandBufferSubmitInfo cmd = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cmd.commandBuffer = commands;
	VkSemaphoreSubmitInfo waits = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, signals[2] = {waits, waits};
	waits.semaphore = wait;
	waits.stageMask = signals[0].stageMask = signals[1].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	signals[0].semaphore = timeline->semaphore;
	signals[0].value = value;
	signals[1].semaphore = signal;
	VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	submit.waitSemaphoreInfoCount = wait ? 1 : 0;
	submit.pWaitSemaphoreInfos = &waits;
	submit.commandBufferInfoCount = 1;
	submit.pCommandBufferInfos = &cmd;
	submit.signalSemaphoreInfoCount = signal ? 2 : 1;
	submit.pSignalSemaphoreInfos = signals;
	VkLatencySubmissionPresentIdNV frame = {VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV, nullptr, gfxVk.latency.drawn};
	if (gfxVk.latency.reflex && timeline == &gfxVk.frameTimeline && frame.presentID)
		submit.pNext = &frame;
	Lock(&s_queueLock);
	const VkResult result = vk.QueueSubmit2(gfxVk.queue, 1, &submit, VK_NULL_HANDLE);
	Unlock(&s_queueLock);
	if (result != VK_SUCCESS)
	{
		gfxVk.lost |= result == VK_ERROR_DEVICE_LOST;
		Fail("vkQueueSubmit2", result);
		return 0;
	}
	__atomic_store_n(&timeline->submitted, value, __ATOMIC_RELEASE);
	return value;
}

enum
{
	LOAD_STAGING = 8 << 20,
	LOAD_BATCH_BYTES = 64 << 20,   // sent without waiting for a frame
};

static bool CreateLoads()
{
	for (LoadBatch &batch : s_loads)
	{
		memset(&batch, 0, sizeof(batch));
		VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.queueFamilyIndex = gfxVk.queueFamily;
		VkResult result = vk.CreateCommandPool(gfxVk.device, &pool, nullptr, &batch.pool);
		if (result != VK_SUCCESS)
			return Fail("vkCreateCommandPool", result);
		VkCommandBufferAllocateInfo alloc = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		alloc.commandPool = batch.pool;
		alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		alloc.commandBufferCount = 1;
		result = vk.AllocateCommandBuffers(gfxVk.device, &alloc, &batch.cmd);
		if (result != VK_SUCCESS)
			return Fail("vkAllocateCommandBuffers", result);
	}
	s_load = 0;
	s_loadOpen = false;
	return CreateTimeline(&gfxVk.loadTimeline);
}

// The GPU is done with a batch: its staging memory goes back.
static void FinishLoad(LoadBatch *batch)
{
	WaitFor(&gfxVk.loadTimeline, batch->done);
	batch->done = 0;
	for (u32 i = 0; i < batch->stagingCount; i++)
	{
		vk.DestroyBuffer(gfxVk.device, batch->staging[i].buffer, nullptr);
		GfxVkMemory_Free(&batch->staging[i].allocation);
	}
	batch->stagingCount = 0;
	batch->used = batch->total = 0;
}

static void DestroyLoads()
{
	for (LoadBatch &batch : s_loads)
	{
		FinishLoad(&batch);
		GfxVkPlatform_Free(batch.staging);
		if (batch.pool)
			vk.DestroyCommandPool(gfxVk.device, batch.pool, nullptr);
		memset(&batch, 0, sizeof(batch));
	}
}

// Under the load lock: opens the batch if need be and finds staging space in it.
static LoadBatch *LoadSpace(VkDeviceSize size, VkDeviceSize alignment, GfxVkUpload *out)
{
	LoadBatch *batch = &s_loads[s_load];
	if (!s_loadOpen)
	{
		FinishLoad(batch);
		vk.ResetCommandPool(gfxVk.device, batch->pool, 0);
		VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
		begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		vk.BeginCommandBuffer(batch->cmd, &begin);
		s_loadOpen = true;
	}
	VkDeviceSize start = AlignUp(batch->used, alignment);
	if (!batch->stagingCount || start + size > batch->staging[batch->stagingCount - 1].size)
	{
		if (batch->stagingCount == batch->stagingCapacity)
		{
			const u32 capacity = batch->stagingCapacity ? batch->stagingCapacity * 2 : 16;
			GfxVkBuffer *grown = (GfxVkBuffer *)GfxVkPlatform_Realloc(batch->staging, capacity * sizeof(GfxVkBuffer));
			if (!grown)
			{
				Fail("out of memory loading a resource");
				return nullptr;
			}
			batch->staging = grown;
			batch->stagingCapacity = capacity;
		}
		if (!GfxVkBuffer_Create(&batch->staging[batch->stagingCount],
			size > LOAD_STAGING ? size : (VkDeviceSize)LOAD_STAGING, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			GFXVK_MEMORY_STAGING))
			return nullptr;
		batch->stagingCount++;
		start = 0;
	}
	const GfxVkBuffer *staging = &batch->staging[batch->stagingCount - 1];
	batch->used = start + size;
	batch->total += size;
	out->buffer = staging->buffer;
	out->offset = start;
	out->data = (char *)staging->allocation.mapped + start;
	return batch;
}

static bool OpenLoad()
{
	GfxVkUpload none;
	return LoadSpace(0, 16, &none) != nullptr;
}

static bool SubmitLoads()
{
	if (!s_loadOpen)
		return true;
	LoadBatch *batch = &s_loads[s_load];
	// buffers have no layout to change: one barrier hands all of them over
	VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;  // copies and fills
	barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(batch->cmd, &dependency);
	VkResult result = vk.EndCommandBuffer(batch->cmd);
	if (result != VK_SUCCESS)
		return Fail("vkEndCommandBuffer", result);
	batch->done = Submit(batch->cmd, &gfxVk.loadTimeline);
	if (!batch->done)
		return false;
	s_loadOpen = false;
	s_load = (s_load + 1) % GFXVK_LOADS;
	return true;
}

bool GfxVk_FlushLoads()
{
	Lock(&s_loadLock);
	const bool ok = SubmitLoads();
	Unlock(&s_loadLock);
	return ok;
}

bool GfxVkBuffer_Load(GfxVkBuffer *buffer, const void *data, VkDeviceSize size)
{
	if (!size)
		return true;
	Lock(&s_loadLock);
	if (!data)
	{
		const bool opened = OpenLoad();
		if (opened)
			vk.CmdFillBuffer(s_loads[s_load].cmd, buffer->buffer, 0, VK_WHOLE_SIZE, 0);
		Unlock(&s_loadLock);
		return opened;
	}
	GfxVkUpload space;
	LoadBatch *batch = LoadSpace(size, 16, &space);
	bool ok = batch != nullptr;
	if (ok)
	{
		memcpy(space.data, data, size);
		const VkBufferCopy copy = {space.offset, 0, size};
		vk.CmdCopyBuffer(batch->cmd, space.buffer, buffer->buffer, 1, &copy);
		if (batch->total > LOAD_BATCH_BYTES)
			ok = SubmitLoads();
	}
	Unlock(&s_loadLock);
	return ok;
}

// Under the load lock. Compressed formats have no clear; the engine gives those their pixels or copies them in.
// A load may be for a texture that another thread is recording draws with. What it passes through on the way is kept in a copy, so
// that the other thread only ever finds it readable.
static void SettleLayout(GfxVkImage *image, const GfxVkImage *loaded)
{
	if (image->layout != loaded->layout)
		image->layout = loaded->layout;
}

static void ClearNew(VkCommandBuffer cmd, GfxVkImage *image)
{
	const VkImageSubresourceRange whole = {image->aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
	if (image->aspect & VK_IMAGE_ASPECT_DEPTH_BIT)
	{
		const VkClearDepthStencilValue zero = {};
		GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		vk.CmdClearDepthStencilImage(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &whole);
	}
	else if (GfxVkFormat_Block(image->format).width == 1)
	{
		const VkClearColorValue zero = {};
		GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		vk.CmdClearColorImage(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &whole);
	}
	GfxVkImage_Transition(cmd, image, GfxVkImage_ReadLayout(image));
}

bool GfxVkImage_LoadLevels(GfxVkImage *toImage, u32 toLevel, GfxVkImage *fromImage, u32 fromLevel, u32 count, u32 toSlice)
{
	Lock(&s_loadLock);
	const bool ok = OpenLoad();
	if (ok)
	{
		VkCommandBuffer cmd = s_loads[s_load].cmd;
		GfxVkImage toNow = *toImage, fromNow = *fromImage, *to = &toNow, *from = &fromNow;
		GfxVkImage_Transition(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		GfxVkImage_RecordLevels(cmd, to, toLevel, from, fromLevel, count, 1, toSlice);
		GfxVkImage_Transition(cmd, from, GfxVkImage_ReadLayout(from));
		GfxVkImage_Transition(cmd, to, GfxVkImage_ReadLayout(to));
		SettleLayout(fromImage, from);
		SettleLayout(toImage, to);
	}
	Unlock(&s_loadLock);
	return ok;
}

bool GfxVkImage_LoadParts(GfxVkImage *toImage, GfxVkImage *fromImage, u32 count, const VkImageCopy *parts)
{
	Lock(&s_loadLock);
	const bool ok = OpenLoad();
	if (ok)
	{
		VkCommandBuffer cmd = s_loads[s_load].cmd;
		GfxVkImage toNow = *toImage, fromNow = *fromImage, *to = &toNow, *from = &fromNow;
		GfxVkImage_Transition(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		vk.CmdCopyImage(cmd, from->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			count, parts);
		GfxVkImage_Transition(cmd, from, GfxVkImage_ReadLayout(from));
		GfxVkImage_Transition(cmd, to, GfxVkImage_ReadLayout(to));
		SettleLayout(fromImage, from);
		SettleLayout(toImage, to);
	}
	Unlock(&s_loadLock);
	return ok;
}

bool GfxVkImage_Load(GfxVkImage *loaded, const GfxVkPixels *pixels)
{
	GfxVkImage now = *loaded, *image = &now;
	if (!pixels)
	{
		Lock(&s_loadLock);
		const bool opened = OpenLoad();
		if (opened)
			ClearNew(s_loads[s_load].cmd, image);
		SettleLayout(loaded, image);
		Unlock(&s_loadLock);
		return opened;
	}
	const GfxVkFormatBlock block = GfxVkFormat_Block(image->format);
	if (!block.bytes)
		return Fail("pixels in a format whose size isn't known", image->format);
	Lock(&s_loadLock);
	VkDeviceSize total = 0;
	for (u32 slice = 0; slice < image->arrayLayers; slice++)
		for (u32 level = 0; level < image->mipLevels; level++)
			total = AlignUp(total, 16) + GfxVkImage_LevelSize(image, level, &block);
	GfxVkUpload space;
	LoadBatch *batch = LoadSpace(total, 16, &space);
	bool ok = batch != nullptr;
	if (ok)
	{
		GfxVkImage_Transition(batch->cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		VkBufferImageCopy copies[32];
		u32 count = 0;
		VkDeviceSize at = 0;
		for (u32 slice = 0; slice < image->arrayLayers; slice++)
		{
			for (u32 level = 0; level < image->mipLevels; level++, pixels++)
			{
				at = AlignUp(at, 16);
				VkBufferImageCopy *copy = &copies[count++];
				memset(copy, 0, sizeof(*copy));
				copy->bufferOffset = space.offset + at;
				copy->imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, slice, 1};
				copy->imageExtent = GfxVkImage_LevelExtent(image, level);
				const u32 rows = (copy->imageExtent.height + block.height - 1) / block.height;
				const u32 rowBytes = (copy->imageExtent.width + block.width - 1) / block.width * block.bytes;
				for (u32 z = 0; z < copy->imageExtent.depth; z++)
				{
					const u8 *from = (const u8 *)pixels->data + (u64)z * pixels->slicePitch;
					for (u32 row = 0; row < rows; row++, from += pixels->rowPitch, at += rowBytes)
						memcpy((u8 *)space.data + at, from, rowBytes);
				}
				if (count == 32 || (slice + 1 == image->arrayLayers && level + 1 == image->mipLevels))
				{
					vk.CmdCopyBufferToImage(batch->cmd, space.buffer, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, count,
						copies);
					count = 0;
				}
			}
		}
		GfxVkImage_Transition(batch->cmd, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		SettleLayout(loaded, image);
		if (batch->total > LOAD_BATCH_BYTES)
			ok = SubmitLoads();
	}
	Unlock(&s_loadLock);
	return ok;
}

// ---- start-up ----------------------------------------------------------------------------------------------
static bool CreateInstance(const GfxVkInitParms *parms, const char *surfaceExtension)
{
	const char *missing = GfxVk_LoadGlobalFunctions();
	if (missing)
		return Fail(missing);
	const char *extensions[3];
	u32 extensionCount = 0;
	bool surfaceQueries = false;
	if (surfaceExtension)
	{
		extensions[extensionCount++] = "VK_KHR_surface";
		extensions[extensionCount++] = surfaceExtension;
		// what a window can do in exclusive fullscreen is asked through this
		VkExtensionProperties available[128];
		u32 count = 128;
		if (vk.EnumerateInstanceExtensionProperties(nullptr, &count, available) < 0)
			count = 0;
		surfaceQueries = HasName("VK_KHR_get_surface_capabilities2", available, count);
		if (surfaceQueries)
			extensions[extensionCount++] = "VK_KHR_get_surface_capabilities2";
	}
	const char *layers[1];
	u32 layerCount = 0;
	if (parms->validation)
	{
		VkLayerProperties available[64];
		u32 count = 64;
		if (vk.EnumerateInstanceLayerProperties(&count, available) < 0)
			count = 0;
		for (u32 i = 0; i < count; i++)
			if (!strcmp(available[i].layerName, "VK_LAYER_KHRONOS_validation"))
				layers[layerCount++] = "VK_LAYER_KHRONOS_validation";
	}
	VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.pApplicationName = "Call of Duty: Black Ops III";
	app.pEngineName = "t7";
	app.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	info.pApplicationInfo = &app;
	info.enabledExtensionCount = extensionCount;
	info.ppEnabledExtensionNames = extensions;
	info.enabledLayerCount = layerCount;
	info.ppEnabledLayerNames = layers;
	VkResult result = vk.CreateInstance(&info, nullptr, &gfxVk.instance);
	if (result != VK_SUCCESS)
	{
		gfxVk.instance = VK_NULL_HANDLE;
		return Fail("vkCreateInstance", result);
	}
	gfxVk.canBeExclusive = surfaceQueries;
	missing = GfxVk_LoadInstanceFunctions(gfxVk.instance, surfaceExtension != nullptr);
	return missing ? Fail(missing) : true;
}

// The first queue family that draws and computes. On Windows that one presents; attaching the window makes sure.
static bool FindQueueFamily(VkPhysicalDevice gpu, u32 *family)
{
	VkQueueFamilyProperties families[32];
	u32 count = 32;
	vk.GetPhysicalDeviceQueueFamilyProperties(gpu, &count, families);
	for (u32 i = 0; i < count; i++)
	{
		const VkQueueFlags wanted = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
		if ((families[i].queueFlags & wanted) != wanted)
			continue;
		*family = i;
		return true;
	}
	return false;
}

// A discrete GPU before an integrated one before anything else; each must be Vulkan 1.3 with a usable queue.
static bool PickGpu()
{
	VkPhysicalDevice gpus[16];
	u32 count = 16;
	const VkResult listed = vk.EnumeratePhysicalDevices(gfxVk.instance, &count, gpus);
	if (listed < 0)
		return Fail("vkEnumeratePhysicalDevices", listed);
	int best = -1;
	for (u32 i = 0; i < count; i++)
	{
		VkPhysicalDeviceProperties properties;
		vk.GetPhysicalDeviceProperties(gpus[i], &properties);
		u32 family;
		if (properties.apiVersion < VK_API_VERSION_1_3 || !FindQueueFamily(gpus[i], &family))
			continue;
		int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3
			: properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
		if (score > best)
		{
			best = score;
			gfxVk.gpu = gpus[i];
			gfxVk.properties = properties;
			gfxVk.queueFamily = family;
		}
	}
	return best >= 0 ? true : Fail("no Vulkan 1.3 GPU");
}

static bool CreateDevice(bool withSwapChain)
{
	VkExtensionProperties available[512];
	u32 availableCount = 512;
	if (vk.EnumerateDeviceExtensionProperties(gfxVk.gpu, nullptr, &availableCount, available) < 0)
		availableCount = 0;
	const char *extensions[12];
	u32 extensionCount = 0;
	if (withSwapChain)
	{
		if (!HasName("VK_KHR_swapchain", available, availableCount))
			return Fail("the GPU has no VK_KHR_swapchain");
		extensions[extensionCount++] = "VK_KHR_swapchain";
	}
	gfxVk.canBeExclusive = withSwapChain && gfxVk.canBeExclusive && HasName("VK_EXT_full_screen_exclusive", available, availableCount);
	if (gfxVk.canBeExclusive)
		extensions[extensionCount++] = "VK_EXT_full_screen_exclusive";
	// what a present is waited for by, and what Reflex knows a frame by
	const bool presentIds = withSwapChain && HasName("VK_KHR_present_id", available, availableCount);
	gfxVk.presentWait = presentIds && HasName("VK_KHR_present_wait", available, availableCount);
	gfxVk.latency.reflex = presentIds && HasName("VK_NV_low_latency2", available, availableCount);
	gfxVk.latency.antiLag = withSwapChain && HasName("VK_AMD_anti_lag", available, availableCount);
	gfxVk.memoryBudget = HasName("VK_EXT_memory_budget", available, availableCount);
	if (gfxVk.memoryBudget)
		extensions[extensionCount++] = "VK_EXT_memory_budget";

	// Direct3D's rule that a read past the end of a buffer or texture gives 0, which the game's shaders are free to use
	// (and an unbound texture reads 0)
	if (!HasName("VK_EXT_robustness2", available, availableCount))
		return Fail("the GPU has no VK_EXT_robustness2");
	extensions[extensionCount++] = "VK_EXT_robustness2";

	VkPhysicalDeviceRobustness2FeaturesEXT hasRobust = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	VkPhysicalDeviceVulkan11Features has11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
	has11.pNext = &hasRobust;
	VkPhysicalDeviceVulkan13Features has13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	has13.pNext = &has11;
	VkPhysicalDevicePresentIdFeaturesKHR presentId = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
	VkPhysicalDevicePresentWaitFeaturesKHR presentWait = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
	AmdAntiLagFeatures antiLag = {(VkStructureType)AMD_STRUCTURE_ANTI_LAG_FEATURES};
	// what a window wants of the device, first to ask for, then to enable
	const auto windowFeatures = [&](bool ids) -> void *
	{
		void *chain = nullptr;
		if (ids)
			presentId.pNext = chain, chain = &presentId;
		if (gfxVk.presentWait)
			presentWait.pNext = chain, chain = &presentWait;
		if (gfxVk.latency.antiLag)
			antiLag.pNext = chain, chain = &antiLag;
		return chain;
	};
	VkPhysicalDeviceBufferDeviceAddressFeatures hasAddresses = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
	hasRobust.pNext = &hasAddresses;
	hasAddresses.pNext = windowFeatures(presentIds);
	VkPhysicalDeviceFeatures2 has = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	has.pNext = &has13;
	vk.GetPhysicalDeviceFeatures2(gfxVk.gpu, &has);
	gfxVk.presentWait = gfxVk.presentWait && presentId.presentId && presentWait.presentWait;
	gfxVk.latency.reflex = gfxVk.latency.reflex && presentId.presentId;
	gfxVk.latency.antiLag = gfxVk.latency.antiLag && antiLag.antiLag;
	if (gfxVk.presentWait || gfxVk.latency.reflex)
		extensions[extensionCount++] = "VK_KHR_present_id";
	if (gfxVk.presentWait)
		extensions[extensionCount++] = "VK_KHR_present_wait";
	if (gfxVk.latency.reflex)
		extensions[extensionCount++] = "VK_NV_low_latency2";
	if (gfxVk.latency.antiLag)
		extensions[extensionCount++] = "VK_AMD_anti_lag";
	if (!has13.dynamicRendering || !has13.synchronization2)
		return Fail("the GPU lacks dynamic rendering or synchronization2");
	// what the converted shaders are written with (dxbc_convert.cpp)
	if (!has13.shaderDemoteToHelperInvocation || !has11.shaderDrawParameters ||
		!has.features.shaderStorageImageWriteWithoutFormat || !has.features.shaderStorageImageReadWithoutFormat ||
		!has.features.fragmentStoresAndAtomics || !has.features.imageCubeArray || !has.features.robustBufferAccess ||
		!has.features.occlusionQueryPrecise || !hasRobust.robustBufferAccess2 || !hasRobust.robustImageAccess2 || !hasRobust.nullDescriptor)
		return Fail("the GPU lacks something the game's shaders need");

	// What the game's shaders and passes use (analysis/<build>/renderer): each is enabled where the GPU has it.
	// Tessellation and geometry shaders, compute with storage images and buffers, independent and dual-source blend.
	VkPhysicalDeviceFeatures *e = &gfxVk.enabled;
	const VkPhysicalDeviceFeatures *h = &has.features;
	e->geometryShader = h->geometryShader;
	e->tessellationShader = h->tessellationShader;
	e->samplerAnisotropy = h->samplerAnisotropy;
	e->textureCompressionBC = h->textureCompressionBC;
	e->independentBlend = h->independentBlend;
	e->dualSrcBlend = h->dualSrcBlend;
	e->depthClamp = h->depthClamp;
	e->depthBiasClamp = h->depthBiasClamp;
	e->fillModeNonSolid = h->fillModeNonSolid;
	e->imageCubeArray = h->imageCubeArray;
	e->multiDrawIndirect = h->multiDrawIndirect;
	e->drawIndirectFirstInstance = h->drawIndirectFirstInstance;
	e->fragmentStoresAndAtomics = h->fragmentStoresAndAtomics;
	e->vertexPipelineStoresAndAtomics = h->vertexPipelineStoresAndAtomics;
	e->shaderStorageImageExtendedFormats = h->shaderStorageImageExtendedFormats;
	e->shaderStorageImageReadWithoutFormat = h->shaderStorageImageReadWithoutFormat;
	e->shaderStorageImageWriteWithoutFormat = h->shaderStorageImageWriteWithoutFormat;
	e->robustBufferAccess = h->robustBufferAccess;
	e->shaderImageGatherExtended = h->shaderImageGatherExtended;
	e->shaderClipDistance = h->shaderClipDistance;
	e->shaderCullDistance = h->shaderCullDistance;
	e->sampleRateShading = h->sampleRateShading;
	e->occlusionQueryPrecise = h->occlusionQueryPrecise;

	VkPhysicalDeviceVulkan13Features want13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	want13.dynamicRendering = VK_TRUE;
	want13.synchronization2 = VK_TRUE;
	want13.shaderDemoteToHelperInvocation = VK_TRUE;
	want13.robustImageAccess = has13.robustImageAccess;
	VkPhysicalDeviceVulkan11Features want11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
	want11.shaderDrawParameters = VK_TRUE;
	want13.pNext = &want11;
	VkPhysicalDeviceTimelineSemaphoreFeatures wantTimeline = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
	wantTimeline.timelineSemaphore = VK_TRUE;  // every Vulkan 1.2 device has it
	VkPhysicalDeviceBufferDeviceAddressFeatures wantAddresses = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
	wantAddresses.bufferDeviceAddress = gfxVk.bufferAddresses = hasAddresses.bufferDeviceAddress;
	VkPhysicalDeviceRobustness2FeaturesEXT wantRobust = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	wantRobust.robustBufferAccess2 = wantRobust.robustImageAccess2 = wantRobust.nullDescriptor = VK_TRUE;
	want11.pNext = &wantRobust;
	wantRobust.pNext = &wantTimeline;
	wantTimeline.pNext = &wantAddresses;
	wantAddresses.pNext = windowFeatures(gfxVk.presentWait || gfxVk.latency.reflex);
	VkPhysicalDeviceFeatures2 want = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	want.pNext = &want13;
	want.features = gfxVk.enabled;

	float priority = 1.0f;
	VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	queue.queueFamilyIndex = gfxVk.queueFamily;
	queue.queueCount = 1;
	queue.pQueuePriorities = &priority;
	VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
	info.pNext = &want;
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue;
	info.enabledExtensionCount = extensionCount;
	info.ppEnabledExtensionNames = extensions;
	VkResult result = vk.CreateDevice(gfxVk.gpu, &info, nullptr, &gfxVk.device);
	if (result != VK_SUCCESS)
	{
		gfxVk.device = VK_NULL_HANDLE;
		return Fail("vkCreateDevice", result);
	}
	const char *missing = GfxVk_LoadDeviceFunctions(gfxVk.device, withSwapChain);
	if (missing)
	{
		// nothing else has been made, and GfxVk_Shutdown needs all the functions
		if (vk.DestroyDevice)
			vk.DestroyDevice(gfxVk.device, nullptr);
		gfxVk.device = VK_NULL_HANDLE;
		return Fail(missing);
	}
	gfxVk.presentWait = gfxVk.presentWait && vk.WaitForPresentKHR;
	gfxVk.canBeExclusive &= vk.GetPhysicalDeviceSurfaceCapabilities2KHR && vk.AcquireFullScreenExclusiveModeEXT &&
		vk.ReleaseFullScreenExclusiveModeEXT;
	vk.GetDeviceQueue(gfxVk.device, gfxVk.queueFamily, 0, &gfxVk.queue);
	VkFormatProperties depth24;
	vk.GetPhysicalDeviceFormatProperties(gfxVk.gpu, VK_FORMAT_D24_UNORM_S8_UINT, &depth24);
	gfxVk.depth24Stencil8 = depth24.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT
		? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;
	vk.GetPhysicalDeviceMemoryProperties(gfxVk.gpu, &gfxVk.memory);
	s_uploadReserved = 0;
	gfxVk.uploadRoom = GfxVkMemory_UploadRoom(&gfxVk.memory);
	return true;
}

static bool AddDescriptorPool(GfxVkFrame *frame)
{
	VkDescriptorPool *grown = (VkDescriptorPool *)GfxVkPlatform_Realloc(frame->descriptorPools,
		(frame->descriptorPoolCount + 1) * sizeof(VkDescriptorPool));
	if (!grown)
		return Fail("out of memory for a frame's descriptors");
	frame->descriptorPools = grown;
	// room for about 3000 draws of a scene
	const VkDescriptorPoolSize sizes[] = {
		{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16384}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 16384}, {VK_DESCRIPTOR_TYPE_SAMPLER, 16384},
		{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 65536}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8192},
		{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 16384}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1024},
		{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1024},
	};
	VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	info.maxSets = 16384;
	info.poolSizeCount = sizeof(sizes) / sizeof(sizes[0]);
	info.pPoolSizes = sizes;
	const VkResult result = vk.CreateDescriptorPool(gfxVk.device, &info, nullptr, &grown[frame->descriptorPoolCount]);
	if (result != VK_SUCCESS)
		return Fail("vkCreateDescriptorPool", result);
	frame->descriptorPoolCount++;
	return true;
}

bool GfxVkDescriptors_Alloc(VkDescriptorSetLayout layout, VkDescriptorSet *out)
{
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	VkDescriptorSetAllocateInfo alloc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	alloc.descriptorSetCount = 1;
	alloc.pSetLayouts = &layout;
	for (bool next = false;; next = true)
	{
		if (next)
		{
			if (frame->descriptorPool + 1 == frame->descriptorPoolCount && !AddDescriptorPool(frame))
				return false;
			frame->descriptorPool++;
		}
		alloc.descriptorPool = frame->descriptorPools[frame->descriptorPool];
		const VkResult result = vk.AllocateDescriptorSets(gfxVk.device, &alloc, out);
		if (result == VK_SUCCESS)
			return true;
		// an empty pool has room for any set, so a second one that is full means something else is wrong
		if (next || (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL))
			return Fail("vkAllocateDescriptorSets", result);
	}
}

static bool CreateFrames()
{
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
	{
		GfxVkFrame *frame = &gfxVk.frames[i];
		VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.queueFamilyIndex = gfxVk.queueFamily;
		VkResult result = vk.CreateCommandPool(gfxVk.device, &pool, nullptr, &frame->pool);
		if (result != VK_SUCCESS)
			return Fail("vkCreateCommandPool", result);
		if (!AddDescriptorPool(frame))
			return false;
	}
	return CreateTimeline(&gfxVk.frameTimeline);
}

// ---- the swap chain ----------------------------------------------------------------------------------------
// Held while a thread waits for a picture on the swap chain, and to replace that.
static GfxVkLock s_displayLock;
static void DestroySwapChain(VkSwapchainKHR swapchain)
{
	GfxVkLatency_SwapChainGone();
	gfxVk.swap.presented = 0;
	memset(gfxVk.swap.presents, 0, sizeof(gfxVk.swap.presents));
	for (u32 i = 0; i < gfxVk.swap.imageCount; i++)
	{
		if (gfxVk.swap.rendered[i])
			vk.DestroySemaphore(gfxVk.device, gfxVk.swap.rendered[i], nullptr);
		gfxVk.swap.rendered[i] = VK_NULL_HANDLE;
		memset(&gfxVk.swap.images[i], 0, sizeof(GfxVkImage));
	}
	gfxVk.swap.imageCount = 0;
	if (swapchain)
		vk.DestroySwapchainKHR(gfxVk.device, swapchain, nullptr);
}

// The game leaves V-Sync off: IMMEDIATE presents the moment the frame is done and may tear, which is the lowest
// latency there is. MAILBOX (no tearing, no waiting) only where IMMEDIATE is missing; FIFO is always there.
static VkPresentModeKHR PickPresentMode(bool vsync)
{
	if (vsync)
		return VK_PRESENT_MODE_FIFO_KHR;
	VkPresentModeKHR modes[16];
	u32 count = 16;
	vk.GetPhysicalDeviceSurfacePresentModesKHR(gfxVk.gpu, gfxVk.swap.surface, &count, modes);
	bool mailbox = false;
	for (u32 i = 0; i < count; i++)
	{
		if (modes[i] == VK_PRESENT_MODE_IMMEDIATE_KHR)
			return VK_PRESENT_MODE_IMMEDIATE_KHR;
		mailbox |= modes[i] == VK_PRESENT_MODE_MAILBOX_KHR;
	}
	return mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_KHR;
}

static bool PickSurfaceFormat(VkSurfaceFormatKHR *format)
{
	VkSurfaceFormatKHR formats[64];
	u32 count = 64;
	vk.GetPhysicalDeviceSurfaceFormatsKHR(gfxVk.gpu, gfxVk.swap.surface, &count, formats);
	for (u32 i = 0; i < count; i++)
	{
		VkFormatProperties properties;
		vk.GetPhysicalDeviceFormatProperties(gfxVk.gpu, formats[i].format, &properties);
		if ((formats[i].format == VK_FORMAT_B8G8R8A8_UNORM || formats[i].format == VK_FORMAT_R8G8B8A8_UNORM)
			&& formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
			&& (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT))
		{
			*format = formats[i];
			return true;
		}
	}
	return Fail("the window takes no 8-bit format the frame can be copied to");
}

// Exclusive fullscreen is ours to take and give back, so that it happens when the game's setting says and not when the driver
// finds a window that covers a monitor.
struct ExclusiveInfo
{
	GfxVkFullScreenExclusiveMonitor monitor;
	GfxVkFullScreenExclusiveInfo info;

	explicit ExclusiveInfo(void *hmonitor)
		: monitor{VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_WIN32_INFO_EXT, nullptr, hmonitor},
		  info{VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_INFO_EXT, &monitor, GFXVK_FULL_SCREEN_EXCLUSIVE_APPLICATION_CONTROLLED}
	{
	}
};

static bool MonitorCanBeOurs(const ExclusiveInfo *exclusive)
{
	VkPhysicalDeviceSurfaceInfo2KHR surface = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR, &exclusive->info, gfxVk.swap.surface};
	GfxVkFullScreenExclusiveCaps can = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_FULL_SCREEN_EXCLUSIVE_EXT, nullptr, VK_FALSE};
	VkSurfaceCapabilities2KHR caps = {VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR, &can, {}};
	return vk.GetPhysicalDeviceSurfaceCapabilities2KHR(gfxVk.gpu, &surface, &caps) == VK_SUCCESS && can.fullScreenExclusiveSupported;
}

// Refused while the window isn't in front, for one.
static void TakeMonitor()
{
	gfxVk.swap.presentsWithout = 0;
	gfxVk.swap.exclusive = vk.AcquireFullScreenExclusiveModeEXT(gfxVk.device, gfxVk.swap.swapchain) == VK_SUCCESS;
}

static void GiveMonitorBack()
{
	if (gfxVk.swap.exclusive)
		vk.ReleaseFullScreenExclusiveModeEXT(gfxVk.device, gfxVk.swap.swapchain);
	gfxVk.swap.exclusive = false;
}

void GfxVk_SetFullscreen(void *monitor)
{
	__atomic_store_n(&gfxVk.monitorWanted, monitor, __ATOMIC_RELEASE);
}

// Makes the swap chain for the window as it is now, in place of the one there. A window without an area gets none.
static bool MakeSwapChain(u32 width, u32 height, bool vsync)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	void *const monitor = __atomic_load_n(&gfxVk.monitorWanted, __ATOMIC_ACQUIRE);
	VkSurfaceCapabilitiesKHR caps;
	VkResult result = vk.GetPhysicalDeviceSurfaceCapabilitiesKHR(gfxVk.gpu, swap->surface, &caps);
	if (result != VK_SUCCESS)
		return Fail("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", result);
	if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
		return Fail("the window's images can't be copied to");
	if (!swap->swapchain && (!caps.currentExtent.width || !caps.currentExtent.height))
		return true;  // still minimised
	// what is still being shown or copied to must be over; other threads may be sending loads meanwhile
	Lock(&s_queueLock);
	vk.DeviceWaitIdle(gfxVk.device);
	Unlock(&s_queueLock);
	const HeldLock held(&s_displayLock);
	GiveMonitorBack();
	swap->sizedByUs = caps.currentExtent.width == 0xFFFFFFFF;
	swap->extent = swap->sizedByUs ? VkExtent2D{width, height} : caps.currentExtent;
	swap->vsync = vsync;
	GfxVkLatency_SwapChainGone();
	const VkSwapchainKHR old = swap->swapchain;
	swap->swapchain = VK_NULL_HANDLE;
	if (!swap->extent.width || !swap->extent.height)
	{
		DestroySwapChain(old);
		return true;  // still stale: the next present looks again
	}
	if (!PickSurfaceFormat(&swap->format))
	{
		DestroySwapChain(old);
		return false;
	}
	swap->presentMode = PickPresentMode(vsync);
	u32 imageCount = caps.minImageCount + 1;
	if (caps.maxImageCount && imageCount > caps.maxImageCount)
		imageCount = caps.maxImageCount;
	if (imageCount > GFXVK_MAX_SWAP_IMAGES)
		imageCount = GFXVK_MAX_SWAP_IMAGES;

	VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
	info.surface = swap->surface;
	info.minImageCount = imageCount;
	info.imageFormat = swap->format.format;
	info.imageColorSpace = swap->format.colorSpace;
	info.imageExtent = swap->extent;
	info.imageArrayLayers = 1;
	info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
	info.preTransform = caps.currentTransform;
	info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	info.presentMode = swap->presentMode;
	info.clipped = VK_TRUE;
	info.oldSwapchain = old;
	const ExclusiveInfo exclusive(monitor);
	const bool canBeOurs = monitor && gfxVk.canBeExclusive && MonitorCanBeOurs(&exclusive);
	if (canBeOurs)
		info.pNext = &exclusive.info;
	VkSwapchainLatencyCreateInfoNV latency = {VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV, info.pNext, VK_TRUE};
	if (gfxVk.latency.reflex)
		info.pNext = &latency;  // it may be put in a low latency mode, not that it is
	swap->fullscreenMonitor = monitor;
	VkSwapchainKHR created = VK_NULL_HANDLE;
	result = vk.CreateSwapchainKHR(gfxVk.device, &info, nullptr, &created);
	DestroySwapChain(old);
	if (result != VK_SUCCESS)
		return Fail("vkCreateSwapchainKHR", result);
	swap->swapchain = created;

	VkImage images[GFXVK_MAX_SWAP_IMAGES];
	u32 count = 0;
	vk.GetSwapchainImagesKHR(gfxVk.device, swap->swapchain, &count, nullptr);
	if (count > GFXVK_MAX_SWAP_IMAGES)
		return Fail("a swap chain with too many images", (int)count);
	result = vk.GetSwapchainImagesKHR(gfxVk.device, swap->swapchain, &count, images);
	if (result != VK_SUCCESS)
		return Fail("vkGetSwapchainImagesKHR", result);
	swap->imageCount = count;
	for (u32 i = 0; i < count; i++)
	{
		GfxVkImage *image = &swap->images[i];
		image->image = images[i];
		image->format = swap->format.format;
		image->extent = {swap->extent.width, swap->extent.height, 1};
		image->mipLevels = 1;
		image->arrayLayers = 1;
		image->samples = VK_SAMPLE_COUNT_1_BIT;
		image->aspect = VK_IMAGE_ASPECT_COLOR_BIT;
		image->usage = info.imageUsage;
		VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		result = vk.CreateSemaphore(gfxVk.device, &semaphore, nullptr, &swap->rendered[i]);
		if (result != VK_SUCCESS)
			return Fail("vkCreateSemaphore", result);
	}
	swap->controlsMonitor = canBeOurs;
	if (canBeOurs)
		TakeMonitor();
	swap->stale = false;
	GfxVkLatency_SwapChainMade();
	return true;
}

bool GfxVk_AttachWindow(void *window)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	VkResult result = GfxVkPlatform_CreateSurface(gfxVk.instance, window, &swap->surface);
	if (result != VK_SUCCESS)
		return Fail("creating the window's surface", result);
	VkBool32 presents = VK_FALSE;
	vk.GetPhysicalDeviceSurfaceSupportKHR(gfxVk.gpu, gfxVk.queueFamily, swap->surface, &presents);
	if (!presents)
		return Fail("the GPU can't show pictures in the window");
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
	{
		VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		result = vk.CreateSemaphore(gfxVk.device, &info, nullptr, &swap->acquired[i]);
		if (result != VK_SUCCESS)
			return Fail("vkCreateSemaphore", result);
	}
	swap->stale = true;  // made at the first present
	return true;
}

void GfxVk_DetachWindow()
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	if (!swap->surface)
		return;
	Lock(&s_queueLock);
	vk.DeviceWaitIdle(gfxVk.device);
	Unlock(&s_queueLock);
	GiveMonitorBack();
	const HeldLock held(&s_displayLock);
	DestroySwapChain(swap->swapchain);
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
		vk.DestroySemaphore(gfxVk.device, swap->acquired[i], nullptr);
	vk.DestroySurfaceKHR(gfxVk.instance, swap->surface, nullptr);
	memset(swap, 0, sizeof(*swap));
	gfxVk.monitorWanted = nullptr;
}

// ---- the null resources ------------------------------------------------------------------------------------
// Direct3D lets a shader read a slot nothing is bound to (it reads zero), and the game relies on it. Empty slots get
// null descriptors (VK_EXT_robustness2), which do the same; samplers have none, so an empty one gets this.
static bool CreateNullResources()
{
	VkSamplerCreateInfo sampler = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sampler.maxLod = VK_LOD_CLAMP_NONE;
	gfxVk.nullSampler = GfxVkSampler_Create(&sampler);
	VkDescriptorSetLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	VkResult result = vk.CreateDescriptorSetLayout(gfxVk.device, &layout, nullptr, &gfxVk.emptySetLayout);
	if (result != VK_SUCCESS)
		return Fail("vkCreateDescriptorSetLayout", result);
	return true;
}

bool GfxVk_Init(const GfxVkInitParms *parms)
{
	memset(&gfxVk, 0, sizeof(gfxVk));
	if (!CreateInstance(parms, parms->presents ? GfxVkPlatform_SurfaceExtension() : nullptr) || !PickGpu() ||
		!CreateDevice(parms->presents) || !CreateFrames() || !CreateLoads() || !GfxVkLatency_Create())
		return false;
	GfxVkLatch_Create();
	gfxVk.frame = GFXVK_FRAMES - 1;  // the first BeginFrame moves to frame 0
	return CreateNullResources();
}

// Clears everything but why something failed.
static void Forget()
{
	char error[sizeof(gfxVk.error)];
	memcpy(error, gfxVk.error, sizeof(error));
	memset(&gfxVk, 0, sizeof(gfxVk));
	memcpy(gfxVk.error, error, sizeof(error));
}

// Also after a GfxVk_Init that stopped half-way
void GfxVk_Shutdown()
{
	if (!gfxVk.device)
	{
		if (gfxVk.instance && vk.DestroyInstance)
			vk.DestroyInstance(gfxVk.instance, nullptr);
		Forget();
		return;
	}
	vk.DeviceWaitIdle(gfxVk.device);
	if (gfxVk.nullSampler)
		vk.DestroySampler(gfxVk.device, gfxVk.nullSampler, nullptr);
	if (gfxVk.emptySetLayout)
		vk.DestroyDescriptorSetLayout(gfxVk.device, gfxVk.emptySetLayout, nullptr);
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
		for (GfxVkBuffer &chunk : gfxVk.frames[i].upload)
			GfxVkBuffer_Destroy(&chunk);
	GfxVk_DetachWindow();
	DestroyLoads();
	GfxVkLatch_Destroy();
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
	{
		GfxVkFrame *frame = &gfxVk.frames[i];
		DestroyRetired(frame);
		GfxVkPlatform_Free(frame->retired);
		GfxVkPlatform_Free(frame->parts);
		for (u32 k = 0; k < frame->descriptorPoolCount; k++)
			vk.DestroyDescriptorPool(gfxVk.device, frame->descriptorPools[k], nullptr);
		GfxVkPlatform_Free(frame->descriptorPools);
		vk.DestroyCommandPool(gfxVk.device, frame->pool, nullptr);
	}
	vk.DestroySemaphore(gfxVk.device, gfxVk.frameTimeline.semaphore, nullptr);
	vk.DestroySemaphore(gfxVk.device, gfxVk.loadTimeline.semaphore, nullptr);
	vk.DestroySemaphore(gfxVk.device, gfxVk.latency.sleep, nullptr);
	vk.DestroyDevice(gfxVk.device, nullptr);
	vk.DestroyInstance(gfxVk.instance, nullptr);
	Forget();
}

// ---- frames ------------------------------------------------------------------------------------------------
// Moves the frame on to its next command buffer.
static bool OpenPart(GfxVkFrame *frame)
{
	if (frame->partCount == frame->partCapacity)
	{
		const u32 capacity = frame->partCapacity + 4;
		VkCommandBuffer *grown = (VkCommandBuffer *)GfxVkPlatform_Realloc(frame->parts, capacity * sizeof(VkCommandBuffer));
		if (!grown)
			return Fail("out of memory for a frame's commands");
		frame->parts = grown;
		VkCommandBufferAllocateInfo alloc = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		alloc.commandPool = frame->pool;
		alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		alloc.commandBufferCount = capacity - frame->partCapacity;
		const VkResult result = vk.AllocateCommandBuffers(gfxVk.device, &alloc, frame->parts + frame->partCapacity);
		if (result != VK_SUCCESS)
			return Fail("vkAllocateCommandBuffers", result);
		frame->partCapacity = capacity;
	}
	frame->cmd = frame->parts[frame->partCount++];
	VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	const VkResult result = vk.BeginCommandBuffer(frame->cmd, &begin);
	return result == VK_SUCCESS ? true : Fail("vkBeginCommandBuffer", result);
}

static bool SendPart(GfxVkFrame *frame, VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE)
{
	const VkResult result = vk.EndCommandBuffer(frame->cmd);
	if (result != VK_SUCCESS)
		return Fail("vkEndCommandBuffer", result);
	GfxVkLatch_BeforeSend();
	// what it draws with was loaded before it
	if (!GfxVk_FlushLoads())
		return false;
	const u64 done = Submit(frame->cmd, &gfxVk.frameTimeline, wait, signal);
	if (done)
		frame->done = done;
	return done != 0;
}

VkCommandBuffer GfxVk_BeginFrame()
{
	gfxVk.frame = (gfxVk.frame + 1) % GFXVK_FRAMES;
	gfxVk.frameNumber++;
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	WaitFor(&gfxVk.frameTimeline, frame->done);
	frame->done = 0;
	if (frame->retiredCount)  // something let go of between two frames may be in a load that went out after them
		WaitFor(&gfxVk.loadTimeline, __atomic_load_n(&gfxVk.loadTimeline.submitted, __ATOMIC_ACQUIRE));
	DestroyRetired(frame);
	vk.ResetCommandPool(gfxVk.device, frame->pool, 0);
	for (u32 i = 0; i <= frame->descriptorPool; i++)
		vk.ResetDescriptorPool(gfxVk.device, frame->descriptorPools[i], 0);
	frame->descriptorPool = 0;
	frame->uploadChunk = 0;
	frame->uploadUsed = 0;
	frame->partCount = 0;
	GfxVkLatch_BeginFrame();
	OpenPart(frame);
	gfxVk.recordingThread = GfxVkPlatform_ThreadId();
	gfxVk.recording = true;
	if (gfxVk.latency.onReady)
		gfxVk.latency.onReady();
	return frame->cmd;
}

VkCommandBuffer GfxVk_SubmitPart()
{
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	SendPart(frame);
	OpenPart(frame);
	return frame->cmd;
}

static bool s_presented;

bool GfxVk_LastPresented()
{
	return s_presented;
}

// Asks the window for an image, making the swap chain anew when it no longer fits. `*index` is ~0 without one.
static bool AcquireImage(const GfxVkImage *shown, bool vsync, u32 *index)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	*index = ~0u;
	if (swap->vsync != vsync || swap->fullscreenMonitor != __atomic_load_n(&gfxVk.monitorWanted, __ATOMIC_ACQUIRE) || (swap->sizedByUs
		&& (swap->extent.width != shown->extent.width || swap->extent.height != shown->extent.height)))
		swap->stale = true;
	for (u32 attempt = 0; attempt < 2; attempt++)
	{
		if (swap->stale && !MakeSwapChain(shown->extent.width, shown->extent.height, vsync))
			return false;
		if (!swap->swapchain)
			return true;
		if (swap->controlsMonitor && !swap->exclusive && ++swap->presentsWithout > GFXVK_EXCLUSIVE_RETRY)
			TakeMonitor();
		// a second is far more than any display takes; a window that shows nothing must not stop the game
		const VkResult result = vk.AcquireNextImageKHR(gfxVk.device, swap->swapchain, 1000000000ull,
			swap->acquired[gfxVk.frame], VK_NULL_HANDLE, index);
		if (result == VK_SUCCESS)
			return true;
		if (result == VK_SUBOPTIMAL_KHR)
		{
			swap->stale = true;  // this image still shows
			return true;
		}
		*index = ~0u;
		if (result == VK_TIMEOUT || result == VK_NOT_READY)
			return true;
		if (result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT)
			swap->exclusive = false;  // Alt+Tab, or something in front of the game
		else if (result != VK_ERROR_OUT_OF_DATE_KHR)
		{
			gfxVk.lost |= result == VK_ERROR_DEVICE_LOST;
			return Fail("vkAcquireNextImageKHR", result);
		}
		swap->stale = true;
	}
	return true;  // the window is changing right now: the next frame gets it
}

static bool Present(GfxVkFrame *frame, GfxVkImage *shown, bool vsync)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	u32 index;
	if (!AcquireImage(shown, vsync, &index))
		return false;
	if (index == ~0u)
		return true;
	if (!OpenPart(frame))
		return false;
	GfxVkImage *image = &swap->images[index];
	image->layout = VK_IMAGE_LAYOUT_UNDEFINED;  // what it held is not kept
	GfxVkImage_Transition(frame->cmd, shown, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	GfxVkImage_Transition(frame->cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	VkImageBlit blit = {};
	blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	blit.srcOffsets[1] = {(int)shown->extent.width, (int)shown->extent.height, 1};
	blit.dstOffsets[1] = {(int)image->extent.width, (int)image->extent.height, 1};
	const bool sameSize = shown->extent.width == image->extent.width && shown->extent.height == image->extent.height;
	vk.CmdBlitImage(frame->cmd, shown->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->image,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, sameSize ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
	GfxVkImage_Transition(frame->cmd, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
	if (!SendPart(frame, swap->acquired[gfxVk.frame], swap->rendered[index]))
		return false;
	VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
	present.waitSemaphoreCount = 1;
	present.pWaitSemaphores = &swap->rendered[index];
	present.swapchainCount = 1;
	present.pSwapchains = &swap->swapchain;
	present.pImageIndices = &index;
	GfxVkLatency_Mark(gfxVk.latency.drawn, VK_LATENCY_MARKER_RENDERSUBMIT_END_NV);
	static u64 s_presentId;
	s_presentId++;
	const uint64_t number = GfxVkLatency_BeforePresent();
	VkPresentIdKHR presentId = {VK_STRUCTURE_TYPE_PRESENT_ID_KHR, nullptr, 1, &number};
	if (gfxVk.presentWait || gfxVk.latency.reflex)
		present.pNext = &presentId;
	Lock(&s_queueLock);
	const VkResult result = vk.QueuePresentKHR(gfxVk.queue, &present);
	Unlock(&s_queueLock);
	GfxVkLatency_AfterPresent();
	const bool monitorLost = result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT;
	if (monitorLost)
		swap->exclusive = false;
	if (result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR || monitorLost)
		swap->stale = true;
	else if (result != VK_SUCCESS)
	{
		gfxVk.lost |= result == VK_ERROR_DEVICE_LOST;
		return Fail("vkQueuePresentKHR", result);
	}
	s_presented = result != VK_ERROR_OUT_OF_DATE_KHR && !monitorLost;
	if (s_presented)
	{
		swap->presents[s_presentId % GFXVK_PRESENTS] = {s_presentId, number, frame->done};
		__atomic_store_n(&swap->presented, s_presentId, __ATOMIC_RELEASE);
	}
	return true;
}

bool GfxVk_WaitForDisplay(u32 ahead, u32 timeout)
{
	static u64 s_gaveUp;  // what wasn't there in time
	const HeldLock held(&s_displayLock);
	GfxVkSwapChain *swap = &gfxVk.swap;
	const u64 last = __atomic_load_n(&swap->presented, __ATOMIC_ACQUIRE);
	if (!swap->swapchain || last <= ahead)
		return true;
	const u64 id = last - ahead;
	const GfxVkPresent present = swap->presents[id % GFXVK_PRESENTS];
	if (present.id != id || id <= s_gaveUp)  // one that didn't go out, or was on the swap chain before this one
		return true;
	const uint64_t time = timeout * 1000000ull, point = present.point;
	VkResult result;
	if (gfxVk.presentWait && swap->presentMode == VK_PRESENT_MODE_FIFO_KHR)
	{
		result = vk.WaitForPresentKHR(gfxVk.device, swap->swapchain, present.number, time);
	}
	else
	{
		VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
		wait.semaphoreCount = 1;
		wait.pSemaphores = &gfxVk.frameTimeline.semaphore;
		wait.pValues = &point;
		result = vk.WaitSemaphores(gfxVk.device, &wait, time);
	}
	// the window's troubles are the next present's to find and deal with
	if (result == VK_TIMEOUT)
		s_gaveUp = last;
	return result != VK_TIMEOUT;
}

bool GfxVk_EndFrame(GfxVkImage *shown, bool vsync)
{
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	GfxVkLatency &latency = gfxVk.latency;
	s_presented = false;
	if (latency.drawn <= latency.presented)
		latency.drawn = 0;  // presents' ids go up: this frame goes without a number
	GfxVkLatency_Mark(latency.drawn, VK_LATENCY_MARKER_RENDERSUBMIT_START_NV);
	const bool sent = SendPart(frame);
	if (sent && latency.onSubmit)
		latency.onSubmit(frame->done);
	gfxVk.recording = false;
	const bool done = sent && (!shown || !gfxVk.swap.surface || Present(frame, shown, vsync));
	latency.drawn = 0;
	return done;
}

u64 GfxVk_Point()
{
	// in this order: a part sent in between makes the point the next one's, which is later but never too early
	const bool recording = gfxVk.recording;
	return __atomic_load_n(&gfxVk.frameTimeline.submitted, __ATOMIC_ACQUIRE) + (recording ? 1 : 0);
}

bool GfxVk_PointSent(u64 point)
{
	return __atomic_load_n(&gfxVk.frameTimeline.submitted, __ATOMIC_ACQUIRE) >= point;
}

bool GfxVk_PointReached(u64 point)
{
	return GfxVk_PointSent(point) && Reached(&gfxVk.frameTimeline, point);
}

void GfxVk_WaitForPoint(u64 point)
{
	WaitFor(&gfxVk.frameTimeline, point);
}
