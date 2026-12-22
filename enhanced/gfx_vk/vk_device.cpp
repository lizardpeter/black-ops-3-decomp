// The Vulkan device: start-up, device memory, frames and the swap chain (vk_device.h, docs/vulkan.md).

#include <string.h>

#include "vk_device.h"
#include "gfx_format.h"
#include "vk_platform.h"

GfxVkContext gfxVk;

// ---- small things ------------------------------------------------------------------------------------------
struct GfxVkLock
{
	volatile char held;
};

static void Lock(GfxVkLock *lock)
{
	while (__atomic_test_and_set(&lock->held, __ATOMIC_ACQUIRE))
		;
}

static void Unlock(GfxVkLock *lock)
{
	__atomic_clear(&lock->held, __ATOMIC_RELEASE);
}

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

static bool MemoryAllocLocked(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out)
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
		return Fail("no memory type for an allocation");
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
		return Fail("out of device memory blocks");
	MemoryBlock *block = &s_blocks[empty];
	VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
	info.allocationSize = size > GFXVK_MEMORY_BLOCK ? size : (VkDeviceSize)GFXVK_MEMORY_BLOCK;
	info.memoryTypeIndex = type;
	VkResult result = vk.AllocateMemory(gfxVk.device, &info, nullptr, &block->memory);
	if (result != VK_SUCCESS)
		return Fail("vkAllocateMemory", result);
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
			return Fail("vkMapMemory", result);
		}
	}
	s_bytesReserved += block->size;
	if (!AddFree(block, 0, block->size) || !TakeFromBlock(block, empty, size, alignment, out))
		return Fail("device memory bookkeeping");
	return true;
}

bool GfxVkMemory_Alloc(const VkMemoryRequirements *requirements, VkMemoryPropertyFlags properties,
	GfxVkAllocation *out)
{
	Lock(&s_memoryLock);
	bool ok = MemoryAllocLocked(requirements, properties, out);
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
// recording frame's list and destroyed when that frame slot comes round again, after its fence.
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
			| VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
		if (!GfxVkBuffer_Create(&frame->upload[frame->uploadChunk],
			size > GFXVK_UPLOAD_CHUNK ? size : (VkDeviceSize)GFXVK_UPLOAD_CHUNK, usage, true))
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
// when a batch grows large: loading a level makes no frames). A few batches go round, each with a fence.
struct LoadBatch
{
	VkCommandPool pool;
	VkCommandBuffer cmd;
	VkFence fence;
	bool submitted;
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
		VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		result = vk.CreateFence(gfxVk.device, &fence, nullptr, &batch.fence);
		if (result != VK_SUCCESS)
			return Fail("vkCreateFence", result);
	}
	s_load = 0;
	s_loadOpen = false;
	return true;
}

// The GPU is done with a batch: its staging memory goes back.
static void FinishLoad(LoadBatch *batch)
{
	if (batch->submitted)
	{
		vk.WaitForFences(gfxVk.device, 1, &batch->fence, VK_TRUE, ~0ull);
		vk.ResetFences(gfxVk.device, 1, &batch->fence);
		batch->submitted = false;
	}
	for (u32 i = 0; i < batch->stagingCount; i++)
	{
		vk.DestroyBuffer(gfxVk.device, batch->staging[i].buffer, nullptr);
		GfxVkMemory_Free(&batch->staging[i].allocation);
	}
	batch->stagingCount = 0;
	batch->used = batch->total = 0;
}

// Something let go of between two frames may be in a batch that went out after the fence its memory waits for.
static void WaitForLoads()
{
	Lock(&s_loadLock);
	for (LoadBatch &batch : s_loads)
		if (batch.submitted)
			vk.WaitForFences(gfxVk.device, 1, &batch.fence, VK_TRUE, ~0ull);
	Unlock(&s_loadLock);
}

static void DestroyLoads()
{
	for (LoadBatch &batch : s_loads)
	{
		FinishLoad(&batch);
		GfxVkPlatform_Free(batch.staging);
		if (batch.fence)
			vk.DestroyFence(gfxVk.device, batch.fence, nullptr);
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
			size > LOAD_STAGING ? size : (VkDeviceSize)LOAD_STAGING, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true))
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
	VkCommandBufferSubmitInfo cmd = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cmd.commandBuffer = batch->cmd;
	VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	submit.commandBufferInfoCount = 1;
	submit.pCommandBufferInfos = &cmd;
	Lock(&s_queueLock);
	result = vk.QueueSubmit2(gfxVk.queue, 1, &submit, batch->fence);
	Unlock(&s_queueLock);
	if (result != VK_SUCCESS)
		return Fail("vkQueueSubmit2", result);
	batch->submitted = true;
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

