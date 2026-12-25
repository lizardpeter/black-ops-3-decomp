// The late latch's compute shader and what it reads (vk_latch.h).

#include "vk_latch.h"

#include <string.h>

#include "camera_latch_spv.h"
#include "vk_device.h"
#include "vk_lock.h"
#include "vk_platform.h"

void (*gfxVkLatch_mouseNow)(int *x, int *y);

namespace
{
struct Job  // camera_latch.comp's, std430
{
	u32 groups[3];
	u32 count;
	VkDeviceAddress patches, state, mouse;
	u32 previousTurned, pad;
	int base[2], fallback[2];
	float perCount[2], least[2], most[2], pad2[2];
	float up[4], side[4];
};
static_assert(sizeof(Job) == 128, "camera_latch.comp Job");

struct Patch
{
	VkDeviceAddress constants;
	u32 what, pad;
};

struct Push
{
	VkDeviceAddress job;
	u32 applying, pad;
};

enum
{
	GROUP = 64,                    // camera_latch.comp's local size
	STATE_SIZE = 96,
};

struct Latch
{
	VkPipelineLayout layout;
	VkPipeline pipeline;
	GfxVkBuffer state, mouse;
	GfxVkLatchParms parms;
	bool armed;
	bool turned, lastTurned;       // the turn is recorded in this frame, was in the last
	Job *job;                      // of the part being recorded, once something was noted in it
	Patch *patches;
	u32 count, capacity;
	VkBuffer lastBuffer;           // whose address was asked for last
	VkDeviceAddress lastAddress;
};
Latch s_latch;
GfxVkLock s_mouseLock;             // the raw input thread writes while the latch goes

VkDeviceAddress AddressOf(VkBuffer buffer)
{
	if (buffer != s_latch.lastBuffer)
	{
		VkBufferDeviceAddressInfo info = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
		info.buffer = buffer;
		s_latch.lastAddress = vk.GetBufferDeviceAddress(gfxVk.device, &info);
		s_latch.lastBuffer = buffer;
	}
	return s_latch.lastAddress;
}

void Barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 written, VkPipelineStageFlags2 to,
	VkAccessFlags2 used)
{
	VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = from;
	barrier.srcAccessMask = written;
	barrier.dstStageMask = to;
	barrier.dstAccessMask = used;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(cmd, &dependency);
}

const VkPipelineStageFlags2 COMPUTE = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
const VkAccessFlags2 WRITES = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
const VkAccessFlags2 READS_WRITES = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | WRITES;

