// Tests of the enhanced build's Vulkan device layer (enhanced/gfx_vk) on a real Vulkan implementation: the software
// driver in CI, any GPU elsewhere. tests/vulkan/run.py builds and runs it under the Khronos validation layer and
// fails on any validation message.
//
//   offscreen:  a compute dispatch fills a texture and a buffer; three draws with different constants, depth and
//               blend states read that texture; the result is read back and compared pixel for pixel. It checks
//               Direct3D's conventions hold (clip-space y up, clockwise front faces), that state is taken from what
//               is bound at the draw, that a second frame builds no new pipeline, that freed memory comes back, and where
//               what the CPU writes for each frame goes with and without Resizable BAR.
//   swapchain:  a window (a headless surface): frames sent in one piece or several are shown in it, its size and V-Sync
//               change, and everything is torn down again. test_layer.cpp looks at what arrives.
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "gfx_device.h"
#include "vk_platform.h"

#include "test.vert.h"
#include "test.frag.h"
#include "test.comp.h"

static int s_failures;

#define CHECK(condition, ...) \
	do \
	{ \
		if (!(condition)) \
		{ \
			s_failures++; \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

struct Vertex
{
	float position[3];
	float color[4];
};

static void CheckPixel(const u8 *pixels, u32 x, u32 y, u8 r, u8 g, u8 b, u8 a, const char *what)
{
	const u8 *p = pixels + (y * 64 + x) * 4;
	CHECK(p[0] == r && p[1] == g && p[2] == b && p[3] == a, "%s at (%u, %u): got %u %u %u %u, expected %u %u %u %u",
		what, x, y, p[0], p[1], p[2], p[3], r, g, b, a);
}

// The software driver takes no notice of a descriptor pool's size. Real ones do, so these answer as they would.
enum { POOL_SETS = 5000 };
static struct { VkDescriptorPool pool; u32 used; } s_pools[16];
static PFN_vkAllocateDescriptorSets s_allocateSets;
static PFN_vkResetDescriptorPool s_resetPool;
static u32 *SetsUsed(VkDescriptorPool pool)
{
	u32 i = 0;
	while (s_pools[i].pool && s_pools[i].pool != pool)
		i++;
	s_pools[i].pool = pool;
	return &s_pools[i].used;
}
static VkResult VKAPI_PTR AllocateSets(VkDevice device, const VkDescriptorSetAllocateInfo *info, VkDescriptorSet *sets)
{
	u32 *used = SetsUsed(info->descriptorPool);
	return ++*used > POOL_SETS ? VK_ERROR_OUT_OF_POOL_MEMORY : s_allocateSets(device, info, sets);
}
static VkResult VKAPI_PTR ResetPool(VkDevice device, VkDescriptorPool pool, VkDescriptorPoolResetFlags flags)
{
	*SetsUsed(pool) = 0;
	return s_resetPool(device, pool, flags);
}

// Where what the CPU writes for each frame goes (P0107), for the memory real GPUs report, and when there is no room there
static void UploadMemory()
{
	const VkMemoryPropertyFlags gpu = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	const VkMemoryPropertyFlags mapped = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	const VkDeviceSize mb = 1 << 20;
	VkPhysicalDeviceMemoryProperties memory = {};
	memory.memoryHeapCount = 3;
	memory.memoryHeaps[0] = {12288 * mb, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT};
	memory.memoryHeaps[1] = {16000 * mb, 0};
	memory.memoryHeaps[2] = {246 * mb, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT};
	memory.memoryTypeCount = 4;
	memory.memoryTypes[0] = {gpu, 0};
	memory.memoryTypes[1] = {mapped, 1};
	memory.memoryTypes[2] = {mapped | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, 1};
	memory.memoryTypes[3] = {gpu | mapped, 2};
	CHECK(GfxVkMemory_UploadRoom(&memory) == 0, "the small window of a card without Resizable BAR is used");
	memory.memoryHeaps[2].size = 256 * mb;
	CHECK(GfxVkMemory_UploadRoom(&memory) == 0, "a 256 MB window is used");
	memory.memoryTypes[3].heapIndex = 0;
	CHECK(GfxVkMemory_UploadRoom(&memory) == 1536 * mb, "Resizable BAR: %llu MB", (unsigned long long)(GfxVkMemory_UploadRoom(&memory) / mb));

	const VkDeviceSize room = gfxVk.uploadRoom;
	CHECK(room, "this driver's memory is the computer's: all of it can be written");
	GfxVkBuffer buffers[2];
	for (u32 i = 0; i < 2; i++)
	{
		gfxVk.uploadRoom = i ? 1 : room;  // no room: the computer's memory, without an error
		gfxVk.error[0] = 0;
		CHECK(GfxVkBuffer_Create(&buffers[i], 100 << 20, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, GFXVK_MEMORY_UPLOAD) && buffers[i].allocation.mapped && !gfxVk.error[0],
			"an upload buffer, %s room: %s", i ? "no" : "with", gfxVk.error);
	}
	gfxVk.uploadRoom = room;
	for (GfxVkBuffer &buffer : buffers)
		GfxVkBuffer_Destroy(&buffer);
}

static int Offscreen()
{
	GfxVkInitParms parms = {};
	parms.validation = true;
	if (!GfxVk_Init(&parms))
	{
		printf("FAIL init: %s\n", gfxVk.error);
		return 1;
	}
	printf("device: %s, Vulkan %u.%u.%u\n", gfxVk.properties.deviceName, VK_API_VERSION_MAJOR(gfxVk.properties.apiVersion),
		VK_API_VERSION_MINOR(gfxVk.properties.apiVersion), VK_API_VERSION_PATCH(gfxVk.properties.apiVersion));
	UploadMemory();
	// a frame's uploads take another chunk when one is full, and the frames after it use them again
	u64 baseline = 0;
	for (u32 i = 0; i < GFXVK_FRAMES * 3; i++)
	{
		GfxVk_BeginFrame();
		GfxVkUpload first, second, large;
		CHECK(GfxVkUpload_Alloc(GFXVK_UPLOAD_CHUNK - 64, 1, &first) && GfxVkUpload_Alloc(128, 1, &second)
			&& GfxVkUpload_Alloc(GFXVK_UPLOAD_CHUNK + 5, 256, &large), "uploads: %s", gfxVk.error);
		CHECK(first.buffer != second.buffer && second.buffer != large.buffer, "chunks");
		memset(large.data, 1, GFXVK_UPLOAD_CHUNK + 5);
		GfxVk_EndFrame();
		if (i == GFXVK_FRAMES - 1)
			baseline = GfxVkMemory_BytesInUse();
	}
	CHECK(GfxVkMemory_BytesInUse() == baseline, "the frames' chunks are not used again");

	GfxVkImage target, depth, texture;
	GfxVkImageParms image = {};
	image.width = image.height = 64;
	image.depth = image.mipLevels = image.arrayLayers = 1;
	image.samples = VK_SAMPLE_COUNT_1_BIT;
	image.format = VK_FORMAT_R8G8B8A8_UNORM;
	image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
		| VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	CHECK(GfxVkImage_Create(&target, &image), "target: %s", gfxVk.error);
	image.format = VK_FORMAT_D32_SFLOAT;
	image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	CHECK(GfxVkImage_Create(&depth, &image), "depth: %s", gfxVk.error);
	image.width = image.height = 8;
	image.format = VK_FORMAT_R8G8B8A8_UNORM;
	image.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	CHECK(GfxVkImage_Create(&texture, &image), "texture: %s", gfxVk.error);

	GfxVkBuffer input, output, readback;
	CHECK(GfxVkBuffer_Create(&input, 64 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, GFXVK_MEMORY_SHARED), "input: %s", gfxVk.error);
	CHECK(GfxVkBuffer_Create(&output, 64 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, GFXVK_MEMORY_SHARED), "output: %s", gfxVk.error);
	CHECK(GfxVkBuffer_Create(&readback, 64 * 64 * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_SHARED), "readback: %s",
		gfxVk.error);
	for (u32 i = 0; i < 64; i++)
		((u32 *)input.allocation.mapped)[i] = i * 7;
	memset(output.allocation.mapped, 0xEE, 64 * 4);

	const GfxVkShaderBinding vsBindings[] = {{1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}};
	const GfxVkShaderBinding psBindings[] = {{2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
		{GFXVK_BINDING_SAMPLER + 0, VK_DESCRIPTOR_TYPE_SAMPLER},
		{GFXVK_BINDING_RESOURCE + 3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE}};
	const GfxVkShaderBinding csBindings[] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
		{GFXVK_BINDING_RESOURCE + 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
		{GFXVK_BINDING_UNORDERED + 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
		{GFXVK_BINDING_UNORDERED + 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER}};
	GfxVkShader *vs = GfxVkShader_Create(GFXVK_VS, test_vert, sizeof(test_vert) / 4, vsBindings, 1, 0);
	GfxVkShader *ps = GfxVkShader_Create(GFXVK_PS, test_frag, sizeof(test_frag) / 4, psBindings, 3, 0);
	GfxVkShader *cs = GfxVkShader_Create(GFXVK_CS, test_comp, sizeof(test_comp) / 4, csBindings, 4, 0);
	CHECK(vs && ps && cs, "shaders: %s", gfxVk.error);
	if (!vs || !ps || !cs)
		return 1;

	GfxVkVertexLayout layoutDesc = {};
	layoutDesc.attributeCount = 2;
	layoutDesc.attributes[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
	layoutDesc.attributes[1] = {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12};
	layoutDesc.streamCount = 1;
	layoutDesc.streamRate[0] = VK_VERTEX_INPUT_RATE_VERTEX;
	const GfxVkVertexLayout *layout = GfxVkVertexLayout_Create(&layoutDesc);

	const VkColorComponentFlags rgba = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT
		| VK_COLOR_COMPONENT_A_BIT;
	GfxVkBlendState blendDesc = {};
	for (u32 i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
		blendDesc.targets[i].colorWriteMask = rgba;
	const GfxVkBlendState *opaque = GfxVkBlendState_Create(&blendDesc);
	for (u32 i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
	{
		blendDesc.targets[i].blendEnable = VK_TRUE;
		blendDesc.targets[i].srcColorBlendFactor = blendDesc.targets[i].dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		blendDesc.targets[i].srcAlphaBlendFactor = blendDesc.targets[i].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		blendDesc.targets[i].colorBlendOp = blendDesc.targets[i].alphaBlendOp = VK_BLEND_OP_ADD;
	}
	const GfxVkBlendState *additive = GfxVkBlendState_Create(&blendDesc);
	GfxVkDepthStencilState depthDesc = {};
	depthDesc.depthTest = depthDesc.depthWrite = true;
	depthDesc.depthCompare = VK_COMPARE_OP_LESS;
	const GfxVkDepthStencilState *depthLess = GfxVkDepthStencilState_Create(&depthDesc);
	depthDesc.depthTest = depthDesc.depthWrite = false;
	depthDesc.depthCompare = VK_COMPARE_OP_ALWAYS;
	const GfxVkDepthStencilState *depthOff = GfxVkDepthStencilState_Create(&depthDesc);
	GfxVkRasterizerState rasterDesc = {};
	rasterDesc.polygonMode = VK_POLYGON_MODE_FILL;
	rasterDesc.cullMode = VK_CULL_MODE_BACK_BIT;  // Direct3D's default: clockwise is the front
	rasterDesc.depthClip = true;
	const GfxVkRasterizerState *cullBack = GfxVkRasterizerState_Create(&rasterDesc);

	VkSamplerCreateInfo samplerInfo = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	samplerInfo.addressModeU = samplerInfo.addressModeV = samplerInfo.addressModeW =
		VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VkSampler sampler = GfxVkSampler_Create(&samplerInfo);

	// Clockwise on screen with clip-space y up, as the game's geometry is: left half; then the upper half.
	const Vertex vertices[] = {
		{{-1, 1, 0.5f}, {1, 1, 1, 1}}, {{0, 1, 0.5f}, {1, 1, 1, 1}},
		{{0, -1, 0.5f}, {1, 1, 1, 1}}, {{-1, -1, 0.5f}, {1, 1, 1, 1}},
		{{-1, 1, 0.5f}, {1, 1, 1, 1}}, {{1, 1, 0.5f}, {1, 1, 1, 1}},
		{{1, 0, 0.5f}, {1, 1, 1, 1}}, {{-1, 0, 0.5f}, {1, 1, 1, 1}},
	};
	const u16 indices[] = {0, 1, 2, 0, 2, 3};
	const int full[4] = {0, 0, 64, 64};
	const float black[4] = {0, 0, 0, 1};
	const float fill[4] = {1.0f, 0.5f, 0.25f, 1.0f};
	const float noOffset[4] = {0, 0, 0, 0};
	const float shifted[4] = {0.5f, 0, 0.25f, 0};
	const float red[4] = {1, 0, 0, 1}, green[4] = {0, 1, 0, 1}, blue[4] = {0, 0, 1, 0};

	u32 pipelinesAfterFirst = 0;
	for (u32 frameIndex = 0; frameIndex < 3; frameIndex++)
	{
		VkCommandBuffer cmd = GfxVk_BeginFrame();
		GfxDevice device;
		device.Begin(cmd);

		device.SetShader(GFXVK_CS, cs);
		CHECK(device.UploadConstants(0, fill, sizeof(fill)), "constants: %s", gfxVk.error);
		device.SetBuffer(GFXVK_CS, 0, &input, 0, 0);
		device.SetUnorderedTexture(GFXVK_CS, 0, &texture, VK_NULL_HANDLE);
		device.SetUnorderedBuffer(GFXVK_CS, 1, &output, 0, 0);
		CHECK(device.Dispatch(2, 2, 1), "dispatch: %s", gfxVk.error);

		GfxVkUpload vertexData, indexData;
		CHECK(GfxVkUpload_Alloc(sizeof(vertices), 4, &vertexData) && GfxVkUpload_Alloc(sizeof(indices), 2, &indexData),
			"upload: %s", gfxVk.error);
		memcpy(vertexData.data, vertices, sizeof(vertices));
		memcpy(indexData.data, indices, sizeof(indices));

		device.ClearColor(&target, black);
		device.ClearDepthStencil(&depth, true, 1.0f, false, 0);
		GfxVkImage *targets[1] = {&target};
		device.SetRenderTargets(1, targets, &depth);
		device.SetViewport(full, 0.0f, 1.0f);
		device.SetScissor(full);
		device.SetShader(GFXVK_VS, vs);
		device.SetShader(GFXVK_PS, ps);
		device.SetVertexLayout(layout);
		device.SetTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
		device.SetVertexBuffer(0, vertexData.buffer, vertexData.offset, sizeof(Vertex));
		device.SetIndexBuffer(indexData.buffer, indexData.offset, VK_INDEX_TYPE_UINT16);
		device.SetSampler(GFXVK_PS, 0, sampler);
		device.SetTexture(GFXVK_PS, 3, &texture, VK_NULL_HANDLE);  // what the dispatch just wrote

		// 1: the left half, red, depth 0.5
		device.SetRenderStates(opaque, depthLess, cullBack, 0);
		device.UploadConstants(1, noOffset, 16);
		device.UploadConstants(2, red, 16);
		CHECK(device.DrawIndexed(6, 1, 0, 0, 0), "draw 1: %s", gfxVk.error);
		// 2: the same quad moved half a screen right and behind (depth 0.75), green: hidden where 1 is
		device.UploadConstants(1, shifted, 16);
		device.UploadConstants(2, green, 16);
		CHECK(device.DrawIndexed(6, 1, 0, 0, 0), "draw 2: %s", gfxVk.error);
		// 3: the upper half, blue added on top, no depth test
		device.SetRenderStates(additive, depthOff, cullBack, 0);
		device.UploadConstants(1, noOffset, 16);
		device.UploadConstants(2, blue, 16);
		CHECK(device.DrawIndexed(6, 1, 0, 4, 0), "draw 3: %s", gfxVk.error);

		device.CopyImageToBuffer(&target, &readback);
		device.End();
		CHECK(GfxVk_EndFrame(), "end frame: %s", gfxVk.error);
		vk.DeviceWaitIdle(gfxVk.device);

		const u8 *pixels = (const u8 *)readback.allocation.mapped;
		CheckPixel(pixels, 8, 8, 255, 0, 64, 255, "red + blue, top left");
		CheckPixel(pixels, 8, 56, 255, 0, 0, 255, "red, bottom left");
		CheckPixel(pixels, 40, 8, 0, 128, 64, 255, "green + blue, top middle");
		CheckPixel(pixels, 40, 56, 0, 128, 0, 255, "green, bottom middle");
		CheckPixel(pixels, 24, 56, 255, 0, 0, 255, "red in front of green");
		CheckPixel(pixels, 60, 8, 0, 0, 64, 255, "blue over the clear, top right");
		CheckPixel(pixels, 60, 56, 0, 0, 0, 255, "the clear, bottom right");
		for (u32 i = 0; i < 64; i++)
		{
			const u32 got = ((const u32 *)output.allocation.mapped)[i];
			CHECK(got == i * 7 * 3 + i, "compute output %u: got %u, expected %u", i, got, i * 22);
		}
		CHECK(device.drawCount == 3 && device.dispatchCount == 1, "counts: %u draws, %u dispatches",
			device.drawCount, device.dispatchCount);
		CHECK(device.pipelineBinds == 2, "pipeline binds: %u, expected 2", device.pipelineBinds);
		CHECK(device.renderPasses == 1, "render passes: %u, expected 1", device.renderPasses);
		if (frameIndex == 0)
			pipelinesAfterFirst = GfxVkPipelines_Count();
		memset(readback.allocation.mapped, 0, 64 * 64 * 4);
		memset(output.allocation.mapped, 0xEE, 64 * 4);
	}
	// More draws than one descriptor pool has room for, each with constants of its own and writing one pixel; and more pipelines than
	// the table starts with (they differ in what they would do to a target that isn't there).
	enum { MANY = 9000, BLENDS = 2100 };  // the software driver has a limit of its own not far above
	static const GfxVkBlendState *blends[BLENDS];
	for (u32 i = 0; i < BLENDS; i++)
	{
		GfxVkBlendState blend = {};
		blend.targets[0].colorWriteMask = rgba;
		for (u32 k = 0; k < 3; k++)
			blend.targets[1 + k].colorWriteMask = (i + 1) >> 4 * k & 15;
		blends[i] = GfxVkBlendState_Create(&blend);
	}
	const u32 pipelinesBefore = GfxVkPipelines_Count();
	CHECK(pipelinesBefore == 2, "pipelines after three frames: %u, expected 2", pipelinesBefore);
	s_allocateSets = vk.AllocateDescriptorSets, s_resetPool = vk.ResetDescriptorPool;
	vk.AllocateDescriptorSets = AllocateSets, vk.ResetDescriptorPool = ResetPool;
	for (u32 pass = 0; pass < 4; pass++)
	{
		GfxDevice device;
		device.Begin(GfxVk_BeginFrame());
		GfxVkUpload vertexData;
		GfxVkUpload_Alloc(sizeof(vertices), 4, &vertexData);
		memcpy(vertexData.data, vertices, sizeof(vertices));
		device.ClearColor(&target, black);
		GfxVkImage *targets[1] = {&target};
		device.SetRenderTargets(1, targets, nullptr);
		device.SetViewport(full, 0.0f, 1.0f);
		device.SetShader(GFXVK_VS, vs);
		device.SetShader(GFXVK_PS, ps);
		device.SetVertexLayout(layout);
		device.SetTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
		device.SetSampler(GFXVK_PS, 0, sampler);
		device.SetTexture(GFXVK_PS, 3, &texture, VK_NULL_HANDLE);
		device.UploadConstants(1, noOffset, 16);
		device.SetVertexBuffer(0, vertexData.buffer, vertexData.offset, sizeof(Vertex));
		GfxVkUpload indexData;
		GfxVkUpload_Alloc(sizeof(indices), 2, &indexData);
		memcpy(indexData.data, indices, sizeof(indices));
		device.SetIndexBuffer(indexData.buffer, indexData.offset, VK_INDEX_TYPE_UINT16);
		for (u32 i = 0; i < MANY; i++)
		{
			const int x = i % 16, y = i / 16 % 32;
			const int one[4] = {x, y, 1, 1};
			const float color[4] = {(float)(i % 251) / 255, 0, 0, 1};
			device.SetScissor(one);
			device.SetRenderStates(blends[i % BLENDS], depthOff, cullBack, 0);
			device.UploadConstants(1, noOffset, 16);
			device.UploadConstants(2, color, 16);
			if (!device.DrawIndexed(6, 1, 0, 0, 0))
			{
				CHECK(false, "draw %u of many: %s", i, gfxVk.error);
				break;
			}
		}
		device.CopyImageToBuffer(&target, &readback);
		device.End();
		CHECK(GfxVk_EndFrame(), "many draws: %s", gfxVk.error);
		vk.DeviceWaitIdle(gfxVk.device);
		for (u32 y = 0; y < 32; y++)
			for (u32 x = 0; x < 16; x++)
			{
				const u32 pixel = y * 16 + x, last = MANY - 1 - (MANY - 1 - pixel) % 512;
				CheckPixel((const u8 *)readback.allocation.mapped, x, y, (u8)(last % 251), 0, 0, 255, "one of many");
			}
		CHECK(GfxVkPipelines_Count() == pipelinesBefore + BLENDS, "%u pipelines", GfxVkPipelines_Count() - pipelinesBefore);
	}
	for (const GfxVkFrame &frame : gfxVk.frames)
		CHECK(frame.descriptorPoolCount == 2, "%u descriptor pools", frame.descriptorPoolCount);  // a set for the pixel shader (slot 2) in each draw, none for slot 1
	vk.AllocateDescriptorSets = s_allocateSets, vk.ResetDescriptorPool = s_resetPool;

	CHECK(pipelinesAfterFirst == 2, "pipelines after the first frame: %u, expected 2", pipelinesAfterFirst);

	// everything freed comes back once the frames that could use it are done
	vk.DeviceWaitIdle(gfxVk.device);
	GfxVkImage_Destroy(&target);
	GfxVkImage_Destroy(&depth);
	GfxVkImage_Destroy(&texture);
	GfxVkBuffer_Destroy(&input);
	GfxVkBuffer_Destroy(&output);
	GfxVkBuffer_Destroy(&readback);
	CHECK(GfxVkMemory_BytesInUse() > baseline, "freed memory was released while a frame could still use it");
	for (u32 i = 0; i < GFXVK_FRAMES + 1; i++)
	{
		GfxVk_BeginFrame();
		GfxVk_EndFrame();
	}
	CHECK(GfxVkMemory_BytesInUse() == baseline, "memory in use: %llu, expected the %llu from before the test",
		GfxVkMemory_BytesInUse(), baseline);

	vk.DeviceWaitIdle(gfxVk.device);
	vk.DestroySampler(gfxVk.device, sampler, nullptr);
	GfxVkShader_Destroy(vs);
	GfxVkShader_Destroy(ps);
	GfxVkShader_Destroy(cs);
	GfxVkPipelines_Shutdown();
	GfxVk_Shutdown();
	return s_failures;
}

// The software driver has no VK_KHR_present_wait. These stand in for one that does.
static PFN_vkQueuePresentKHR s_queuePresent;
static volatile u64 s_shownId;
static VkResult VKAPI_PTR QueuePresent(VkQueue queue, const VkPresentInfoKHR *info)
{
	const VkPresentIdKHR *id = (const VkPresentIdKHR *)info->pNext;
	VkPresentInfoKHR rest = *info;
	rest.pNext = nullptr;
	const VkResult result = s_queuePresent(queue, &rest);
	if (gfxVk.presentWait)
	{
		CHECK(id && id->sType == VK_STRUCTURE_TYPE_PRESENT_ID_KHR && id->swapchainCount == 1 && id->pPresentIds[0] > s_shownId, "a present without its number");
		s_shownId = id->pPresentIds[0];
	}
	else
		CHECK(!id, "a number for a driver that doesn't take any");
	return result;
}
static PFN_vkWaitSemaphores s_waitSemaphores;
static u64 s_waitedId, s_waitedPoint;
static u32 s_displayWaits, s_gpuWaits;
static bool s_tooLate;
static VkResult VKAPI_PTR WaitForPresent(VkDevice device, VkSwapchainKHR swapchain, uint64_t id, uint64_t timeout)
{
	CHECK(device == gfxVk.device && (timeout == 1000000000ull || timeout == 20000000ull) && swapchain == gfxVk.swap.swapchain, "the wait's timeout is %llu", (unsigned long long)timeout);
	CHECK(id <= s_shownId, "waiting for %llu of %llu", (unsigned long long)id, (unsigned long long)s_shownId);
	s_displayWaits++, s_waitedId = id;
	return s_tooLate ? VK_TIMEOUT : VK_SUCCESS;
}
static VkResult VKAPI_PTR WaitSemaphores(VkDevice device, const VkSemaphoreWaitInfo *info, uint64_t timeout)
{
	if (timeout == 1000000000ull)  // a frame's own waits have no end
		s_gpuWaits++, s_waitedPoint = info->pValues[0];
	return s_waitSemaphores(device, info, timeout);
}

static void Frame(GfxVkImage *shown, bool vsync)
{
	static const float color[4] = {0.5f, 0.5f, 0.5f, 1};
	GfxDevice device;
	device.Begin(GfxVk_BeginFrame());
	device.ClearColor(shown, color);
	device.End();
	CHECK(GfxVk_EndFrame(shown, vsync) && GfxVk_LastPresented(), "frame: %s", gfxVk.error);
}

static volatile bool s_waiting;
static void *Waiter(void *)
{
	while (s_waiting)
		GfxVk_WaitForDisplay(0, 20);
	return nullptr;
}

// What a frame's start waits for (GfxVk_WaitForDisplay).
static void DisplayWait(GfxVkImage *shown)
{
	GfxVkSwapChain *swap = &gfxVk.swap;
	s_waitSemaphores = vk.WaitSemaphores, vk.WaitSemaphores = WaitSemaphores;
	s_queuePresent = vk.QueuePresentKHR, vk.QueuePresentKHR = QueuePresent;
	CHECK(!gfxVk.presentWait, "the driver can say when a picture is shown after all: test with it");
	gfxVk.presentWait = true;
	vk.WaitForPresentKHR = WaitForPresent;
	for (u32 vsync = 0; vsync < 2; vsync++)
	{
		Frame(&shown[0], vsync != 0);  // on a swap chain made for it
		s_displayWaits = s_gpuWaits = 0;
		CHECK(GfxVk_WaitForDisplay(1, 1000) && !s_displayWaits && !s_gpuWaits, "nothing before the first picture to wait for");
		Frame(&shown[0], vsync != 0);
		Frame(&shown[0], vsync != 0);
		const u64 last = swap->presented;
		for (u32 ahead = 0; ahead < 3; ahead++)
		{
			s_displayWaits = s_gpuWaits = 0;
			CHECK(GfxVk_WaitForDisplay(ahead, 1000), "%u ahead: too long", ahead);
			if (vsync)
				CHECK(s_displayWaits == 1 && !s_gpuWaits && s_waitedId == last - ahead, "%u ahead: waited for %llu of %llu", ahead, (unsigned long long)s_waitedId, (unsigned long long)last);
			else
				CHECK(!s_displayWaits && s_gpuWaits == 1 && s_waitedPoint == swap->presents[(last - ahead) % GFXVK_PRESENTS].point
					&& s_waitedPoint && (ahead || GfxVk_PointReached(s_waitedPoint)), "%u ahead: waited for %llu", ahead, (unsigned long long)s_waitedPoint);
		}
		s_displayWaits = s_gpuWaits = 0;
		CHECK(GfxVk_WaitForDisplay(3, 1000) && GfxVk_WaitForDisplay(99, 1000) && !s_displayWaits && !s_gpuWaits, "more ahead than there are");
	}
	s_tooLate = true, s_displayWaits = 0;
	CHECK(!GfxVk_WaitForDisplay(1, 1000) && s_displayWaits == 1, "a display that is too late");
	s_tooLate = false;
	CHECK(GfxVk_WaitForDisplay(0, 1000) && s_displayWaits == 1, "pictures given up on are waited for again");
	Frame(&shown[0], true);
	CHECK(GfxVk_WaitForDisplay(1, 1000) && s_displayWaits == 1 && GfxVk_WaitForDisplay(0, 1000) && s_displayWaits == 2, "the next picture is");
	// the game thread waits while the render thread presents and changes the window
	pthread_t thread;
	s_waiting = true;
	pthread_create(&thread, nullptr, Waiter, nullptr);
	for (u32 i = 0; i < 40; i++)
		Frame(&shown[i / 5 & 1], i / 10 & 1);
	s_waiting = false;
	pthread_join(thread, nullptr);
	gfxVk.presentWait = false;  // a driver without it
	Frame(&shown[0], true);
	s_displayWaits = s_gpuWaits = 0;
	CHECK(GfxVk_WaitForDisplay(0, 1000) && !s_displayWaits && s_gpuWaits == 1, "without the extension the GPU is waited for");
	vk.WaitSemaphores = s_waitSemaphores, vk.QueuePresentKHR = s_queuePresent;
}

static int SwapChain()
{
	GfxVkInitParms parms = {};
	parms.validation = true;
	parms.presents = true;
	if (!GfxVk_Init(&parms) || !GfxVk_AttachWindow(nullptr))
	{
		printf("FAIL init: %s\n", gfxVk.error);
		return 1;
	}
	const float colors[2][4] = {{0.1f, 0.2f, 0.3f, 1}, {0.3f, 0.2f, 0.1f, 1}};
	GfxVkImage shown[2];
	for (u32 i = 0; i < 2; i++)
	{
		GfxVkImageParms image = {};
		image.width = 640u << i;
		image.height = 360u << i;
		image.depth = image.mipLevels = image.arrayLayers = 1;
		image.samples = VK_SAMPLE_COUNT_1_BIT;
		image.format = VK_FORMAT_R8G8B8A8_UNORM;
		image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
		CHECK(GfxVkImage_Create(&shown[i], &image), "image: %s", gfxVk.error);
	}
	for (u32 i = 0; i < 12; i++)
	{
		const u32 which = i / 6;
		VkCommandBuffer cmd = GfxVk_BeginFrame();
		GfxDevice device;
		device.Begin(cmd);
		device.ClearColor(&shown[which], colors[i & 1]);
		if (i % 3 == 2)
		{
			device.End();
			device.Continue(GfxVk_SubmitPart(), true);
		}
		device.End();
		CHECK(GfxVk_EndFrame(&shown[which], which != 0) && GfxVk_LastPresented(), "frame %u: %s", i, gfxVk.error);
		CHECK(gfxVk.swap.extent.width == 640u << which && gfxVk.swap.extent.height == 360u << which, "extent");
		if (i % 6 == 0)
			printf("present mode %d, %u images, %ux%u\n", gfxVk.swap.presentMode, gfxVk.swap.imageCount, gfxVk.swap.extent.width,
				gfxVk.swap.extent.height);
	}
	CHECK(gfxVk.swap.presentMode == VK_PRESENT_MODE_FIFO_KHR, "V-Sync on did not pick FIFO");
	DisplayWait(shown);
	GfxVkImage_Destroy(&shown[0]);
	GfxVkImage_Destroy(&shown[1]);
	GfxVk_Shutdown();
	return s_failures;
}

int main(int argc, char **argv)
{
	const bool swapChain = argc > 1 && !strcmp(argv[1], "swapchain");
	const int failures = swapChain ? SwapChain() : Offscreen();
	printf("%s: %s\n", swapChain ? "swapchain" : "offscreen", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