bool GfxVkImage_LoadLevels(GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count)
{
	Lock(&s_loadLock);
	const bool ok = OpenLoad();
	if (ok)
	{
		VkCommandBuffer cmd = s_loads[s_load].cmd;
		GfxVkImage_Transition(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		GfxVkImage_RecordLevels(cmd, to, toLevel, from, fromLevel, count);
		GfxVkImage_Transition(cmd, from, GfxVkImage_ReadLayout(from));
		GfxVkImage_Transition(cmd, to, GfxVkImage_ReadLayout(to));
	}
	Unlock(&s_loadLock);
	return ok;
}

bool GfxVkImage_Load(GfxVkImage *image, const GfxVkPixels *pixels)
{
	if (!pixels)
	{
		Lock(&s_loadLock);
		const bool opened = OpenLoad();
		if (opened)
			ClearNew(s_loads[s_load].cmd, image);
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
	const char *extensions[2];
	u32 extensionCount = 0;
	if (surfaceExtension)
	{
		extensions[extensionCount++] = "VK_KHR_surface";
		extensions[extensionCount++] = surfaceExtension;
	}
	const char *layers[1];
	u32 layerCount = 0;
	if (parms->validation)
	{
		VkLayerProperties available[64];
		u32 count = 64;
		vk.EnumerateInstanceLayerProperties(&count, available);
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
		return Fail("vkCreateInstance", result);
	missing = GfxVk_LoadInstanceFunctions(gfxVk.instance, surfaceExtension != nullptr);
	return missing ? Fail(missing) : true;
}

// The first queue family that draws and computes and, with a surface, presents to it.
static bool FindQueueFamily(VkPhysicalDevice gpu, VkSurfaceKHR surface, u32 *family)
{
	VkQueueFamilyProperties families[32];
	u32 count = 32;
	vk.GetPhysicalDeviceQueueFamilyProperties(gpu, &count, families);
	for (u32 i = 0; i < count; i++)
	{
		const VkQueueFlags wanted = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
		if ((families[i].queueFlags & wanted) != wanted)
			continue;
		if (surface)
		{
			VkBool32 presents = VK_FALSE;
			vk.GetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &presents);
			if (!presents)
				continue;
		}
		*family = i;
		return true;
	}
	return false;
}

// A discrete GPU before an integrated one before anything else; each must be Vulkan 1.3 with a usable queue.
static bool PickGpu(VkSurfaceKHR surface)
{
	VkPhysicalDevice gpus[16];
	u32 count = 16;
	vk.EnumeratePhysicalDevices(gfxVk.instance, &count, gpus);
	int best = -1;
	for (u32 i = 0; i < count; i++)
	{
		VkPhysicalDeviceProperties properties;
		vk.GetPhysicalDeviceProperties(gpus[i], &properties);
		u32 family;
		if (properties.apiVersion < VK_API_VERSION_1_3 || !FindQueueFamily(gpus[i], surface, &family))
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
	return best >= 0 ? true : Fail("no Vulkan 1.3 GPU that can draw to the window");
}

static bool CreateDevice(bool withSwapChain)
{
	VkExtensionProperties available[512];
	u32 availableCount = 512;
	vk.EnumerateDeviceExtensionProperties(gfxVk.gpu, nullptr, &availableCount, available);
	const char *extensions[5];
	u32 extensionCount = 0;
	if (withSwapChain)
	{
		if (!HasName("VK_KHR_swapchain", available, availableCount))
			return Fail("the GPU has no VK_KHR_swapchain");
		extensions[extensionCount++] = "VK_KHR_swapchain";
	}
	// Reflex needs the swap chain it paces
	gfxVk.lowLatency2 = withSwapChain && HasName("VK_NV_low_latency2", available, availableCount);
	if (gfxVk.lowLatency2)
		extensions[extensionCount++] = "VK_NV_low_latency2";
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
	VkPhysicalDeviceFeatures2 has = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	has.pNext = &has13;
	vk.GetPhysicalDeviceFeatures2(gfxVk.gpu, &has);
	if (!has13.dynamicRendering || !has13.synchronization2)
		return Fail("the GPU lacks dynamic rendering or synchronization2");
	// what the converted shaders are written with (dxbc_convert.cpp)
	if (!has13.shaderDemoteToHelperInvocation || !has11.shaderDrawParameters ||
		!has.features.shaderStorageImageWriteWithoutFormat || !has.features.shaderStorageImageReadWithoutFormat ||
		!has.features.fragmentStoresAndAtomics || !has.features.imageCubeArray || !has.features.robustBufferAccess ||
		!hasRobust.robustBufferAccess2 || !hasRobust.robustImageAccess2 || !hasRobust.nullDescriptor)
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
	VkPhysicalDeviceRobustness2FeaturesEXT wantRobust = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	wantRobust.robustBufferAccess2 = wantRobust.robustImageAccess2 = wantRobust.nullDescriptor = VK_TRUE;
	want11.pNext = &wantRobust;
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
		return Fail("vkCreateDevice", result);
	const char *missing = GfxVk_LoadDeviceFunctions(gfxVk.device, withSwapChain);
	if (missing)
		return Fail(missing);
	vk.GetDeviceQueue(gfxVk.device, gfxVk.queueFamily, 0, &gfxVk.queue);
	VkFormatProperties depth24;
	vk.GetPhysicalDeviceFormatProperties(gfxVk.gpu, VK_FORMAT_D24_UNORM_S8_UINT, &depth24);
	gfxVk.depth24Stencil8 = depth24.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT
		? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;
	vk.GetPhysicalDeviceMemoryProperties(gfxVk.gpu, &gfxVk.memory);
	return true;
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
		VkCommandBufferAllocateInfo alloc = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		alloc.commandPool = frame->pool;
		alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		alloc.commandBufferCount = 1;
		result = vk.AllocateCommandBuffers(gfxVk.device, &alloc, &frame->cmd);
		if (result != VK_SUCCESS)
			return Fail("vkAllocateCommandBuffers", result);
		VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		result = vk.CreateFence(gfxVk.device, &fence, nullptr, &frame->fence);
		if (result != VK_SUCCESS)
			return Fail("vkCreateFence", result);
		const VkDescriptorPoolSize sizes[] = {
			{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16384}, {VK_DESCRIPTOR_TYPE_SAMPLER, 16384},
			{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 65536}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8192},
			{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 16384}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1024},
			{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1024},
		};
		VkDescriptorPoolCreateInfo descriptors = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		descriptors.maxSets = 16384;
		descriptors.poolSizeCount = sizeof(sizes) / sizeof(sizes[0]);
		descriptors.pPoolSizes = sizes;
		result = vk.CreateDescriptorPool(gfxVk.device, &descriptors, nullptr, &frame->descriptors);
		if (result != VK_SUCCESS)
			return Fail("vkCreateDescriptorPool", result);
	}
	return true;
}