// Records what turns the part's copies, all of which come after it.
bool OpenJob(VkCommandBuffer cmd)
{
	Latch &l = s_latch;
	GfxVkUpload space;
	if (!GfxVkUpload_Alloc(sizeof(Job), 256, &space))
		return false;
	l.job = (Job *)space.data;
	memset(l.job, 0, sizeof(Job));
	Push push = {AddressOf(space.buffer) + space.offset, 0, 0};
	vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, l.pipeline);
	if (!l.turned)
	{
		// everything recorded before the view first, so that the mouse is read when the GPU gets here and not as it starts
		// on the frame; and what a cache may hold of the mouse's record is dropped
		Barrier(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_2_HOST_BIT,
			VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_HOST_WRITE_BIT, COMPUTE, READS_WRITES);
		vk.CmdPushConstants(cmd, l.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
		vk.CmdDispatch(cmd, 1, 1, 1);
		l.turned = true;
	}
	Barrier(cmd, COMPUTE, WRITES, COMPUTE, READS_WRITES);
	push.applying = 1;
	vk.CmdPushConstants(cmd, l.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
	vk.CmdDispatchIndirect(cmd, space.buffer, space.offset);
	Barrier(cmd, COMPUTE, WRITES, VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | COMPUTE,
		VK_ACCESS_2_UNIFORM_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
	return true;
}

bool CreatePipeline()
{
	const VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
	VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	layout.pushConstantRangeCount = 1;
	layout.pPushConstantRanges = &range;
	if (vk.CreatePipelineLayout(gfxVk.device, &layout, nullptr, &s_latch.layout) != VK_SUCCESS)
		return false;
	VkShaderModuleCreateInfo code = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
	code.codeSize = sizeof(CAMERA_LATCH_SPV);
	code.pCode = CAMERA_LATCH_SPV;
	VkShaderModule module;
	if (vk.CreateShaderModule(gfxVk.device, &code, nullptr, &module) != VK_SUCCESS)
		return false;
	VkComputePipelineCreateInfo info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
	info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
	info.stage.module = module;
	info.stage.pName = "main";
	info.layout = s_latch.layout;
	const VkResult result = vk.CreateComputePipelines(gfxVk.device, VK_NULL_HANDLE, 1, &info, nullptr, &s_latch.pipeline);
	vk.DestroyShaderModule(gfxVk.device, module, nullptr);
	return result == VK_SUCCESS;
}
}  // namespace

bool GfxVkLatch_Create()
{
	memset(&s_latch, 0, sizeof(s_latch));
	if (!gfxVk.bufferAddresses)
		return false;
	const VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	if (CreatePipeline() && GfxVkBuffer_Create(&s_latch.state, STATE_SIZE, usage, GFXVK_MEMORY_GPU) &&
		GfxVkBuffer_Create(&s_latch.mouse, sizeof(GfxVkLatchMouse), usage, GFXVK_MEMORY_SHARED))
	{
		memset(s_latch.mouse.allocation.mapped, 0, sizeof(GfxVkLatchMouse));  // its check is wrong until the first report
		return true;
	}
	gfxVk.error[0] = 0;  // nothing is wrong without it
	GfxVkLatch_Destroy();
	return false;
}

void GfxVkLatch_Destroy()
{
	if (s_latch.pipeline)
		vk.DestroyPipeline(gfxVk.device, s_latch.pipeline, nullptr);
	if (s_latch.layout)
		vk.DestroyPipelineLayout(gfxVk.device, s_latch.layout, nullptr);
	GfxVkBuffer_Destroy(&s_latch.state);
	GfxVkPlatform_Free(s_latch.patches);
	Lock(&s_mouseLock);
	GfxVkBuffer_Destroy(&s_latch.mouse);
	memset(&s_latch, 0, sizeof(s_latch));
	Unlock(&s_mouseLock);
}

bool GfxVkLatch_Ready()
{
	return s_latch.mouse.buffer != VK_NULL_HANDLE;
}

void GfxVkLatch_Report(int x, int y)
{
	static u32 sequence;
	Lock(&s_mouseLock);
	if (void *record = s_latch.mouse.allocation.mapped)
	{
		sequence++;
		*(volatile GfxVkLatchMouse::Words *)record = GfxVkLatchMouse::Words{x, y, (int)sequence, (int)GfxVkLatchMouse_Check(x, y, sequence)};
	}
	Unlock(&s_mouseLock);
}

GfxVkLatchMouse *GfxVkLatch_MouseForTests()
{
	return (GfxVkLatchMouse *)s_latch.mouse.allocation.mapped;
}

void GfxVkLatch_Arm(const GfxVkLatchParms *parms)
{
	if (!GfxVkLatch_Ready() || s_latch.turned)  // a frame has one turn
		return;
	s_latch.parms = *parms;
	s_latch.armed = true;
}

void GfxVkLatch_Disarm()
{
	s_latch.armed = false;
}

bool GfxVkLatch_Armed()
{
	return s_latch.armed;
}

bool GfxVkLatch_Turned()
{
	return s_latch.turned;
}

bool GfxVkLatch_LastTurned()
{
	return s_latch.lastTurned;
}

bool GfxVkLatch_StartsPart()
{
	return !s_latch.job;
}

void GfxVkLatch_Note(VkCommandBuffer cmd, GfxVkUpload *constants, u32 what)
{
	Latch &l = s_latch;
	if (!l.armed || !what)
		return;
	if (l.count == l.capacity)
	{
		const u32 capacity = l.capacity ? l.capacity * 2 : 1024;
		Patch *grown = (Patch *)GfxVkPlatform_Realloc(l.patches, capacity * sizeof(Patch));
		if (!grown)
			return;
		l.patches = grown;
		l.capacity = capacity;
	}
	if (!l.job && !OpenJob(cmd))
		return;
	l.patches[l.count++] = {AddressOf(constants->buffer) + constants->offset, what, 0};
}

void GfxVkLatch_BeforeSend()
{
	Latch &l = s_latch;
	Job *job = l.job;
	if (!job)
		return;
	GfxVkUpload space;
	if (GfxVkUpload_Alloc(l.count * sizeof(Patch), 16, &space))  // without: no groups, and the frame is as the CPU turned it
	{
		memcpy(space.data, l.patches, l.count * sizeof(Patch));
		job->patches = AddressOf(space.buffer) + space.offset;
		job->count = l.count;
		job->groups[0] = (l.count + GROUP - 1) / GROUP;
	}
	job->groups[1] = job->groups[2] = 1;
	job->state = AddressOf(l.state.buffer);
	job->mouse = AddressOf(l.mouse.buffer);
	const GfxVkLatchParms &p = l.parms;
	int now[2] = {p.base[0], p.base[1]};
	if (gfxVkLatch_mouseNow)
		gfxVkLatch_mouseNow(&now[0], &now[1]);
	job->previousTurned = p.previousTurned;
	for (u32 i = 0; i < 2; i++)
	{
		job->base[i] = p.base[i];
		job->fallback[i] = now[i];
		job->perCount[i] = p.perCount[i];
		job->least[i] = p.least[i];
		job->most[i] = p.most[i];
	}
	for (u32 i = 0; i < 3; i++)
	{
		job->up[i] = p.up[i];
		job->side[i] = p.side[i];
	}
	l.job = nullptr;
	l.count = 0;
}

void GfxVkLatch_BeginFrame()
{
	s_latch.lastTurned = s_latch.turned;
	s_latch.armed = s_latch.turned = false;
	s_latch.job = nullptr;
	s_latch.count = 0;
	s_latch.lastBuffer = VK_NULL_HANDLE;  // an address may have gone to another buffer
}