// ---- the swap chain ----------------------------------------------------------------------------------------
static void DestroySwapChainViews()
{
	for (u32 i = 0; i < gfxVk.swap.imageCount; i++)
	{
		if (gfxVk.swap.images[i].view)
			vk.DestroyImageView(gfxVk.device, gfxVk.swap.images[i].view, nullptr);
		if (gfxVk.swap.rendered[i])
			vk.DestroySemaphore(gfxVk.device, gfxVk.swap.rendered[i], nullptr);
		gfxVk.swap.rendered[i] = VK_NULL_HANDLE;
		memset(&gfxVk.swap.images[i], 0, sizeof(GfxVkImage));
	}
	gfxVk.swap.imageCount = 0;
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

bool GfxVk_ResizeSwapChain(u32 width, u32 height, bool vsync)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	vk.DeviceWaitIdle(gfxVk.device);
	VkSurfaceCapabilitiesKHR caps;
	VkResult result = vk.GetPhysicalDeviceSurfaceCapabilitiesKHR(gfxVk.gpu, swap->surface, &caps);
	if (result != VK_SUCCESS)
		return Fail("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", result);
	VkSurfaceFormatKHR formats[64];
	u32 formatCount = 64;
	vk.GetPhysicalDeviceSurfaceFormatsKHR(gfxVk.gpu, swap->surface, &formatCount, formats);
	if (!formatCount)
		return Fail("the surface has no formats");
	swap->format = formats[0];
	for (u32 i = 0; i < formatCount; i++)
	{
		if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM
			&& formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
			swap->format = formats[i];
	}
	swap->presentMode = PickPresentMode(vsync);
	swap->extent = caps.currentExtent;
	if (swap->extent.width == 0xFFFFFFFF)
	{
		swap->extent.width = width;
		swap->extent.height = height;
	}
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
	info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
	info.preTransform = caps.currentTransform;
	info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	info.presentMode = swap->presentMode;
	info.clipped = VK_TRUE;
	info.oldSwapchain = swap->swapchain;
	VkSwapchainKHR created;
	result = vk.CreateSwapchainKHR(gfxVk.device, &info, nullptr, &created);
	if (result != VK_SUCCESS)
		return Fail("vkCreateSwapchainKHR", result);
	DestroySwapChainViews();
	if (swap->swapchain)
		vk.DestroySwapchainKHR(gfxVk.device, swap->swapchain, nullptr);
	swap->swapchain = created;

	VkImage images[GFXVK_MAX_SWAP_IMAGES];
	u32 count = GFXVK_MAX_SWAP_IMAGES;
	result = vk.GetSwapchainImagesKHR(gfxVk.device, swap->swapchain, &count, images);
	if (result != VK_SUCCESS && result != VK_INCOMPLETE)
		return Fail("vkGetSwapchainImagesKHR", result);
	swap->imageCount = count;
	for (u32 i = 0; i < count; i++)
	{
		GfxVkImage *image = &swap->images[i];
		image->image = images[i];
		image->format = swap->format.format;
		image->extent.width = swap->extent.width;
		image->extent.height = swap->extent.height;
		image->extent.depth = 1;
		image->mipLevels = 1;
		image->arrayLayers = 1;
		image->samples = VK_SAMPLE_COUNT_1_BIT;
		image->aspect = VK_IMAGE_ASPECT_COLOR_BIT;
		image->usage = info.imageUsage;
		image->layout = VK_IMAGE_LAYOUT_UNDEFINED;
		image->ownsImage = false;
		image->view = GfxVkImage_CreateView(image, VK_IMAGE_VIEW_TYPE_2D, 0, 1, 0, 1);
		if (!image->view)
			return false;
		VkSemaphoreCreateInfo semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		result = vk.CreateSemaphore(gfxVk.device, &semaphore, nullptr, &swap->rendered[i]);
		if (result != VK_SUCCESS)
			return Fail("vkCreateSemaphore", result);
	}
	return true;
}

static bool CreateSwapChain(const GfxVkInitParms *parms)
{
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
	{
		VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		if (vk.CreateSemaphore(gfxVk.device, &info, nullptr, &gfxVk.swap.acquired[i]) != VK_SUCCESS)
			return Fail("vkCreateSemaphore");
	}
	gfxVk.hasSwapChain = true;
	return GfxVk_ResizeSwapChain(parms->width, parms->height, parms->vsync);
}

GfxVkImage *GfxVk_BackBuffer()
{
	return gfxVk.hasSwapChain ? &gfxVk.swap.images[gfxVk.swap.current] : nullptr;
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
	const char *surfaceExtension = parms->surfaceExtension;
	if (!surfaceExtension && parms->window)
		surfaceExtension = GfxVkPlatform_SurfaceExtension();
	if (!CreateInstance(parms, surfaceExtension))
		return false;
	if (surfaceExtension)
	{
		VkResult result = GfxVkPlatform_CreateSurface(gfxVk.instance, parms->window, &gfxVk.swap.surface);
		if (result != VK_SUCCESS)
			return Fail("creating the window's surface", result);
	}
	if (!PickGpu(gfxVk.swap.surface) || !CreateDevice(surfaceExtension != nullptr) || !CreateFrames() || !CreateLoads())
		return false;
	gfxVk.frame = GFXVK_FRAMES - 1;  // the first BeginFrame moves to frame 0
	if (!CreateNullResources())
		return false;
	return surfaceExtension ? CreateSwapChain(parms) : true;
}

void GfxVk_Shutdown()
{
	if (!gfxVk.device)
		return;
	vk.DeviceWaitIdle(gfxVk.device);
	if (gfxVk.nullSampler)
		vk.DestroySampler(gfxVk.device, gfxVk.nullSampler, nullptr);
	if (gfxVk.emptySetLayout)
		vk.DestroyDescriptorSetLayout(gfxVk.device, gfxVk.emptySetLayout, nullptr);
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
		for (GfxVkBuffer &chunk : gfxVk.frames[i].upload)
			GfxVkBuffer_Destroy(&chunk);
	DestroyLoads();
	for (u32 i = 0; i < GFXVK_FRAMES; i++)
	{
		GfxVkFrame *frame = &gfxVk.frames[i];
		DestroyRetired(frame);
		GfxVkPlatform_Free(frame->retired);
		vk.DestroyDescriptorPool(gfxVk.device, frame->descriptors, nullptr);
		vk.DestroyFence(gfxVk.device, frame->fence, nullptr);
		vk.DestroyCommandPool(gfxVk.device, frame->pool, nullptr);
		if (gfxVk.hasSwapChain)
			vk.DestroySemaphore(gfxVk.device, gfxVk.swap.acquired[i], nullptr);
	}
	if (gfxVk.hasSwapChain)
	{
		DestroySwapChainViews();
		vk.DestroySwapchainKHR(gfxVk.device, gfxVk.swap.swapchain, nullptr);
	}
	vk.DestroyDevice(gfxVk.device, nullptr);
	if (gfxVk.swap.surface)
		vk.DestroySurfaceKHR(gfxVk.instance, gfxVk.swap.surface, nullptr);
	vk.DestroyInstance(gfxVk.instance, nullptr);
	memset(&gfxVk, 0, sizeof(gfxVk));
}

// ---- frames ------------------------------------------------------------------------------------------------
VkCommandBuffer GfxVk_BeginFrame()
{
	gfxVk.frame = (gfxVk.frame + 1) % GFXVK_FRAMES;
	gfxVk.frameNumber++;
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	if (frame->submitted)
	{
		vk.WaitForFences(gfxVk.device, 1, &frame->fence, VK_TRUE, ~0ull);
		vk.ResetFences(gfxVk.device, 1, &frame->fence);
		frame->submitted = false;
	}
	if (frame->retiredCount)
		WaitForLoads();
	DestroyRetired(frame);
	vk.ResetCommandPool(gfxVk.device, frame->pool, 0);
	vk.ResetDescriptorPool(gfxVk.device, frame->descriptors, 0);
	frame->uploadChunk = 0;
	frame->uploadUsed = 0;
	VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	vk.BeginCommandBuffer(frame->cmd, &begin);
	if (gfxVk.hasSwapChain)
	{
		VkResult result = vk.AcquireNextImageKHR(gfxVk.device, gfxVk.swap.swapchain, ~0ull,
			gfxVk.swap.acquired[gfxVk.frame], VK_NULL_HANDLE, &gfxVk.swap.current);
		if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
			GfxVk_SetError("vkAcquireNextImageKHR", result);
		// its previous contents are not kept
		gfxVk.swap.images[gfxVk.swap.current].layout = VK_IMAGE_LAYOUT_UNDEFINED;
	}
	return frame->cmd;
}

bool GfxVk_EndFrame()
{
	GfxVkFrame *frame = &gfxVk.frames[gfxVk.frame];
	if (gfxVk.hasSwapChain)
		GfxVkImage_Transition(frame->cmd, GfxVk_BackBuffer(), VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
	VkResult result = vk.EndCommandBuffer(frame->cmd);
	if (result != VK_SUCCESS)
		return Fail("vkEndCommandBuffer", result);
	VkCommandBufferSubmitInfo cmd = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cmd.commandBuffer = frame->cmd;
	VkSemaphoreSubmitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	wait.semaphore = gfxVk.swap.acquired[gfxVk.frame];
	wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	VkSemaphoreSubmitInfo signal = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	signal.semaphore = gfxVk.swap.rendered[gfxVk.swap.current];
	signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	submit.commandBufferInfoCount = 1;
	submit.pCommandBufferInfos = &cmd;
	if (gfxVk.hasSwapChain)
	{
		submit.waitSemaphoreInfoCount = 1;
		submit.pWaitSemaphoreInfos = &wait;
		submit.signalSemaphoreInfoCount = 1;
		submit.pSignalSemaphoreInfos = &signal;
	}
	// what the frame draws with was loaded before it
	if (!GfxVk_FlushLoads())
		return false;
	Lock(&s_queueLock);
	result = vk.QueueSubmit2(gfxVk.queue, 1, &submit, frame->fence);
	Unlock(&s_queueLock);
	if (result != VK_SUCCESS)
		return Fail("vkQueueSubmit2", result);
	frame->submitted = true;
	if (gfxVk.hasSwapChain)
	{
		VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
		present.waitSemaphoreCount = 1;
		present.pWaitSemaphores = &gfxVk.swap.rendered[gfxVk.swap.current];
		present.swapchainCount = 1;
		present.pSwapchains = &gfxVk.swap.swapchain;
		present.pImageIndices = &gfxVk.swap.current;
		Lock(&s_queueLock);
		result = vk.QueuePresentKHR(gfxVk.queue, &present);
		Unlock(&s_queueLock);
		if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
			return Fail("vkQueuePresentKHR", result);
	}
	return true;
}
