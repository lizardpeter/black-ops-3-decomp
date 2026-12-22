// Runs one of the game's shaders twice on the software Vulkan driver: as the enhanced build's converter translates it
// (enhanced/gfx_vk/dxbc_convert.cpp), and as vkd3d-shader does, the library Wine's Direct3D uses. Both get the same
// buffers, textures and inputs, and what they write is compared. vkd3d is only the second opinion of this test; nothing
// that ships uses it. tests/vulkan/compare.py runs it, a process per shader, because a shader fed random data may loop
// for ever.
//
//   compare_shaders <file.dxbc> <seed> <comparison textures, hex mask> <comparison samplers, hex mask>
//                   <the vertex shader for a pixel shader, as SPIR-V, or ->
//
// Prints "same", "close <differing> <values>" or "DIFFERENT <differing> <values> <first>", or "skipped <why>".
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vulkan/vulkan_core.h>
#include <vkd3d_shader.h>

#include "dxbc_convert.h"
#include "vk_platform.h"

enum
{
	SIZE = 16,          // textures' width, height and depth
	LAYERS = 12,        // enough for two cubes
	LEVELS = 5,
	TARGET = 16,
	BUFFER = 1 << 18,
	CONSTANTS = 1 << 16,
};

#define VK(call) \
	do \
	{ \
		const VkResult r_ = call; \
		if (r_ != VK_SUCCESS) \
		{ \
			printf("skipped %s, %s: %d\n", s_which, #call, r_); \
			exit(3); \
		} \
	} while (0)

static const char *s_which = "starting";
static VkPhysicalDevice s_gpu;
static VkDevice s_device;
static VkQueue s_queue;
static VkCommandPool s_pool;
static u32 s_hostMemory;

static u32 s_random;
static u32 Random()
{
	s_random ^= s_random << 13;
	s_random ^= s_random >> 17;
	s_random ^= s_random << 5;
	return s_random;
}
static float RandomFloat() { return (float)(Random() & 0xFFFF) / 65535.0f; }

// A word a shader may take for a float, a count or an index. By seed: mostly small integers, or mostly floats.
static u32 RandomWord(u32 seed)
{
	if (Random() % 8 < (seed & 1 ? 6u : 2u))
		return Random() % (seed & 2 ? 4 : 2);
	float value = RandomFloat() * (seed & 2 ? 4.0f : 1.0f) - (seed & 2 ? 1.0f : 0.0f);
	u32 bits;
	memcpy(&bits, &value, 4);
	return bits;
}

static void Start()
{
	const char *const extensions[] = {"VK_EXT_robustness2"};
	VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo instanceInfo = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	instanceInfo.pApplicationInfo = &app;
	VkInstance instance;
	VK(vkCreateInstance(&instanceInfo, nullptr, &instance));
	u32 count = 8;
	VkPhysicalDevice gpus[8];
	vkEnumeratePhysicalDevices(instance, &count, gpus);
	if (!count)
	{
		printf("skipped no Vulkan driver\n");
		exit(3);
	}
	s_gpu = gpus[0];
	static VkPhysicalDeviceRobustness2FeaturesEXT robustness = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	static VkPhysicalDeviceVulkan11Features v11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &robustness};
	static VkPhysicalDeviceVulkan12Features v12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v11};
	static VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &v12};
	VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v13};
	vkGetPhysicalDeviceFeatures2(s_gpu, &features);
	const float priority = 1.0f;
	VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	queue.queueCount = 1;
	queue.pQueuePriorities = &priority;
	VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &features};
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue;
	info.enabledExtensionCount = 1;
	info.ppEnabledExtensionNames = extensions;
	VK(vkCreateDevice(s_gpu, &info, nullptr, &s_device));
	vkGetDeviceQueue(s_device, 0, 0, &s_queue);
	VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
	VK(vkCreateCommandPool(s_device, &pool, nullptr, &s_pool));
	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceMemoryProperties(s_gpu, &memory);
	const VkMemoryPropertyFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	for (u32 i = 0; i < memory.memoryTypeCount; i++)
		if ((memory.memoryTypes[i].propertyFlags & wanted) == wanted)
			s_hostMemory = i;
}

struct Buffer
{
	VkBuffer buffer;
	u32 *words;
	u32 size;
};

static VkDeviceMemory Allocate(VkMemoryRequirements needs)
{
	VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
	info.allocationSize = needs.size;
	info.memoryTypeIndex = s_hostMemory;
	VkDeviceMemory memory;
	VK(vkAllocateMemory(s_device, &info, nullptr, &memory));
	return memory;
}

static Buffer MakeBuffer(u32 size)
{
	Buffer b = {};
	b.size = size;
	VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	info.size = size;
	info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
		VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;
	VK(vkCreateBuffer(s_device, &info, nullptr, &b.buffer));
	VkMemoryRequirements needs;
	vkGetBufferMemoryRequirements(s_device, b.buffer, &needs);
	const VkDeviceMemory memory = Allocate(needs);
	VK(vkBindBufferMemory(s_device, b.buffer, memory, 0));
	VK(vkMapMemory(s_device, memory, 0, VK_WHOLE_SIZE, 0, (void **)&b.words));
	return b;
}

static VkCommandBuffer Begin()
{
	VkCommandBufferAllocateInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
	info.commandPool = s_pool;
	info.commandBufferCount = 1;
	VkCommandBuffer cmd;
	VK(vkAllocateCommandBuffers(s_device, &info, &cmd));
	VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	VK(vkBeginCommandBuffer(cmd, &begin));
	return cmd;
}

static void Submit(VkCommandBuffer cmd)
{
	VK(vkEndCommandBuffer(cmd));
	VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
	info.commandBufferCount = 1;
	info.pCommandBuffers = &cmd;
	VK(vkQueueSubmit(s_queue, 1, &info, VK_NULL_HANDLE));
	VK(vkQueueWaitIdle(s_queue));
}

static void Barrier(VkCommandBuffer cmd)
{
	VkMemoryBarrier all = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
	all.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
	all.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, nullptr, 0,
		nullptr);
}

struct Image
{
	VkImage image;
	VkImageView view;
	VkFormat format;
	VkImageAspectFlags aspect;
	u32 depth, layers, levels, texelWords;
};

// An image in the general layout, with random texels when `seed` isn't ~0.
static Image MakeImage(VkImageViewType viewType, VkFormat format, u32 levels, VkImageUsageFlags usage, u32 seed)
{
	Image m = {};
	m.format = format;
	m.aspect = format == VK_FORMAT_D32_SFLOAT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	m.texelWords = format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_R32_UINT ? 1 : 4;
	const bool volume = viewType == VK_IMAGE_VIEW_TYPE_3D;
	const bool cube = viewType == VK_IMAGE_VIEW_TYPE_CUBE || viewType == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
	m.depth = volume ? SIZE : 1;
	m.layers = viewType == VK_IMAGE_VIEW_TYPE_CUBE ? 6 : viewType == VK_IMAGE_VIEW_TYPE_2D_ARRAY || cube ||
		viewType == VK_IMAGE_VIEW_TYPE_1D_ARRAY ? LAYERS : 1;
	m.levels = levels;
	VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	info.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
	info.imageType = volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
	info.format = format;
	info.extent = {SIZE, SIZE, m.depth};
	info.mipLevels = levels;
	info.arrayLayers = m.layers;
	info.samples = VK_SAMPLE_COUNT_1_BIT;
	info.usage = usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VK(vkCreateImage(s_device, &info, nullptr, &m.image));
	VkMemoryRequirements needs;
	vkGetImageMemoryRequirements(s_device, m.image, &needs);
	VK(vkBindImageMemory(s_device, m.image, Allocate(needs), 0));
	VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	view.image = m.image;
	view.viewType = viewType;
	view.format = format;
	view.subresourceRange = {m.aspect, 0, levels, 0, m.layers};
	VK(vkCreateImageView(s_device, &view, nullptr, &m.view));
	VkCommandBuffer cmd = Begin();
	VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
	barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
	barrier.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
	barrier.image = m.image;
	barrier.subresourceRange = view.subresourceRange;
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
		&barrier);
	for (u32 level = 0; level < levels; level++)
	{
		const u32 side = SIZE >> level ? SIZE >> level : 1, deep = m.depth >> level ? m.depth >> level : 1;
		const u32 words = side * side * deep * m.layers * m.texelWords;
		Buffer data = MakeBuffer(words * 4);
		for (u32 i = 0; i < words; i++)
		{
			const float value = RandomFloat();
			if (seed == ~0u)
				data.words[i] = 0;
			else if (format == VK_FORMAT_R32_UINT || format == VK_FORMAT_R32G32B32A32_UINT)
				data.words[i] = Random() % (seed & 1 ? 4 : 256);
			else
				memcpy(&data.words[i], &value, 4);
		}
		VkBufferImageCopy copy = {};
		copy.imageSubresource = {m.aspect, level, 0, m.layers};
		copy.imageExtent = {side, side, deep};
		vkCmdCopyBufferToImage(cmd, data.buffer, m.image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
	}
	Submit(cmd);
	return m;
}

static Buffer ReadImage(const Image &m)
{
	Buffer data = MakeBuffer(SIZE * SIZE * m.depth * m.layers * m.texelWords * 4);
	VkCommandBuffer cmd = Begin();
	Barrier(cmd);
	VkBufferImageCopy copy = {};
	copy.imageSubresource = {m.aspect, 0, 0, m.layers};
	copy.imageExtent = {SIZE, SIZE, m.depth};
	vkCmdCopyImageToBuffer(cmd, m.image, VK_IMAGE_LAYOUT_GENERAL, data.buffer, 1, &copy);
	Submit(cmd);
	return data;
}

static VkShaderModule Module(const void *code, size_t size)
{
	VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
	info.codeSize = size;
	info.pCode = (const u32 *)code;
	VkShaderModule module;
	VK(vkCreateShaderModule(s_device, &info, nullptr, &module));
	return module;
}

struct Output
{
	Buffer data;
	bool floats;
	const char *what;
	u32 index;
};

struct Run
{
	Output outputs[32];
	u32 count;
};

// What the converter's list doesn't say about a texture: its shape. Read from the shader's own declarations.
struct Declared
{
	u32 dimension, returns;
};
static Declared s_resources[GFXVK_RESOURCE_SLOTS], s_unordered[GFXVK_UNORDERED_SLOTS];
static bool s_atomicUnordered[GFXVK_UNORDERED_SLOTS];

static void ReadDeclarations(const u8 *file)
{
	u32 count;
	memcpy(&count, file + 28, 4);
	for (u32 i = 0; i < count; i++)
	{
		u32 at;
		memcpy(&at, file + 32 + i * 4, 4);
		if (memcmp(file + at, "SHEX", 4) && memcmp(file + at, "SHDR", 4))
			continue;
		const u32 *code = (const u32 *)(file + at + 8);
		for (u32 word = 2; word < code[1];)
		{
			const u32 op = code[word] & 0x7FF, length = op == 53 ? code[word + 1] : code[word] >> 24 & 0x7F;
			if (op == 88)  // dcl_resource t#
				s_resources[code[word + 2] % GFXVK_RESOURCE_SLOTS] = {code[word] >> 11 & 0x1F, code[word + 3] & 0xF};
			if (op == 156)  // dcl_uav_typed u#
				s_unordered[code[word + 2] % GFXVK_UNORDERED_SLOTS] = {code[word] >> 11 & 0x1F, code[word + 3] & 0xF};
			if (op >= 169 && op <= 177 && (code[word + 1] >> 12 & 0xFF) == 30)
				s_atomicUnordered[code[word + 2] % GFXVK_UNORDERED_SLOTS] = true;
			if (op >= 180 && op <= 189)
			{
				// the view is the second operand; find it by its file, past the destination
				for (u32 j = 1; j + 1 < length; j++)
					if ((code[word + j] >> 12 & 0xFF) == 30 && (code[word + j] >> 20 & 3) == 1)
					{
						s_atomicUnordered[code[word + j + 1] % GFXVK_UNORDERED_SLOTS] = true;
						break;
					}
			}
			word += length;
		}
	}
}

static VkImageViewType ViewType(u32 dimension)
{
	switch (dimension)
	{
	case 5:
		return VK_IMAGE_VIEW_TYPE_3D;
	case 6:
		return VK_IMAGE_VIEW_TYPE_CUBE;
	case 8:
		return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
	case 10:
		return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
	default:
		return VK_IMAGE_VIEW_TYPE_2D;
	}
}

static VkShaderModule s_feed;  // the vertex shader compare.py made for this pixel shader's inputs

static void Execute(const DxbcShader &shader, VkShaderModule module, bool reference, u32 seed, u32 compareTextures,
	u32 compareSamplers, Run *run)
{
	s_random = seed * 7919 + 12345;
	VkDescriptorSetLayoutBinding layoutBindings[GFXVK_BINDINGS];
	VkWriteDescriptorSet writes[GFXVK_BINDINGS];
	static VkDescriptorImageInfo images[GFXVK_BINDINGS];
	static VkDescriptorBufferInfo buffers[GFXVK_BINDINGS];
	static VkBufferView views[GFXVK_BINDINGS];
	run->count = 0;
	Image outputImages[GFXVK_BINDINGS];
	u32 outputImageCount = 0;
	const VkShaderStageFlags stage = shader.stage == GFXVK_CS ? VK_SHADER_STAGE_COMPUTE_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
	for (u32 i = 0; i < shader.bindingCount; i++)
	{
		const u32 binding = shader.bindings[i].binding;
		VkDescriptorType type = shader.bindings[i].type;
		VkWriteDescriptorSet &write = writes[i];
		write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		if (type == VK_DESCRIPTOR_TYPE_SAMPLER)
		{
			VkSamplerCreateInfo info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
			const bool linear = binding & 1;
			info.magFilter = info.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
			info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
			info.addressModeU = info.addressModeV = info.addressModeW =
				binding & 2 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
			info.maxLod = VK_LOD_CLAMP_NONE;
			info.compareEnable = compareSamplers >> (binding - GFXVK_BINDING_SAMPLER) & 1;
			info.compareOp = VK_COMPARE_OP_LESS;
			images[i] = {};
			VK(vkCreateSampler(s_device, &info, nullptr, &images[i].sampler));
			write.pImageInfo = &images[i];
		}
		else if (type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE || type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
		{
			const bool storage = type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
			const u32 slot = binding - (storage ? GFXVK_BINDING_UNORDERED : GFXVK_BINDING_RESOURCE);
			const Declared &declared = storage ? s_unordered[slot] : s_resources[slot];
			const bool integers = declared.returns == 4;
			const VkFormat format = storage && s_atomicUnordered[slot] ? VK_FORMAT_R32_UINT
				: integers ? VK_FORMAT_R32G32B32A32_UINT
				: !storage && slot < 64 && (slot < 32 ? compareTextures >> slot & 1 : 0) ? VK_FORMAT_D32_SFLOAT
				: VK_FORMAT_R32G32B32A32_SFLOAT;
			const Image m = MakeImage(ViewType(declared.dimension), format, storage ? 1 : LEVELS,
				storage ? VK_IMAGE_USAGE_STORAGE_BIT : VK_IMAGE_USAGE_SAMPLED_BIT, seed);
			images[i] = {VK_NULL_HANDLE, m.view, VK_IMAGE_LAYOUT_GENERAL};
			write.pImageInfo = &images[i];
			if (storage)
			{
				run->outputs[run->count++] = {{}, !integers, "u image", slot};
				outputImages[outputImageCount++] = m;
			}
		}
		else
		{
			const bool constants = type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			const bool counter = binding >= GFXVK_BINDING_COUNTER;
			Buffer b = MakeBuffer(constants ? CONSTANTS : counter ? 16 : BUFFER);
			for (u32 word = 0; word < b.size / 4; word++)
				b.words[word] = counter ? 3 : RandomWord(seed);
			if (binding >= GFXVK_BINDING_UNORDERED)
				run->outputs[run->count++] = {b, false, counter ? "u counter" : "u buffer", binding};
			const bool typed = type == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER || type == VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
			if (typed || (reference && !constants))
			{
				// vkd3d reads every buffer as a texel buffer of words
				VkBufferViewCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
				info.buffer = b.buffer;
				const u32 returns = binding >= GFXVK_BINDING_UNORDERED ? s_unordered[(binding - GFXVK_BINDING_UNORDERED) & 7].returns
					: s_resources[binding - GFXVK_BINDING_RESOURCE].returns;
				info.format = !typed ? VK_FORMAT_R32_UINT : binding >= GFXVK_BINDING_UNORDERED &&
					s_atomicUnordered[(binding - GFXVK_BINDING_UNORDERED) & 7] ? VK_FORMAT_R32_UINT
					: returns == 4 ? VK_FORMAT_R32G32B32A32_UINT : VK_FORMAT_R32G32B32A32_SFLOAT;
				info.range = VK_WHOLE_SIZE;
				VK(vkCreateBufferView(s_device, &info, nullptr, &views[i]));
				write.pTexelBufferView = &views[i];
				type = binding >= GFXVK_BINDING_UNORDERED ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
					: VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
			}
			else
			{
				buffers[i] = {b.buffer, 0, VK_WHOLE_SIZE};
				write.pBufferInfo = &buffers[i];
			}
		}
		write.dstBinding = binding;
		write.descriptorCount = 1;
		write.descriptorType = type;
		layoutBindings[i] = {binding, type, 1, stage, nullptr};
	}

	VkDescriptorSetLayoutCreateInfo setInfo = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	VkDescriptorSetLayout setLayouts[2];
	VK(vkCreateDescriptorSetLayout(s_device, &setInfo, nullptr, &setLayouts[1]));
	setInfo.bindingCount = shader.bindingCount;
	setInfo.pBindings = layoutBindings;
	VkDescriptorSetLayout full;
	VK(vkCreateDescriptorSetLayout(s_device, &setInfo, nullptr, &full));
	const u32 setIndex = shader.stage == GFXVK_CS ? 0 : shader.stage;
	setLayouts[0] = setIndex ? setLayouts[1] : full;
	if (setIndex)
		setLayouts[1] = full;
	const VkPushConstantRange push = {VK_SHADER_STAGE_VERTEX_BIT, 0, 4};
	VkPipelineLayoutCreateInfo layoutInfo = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	layoutInfo.setLayoutCount = 2;
	layoutInfo.pSetLayouts = setLayouts;
	layoutInfo.pushConstantRangeCount = shader.stage == GFXVK_CS ? 0 : 1;
	layoutInfo.pPushConstantRanges = &push;
	VkPipelineLayout layout;
	VK(vkCreatePipelineLayout(s_device, &layoutInfo, nullptr, &layout));
	VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64}, {VK_DESCRIPTOR_TYPE_SAMPLER, 64},
		{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 128}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 64}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128},
		{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 128}, {VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 64}};
	VkDescriptorPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	poolInfo.maxSets = 1;
	poolInfo.poolSizeCount = 7;
	poolInfo.pPoolSizes = sizes;
	VkDescriptorPool pool;
	VK(vkCreateDescriptorPool(s_device, &poolInfo, nullptr, &pool));
	VkDescriptorSetAllocateInfo setAlloc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	setAlloc.descriptorPool = pool;
	setAlloc.descriptorSetCount = 1;
	setAlloc.pSetLayouts = &full;
	VkDescriptorSet set;
	VK(vkAllocateDescriptorSets(s_device, &setAlloc, &set));
	for (u32 i = 0; i < shader.bindingCount; i++)
		writes[i].dstSet = set;
	vkUpdateDescriptorSets(s_device, shader.bindingCount, writes, 0, nullptr);

	VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
		{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
	stages[0].stage = (VkShaderStageFlagBits)stage;
	stages[0].module = module;
	stages[0].pName = "main";
	VkPipeline pipeline;
	if (shader.stage == GFXVK_CS)
	{
		VkComputePipelineCreateInfo info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		info.stage = stages[0];
		info.layout = layout;
		VK(vkCreateComputePipelines(s_device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
		VkCommandBuffer cmd = Begin();
		Barrier(cmd);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, setIndex, 1, &set, 0, nullptr);
		vkCmdDispatch(cmd, 2, 2, 1);
		Barrier(cmd);
		Submit(cmd);
	}
	else
	{
		const u32 colorCount = shader.outputs ? 32 - __builtin_clz(shader.outputs) : 0;
		Image targets[8], depth = MakeImage(VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_D32_SFLOAT, 1,
			VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, ~0u);
		VkRenderingAttachmentInfo attachments[9] = {};
		VkFormat formats[8];
		for (u32 i = 0; i < colorCount && i < 8; i++)
		{
			formats[i] = VK_FORMAT_R32G32B32A32_SFLOAT;
			targets[i] = MakeImage(VK_IMAGE_VIEW_TYPE_2D, formats[i], 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, ~0u);
			attachments[i] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
			attachments[i].imageView = targets[i].view;
			attachments[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
			attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
			attachments[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
			outputImages[outputImageCount++] = targets[i];
			run->outputs[run->count++] = {{}, true, "target", i};
		}
		attachments[8] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		attachments[8].imageView = depth.view;
		attachments[8].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
		attachments[8].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachments[8].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		outputImages[outputImageCount++] = depth;
		run->outputs[run->count++] = {{}, true, "depth", 0};

		stages[1].stage = VK_SHADER_STAGE_VERTEX_BIT;
		stages[1].module = s_feed;
		stages[1].pName = "main";
		VkPipelineVertexInputStateCreateInfo vertex = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineInputAssemblyStateCreateInfo assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
		const VkViewport viewport = {0, 0, TARGET, TARGET, 0, 1};
		const VkRect2D scissor = {{0, 0}, {TARGET, TARGET}};
		VkPipelineViewportStateCreateInfo viewports = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		viewports.viewportCount = viewports.scissorCount = 1;
		viewports.pViewports = &viewport;
		viewports.pScissors = &scissor;
		VkPipelineRasterizationStateCreateInfo raster = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		raster.lineWidth = 1;
		VkPipelineMultisampleStateCreateInfo samples = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		VkPipelineDepthStencilStateCreateInfo depthState = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
		depthState.depthTestEnable = depthState.depthWriteEnable = VK_TRUE;
		depthState.depthCompareOp = VK_COMPARE_OP_ALWAYS;
		VkPipelineColorBlendAttachmentState blends[8] = {};
		for (VkPipelineColorBlendAttachmentState &b : blends)
			b.colorWriteMask = 0xF;
		VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		blend.attachmentCount = colorCount;
		blend.pAttachments = blends;
		VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		rendering.colorAttachmentCount = colorCount;
		rendering.pColorAttachmentFormats = formats;
		rendering.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
		VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering};
		info.stageCount = 2;
		info.pStages = stages;
		info.pVertexInputState = &vertex;
		info.pInputAssemblyState = &assembly;
		info.pViewportState = &viewports;
		info.pRasterizationState = &raster;
		info.pMultisampleState = &samples;
		info.pDepthStencilState = &depthState;
		info.pColorBlendState = &blend;
		info.layout = layout;
		VK(vkCreateGraphicsPipelines(s_device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
		if (getenv("PROGRESS"))
			fprintf(stderr, "%s: drawing\n", s_which);
		VkCommandBuffer cmd = Begin();
		Barrier(cmd);
		VkRenderingInfo pass = {VK_STRUCTURE_TYPE_RENDERING_INFO};
		pass.renderArea = scissor;
		pass.layerCount = 1;
		pass.colorAttachmentCount = colorCount;
		pass.pColorAttachments = attachments;
		pass.pDepthAttachment = &attachments[8];
		vkCmdBeginRendering(cmd, &pass);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, setIndex, 1, &set, 0, nullptr);
		vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 4, &seed);
		vkCmdDraw(cmd, 4, 1, 0, 0);
		vkCmdEndRendering(cmd);
		Barrier(cmd);
		Submit(cmd);
	}
	u32 image = 0;
	for (u32 i = 0; i < run->count; i++)
		if (!run->outputs[i].data.words)
			run->outputs[i].data = ReadImage(outputImages[image++]);
}

static bool Close(u32 a, u32 b)
{
	if (a == b)
		return true;
	if (!(a & 0x7F800000) && !(b & 0x7F800000))
		return !(a << 1) && !(b << 1);  // small integers written as they are, which as floats are all nearly 0
	float x, y;
	memcpy(&x, &a, 4);
	memcpy(&y, &b, 4);
	if (isnan(x) || isnan(y))
		return isnan(x) && isnan(y);
	return fabsf(x - y) <= 1e-5f + 2e-3f * fmaxf(fabsf(x), fabsf(y));
}

// A reference module as we need it; returns its new length, 0 if it doesn't fit. Adds SignedZeroInfNanPreserve for 32-bit
// floats, and drops the second branch vkd3d-shader 1.2 writes after a block has ended (a continue just before endloop).
// Indices into group-shared memory are limited to its last word, as our translation limits them: random data makes shaders
// index far past it, and the software driver then writes over its own memory.
static u32 PrepareReference(const u32 *from, u32 words, u32 *to, u32 room)
{
	if (words + 20 > room)
		return 0;
	memcpy(to, from, 20);
	u32 at = 5;
	static u32 arrayLength[1 << 18], typeOf[1 << 18], glsl;  // by id: an array's or a group-shared pointer's or variable's length
	u32 next = from[3];
	if (next > 1 << 18)
		return 0;
	for (u32 word = 5; word < words && !glsl; word += from[word] >> 16)
		if ((from[word] & 0xFFFF) == 11 && !strcmp((const char *)&from[word + 2], "GLSL.std.450"))
			glsl = from[word + 1];
	const bool imports = glsl != 0;
	if (!imports)
		glsl = next++;
	bool declared = false, open = true;
	for (u32 word = 5; word < words; word += from[word] >> 16)
	{
		const u32 op = from[word] & 0xFFFF, length = from[word] >> 16;
		if (!length)
			return 0;
		if (op != 17 && !declared)  // past the last OpCapability
		{
			declared = true;
			to[at++] = 2 << 16 | 17;
			to[at++] = 4466;
			to[at++] = 7 << 16 | 10;  // OpExtension
			memcpy(&to[at], "SPV_KHR_float_controls\0", 24);
			at += 6;
			if (!imports && op != 10)  // OpExtInstImport, after the last extension
			{
				to[at++] = 6 << 16 | 11;
				to[at++] = glsl;
				memcpy(&to[at], "GLSL.std.450\0\0\0", 16);
				at += 4;
			}
		}
		if (op == 249 && !open)  // OpBranch
			continue;
		if (op == 248)  // OpLabel
			open = true;
		else if (op >= 249 && op <= 255)
			open = false;
		if (at + length + 32 > room)
			return 0;
		if (op == 43)  // OpConstant
			typeOf[from[word + 2]] = from[word + 1];
		else if (op == 28)  // OpTypeArray
			arrayLength[from[word + 1]] = from[word + 3];
		else if (op == 32 && from[word + 2] == 4)  // OpTypePointer to the group's memory
			arrayLength[from[word + 1]] = arrayLength[from[word + 3]];
		else if (op == 59 && from[word + 3] == 4)  // OpVariable
			arrayLength[from[word + 2]] = arrayLength[from[word + 1]];
		u32 index = 0;
		if ((op == 65 || op == 66) && length == 5 && arrayLength[from[word + 3]])  // OpAccessChain, OpInBoundsAccessChain
		{
			// length - 1 as ~(-length), which needs no constant of its own; then the smaller of that and the index
			const u32 type = typeOf[arrayLength[from[word + 3]]];
			const u32 code[] = {4 << 16 | 126, type, next, arrayLength[from[word + 3]], 4 << 16 | 200, type, next + 1, next,
				7 << 16 | 12, type, next + 2, glsl, 38, from[word + 4], next + 1};
			memcpy(&to[at], code, sizeof(code));
			at += sizeof(code) / 4;
			index = next + 2;
			next += 3;
		}
		memcpy(&to[at], &from[word], length * 4);
		if (index)
			to[at + 4] = index;
		at += length;
		if (op == 15)  // OpEntryPoint: the execution modes follow it
		{
			to[at++] = 4 << 16 | 16;
			to[at++] = from[word + 2];
			to[at++] = 4461;
			to[at++] = 32;
		}
	}
	to[3] = next;
	return at;
}

int main(int argc, char **argv)
{
	if (argc != 6)
		return 2;
	FILE *in = fopen(argv[1], "rb");
	if (!in)
		return 2;
	static u8 file[1 << 22] __attribute__((aligned(16)));
	const u32 size = (u32)fread(file, 1, sizeof(file), in);
	fclose(in);
	const u32 seed = (u32)atoi(argv[2]);
	const u32 compareTextures = (u32)strtoul(argv[3], nullptr, 16), compareSamplers = (u32)strtoul(argv[4], nullptr, 16);
	DxbcShader shader;
	if (!Dxbc_Convert(file, size, &shader))
	{
		printf("DIFFERENT 0 0 not converted: %s (%u)\n", shader.error, shader.errorDetail);
		return 1;
	}
	if (shader.stage != GFXVK_CS && shader.stage != GFXVK_PS)
	{
		printf("skipped stage\n");
		return 3;
	}
	ReadDeclarations(file);

	vkd3d_shader_resource_binding bindings[GFXVK_BINDINGS];
	vkd3d_shader_uav_counter_binding counters[GFXVK_UNORDERED_SLOTS];
	u32 bindingCount = 0, counterCount = 0;
	const u32 set = shader.stage == GFXVK_CS ? 0 : shader.stage;
	for (u32 i = 0; i < shader.bindingCount; i++)
	{
		const u32 binding = shader.bindings[i].binding;
		const VkDescriptorType type = shader.bindings[i].type;
		if (binding >= GFXVK_BINDING_COUNTER)
		{
			counters[counterCount++] = {0, binding - GFXVK_BINDING_COUNTER, VKD3D_SHADER_VISIBILITY_ALL, {set, binding, 1}, 0};
			continue;
		}
		vkd3d_shader_resource_binding &b = bindings[bindingCount++];
		b.type = binding < GFXVK_BINDING_SAMPLER ? VKD3D_SHADER_DESCRIPTOR_TYPE_CBV
			: binding < GFXVK_BINDING_RESOURCE ? VKD3D_SHADER_DESCRIPTOR_TYPE_SAMPLER
			: binding < GFXVK_BINDING_UNORDERED ? VKD3D_SHADER_DESCRIPTOR_TYPE_SRV : VKD3D_SHADER_DESCRIPTOR_TYPE_UAV;
		b.register_space = 0;
		b.register_index = binding < GFXVK_BINDING_SAMPLER ? binding : binding < GFXVK_BINDING_RESOURCE
			? binding - GFXVK_BINDING_SAMPLER : binding < GFXVK_BINDING_UNORDERED ? binding - GFXVK_BINDING_RESOURCE
			: binding - GFXVK_BINDING_UNORDERED;
		b.shader_visibility = VKD3D_SHADER_VISIBILITY_ALL;
		b.flags = type == VK_DESCRIPTOR_TYPE_SAMPLER || type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE || type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
			? VKD3D_SHADER_BINDING_FLAG_IMAGE : VKD3D_SHADER_BINDING_FLAG_BUFFER;
		b.binding = {set, binding, 1};
	}
	vkd3d_shader_interface_info interfaceInfo = {VKD3D_SHADER_STRUCTURE_TYPE_INTERFACE_INFO};
	interfaceInfo.bindings = bindings;
	interfaceInfo.binding_count = bindingCount;
	interfaceInfo.uav_counters = counters;
	interfaceInfo.uav_counter_count = counterCount;
	vkd3d_shader_compile_info compile = {VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO, &interfaceInfo};
	compile.source = {file, size};
	compile.source_type = VKD3D_SHADER_SOURCE_DXBC_TPF;
	compile.target_type = VKD3D_SHADER_TARGET_SPIRV_BINARY;
	vkd3d_shader_code referenceCode;
	compile.log_level = VKD3D_SHADER_LOG_ERROR;
	char *messages = nullptr;
	const int code = vkd3d_shader_compile(&compile, &referenceCode, &messages);
	if (code < 0)
	{
		printf("skipped the reference can't translate it: %d %.*s\n", code, messages ? (int)strcspn(messages, "\n") : 0, messages ? messages : "");
		return 3;
	}

	Start();
	if (shader.stage == GFXVK_PS)
	{
		static u32 feed[1 << 14];
		in = fopen(argv[5], "rb");
		if (!in)
			return 2;
		const size_t feedSize = fread(feed, 1, sizeof(feed), in);
		fclose(in);
		s_feed = Module(feed, feedSize);
	}
	static Run ours, theirs;
	// vkd3d-shader 1.2 also puts a cube array's comparison value into a fifth component of its coordinates, which they
	// don't have, and drivers refuse that: leave the coordinates as they were.
	u32 *spirv = (u32 *)referenceCode.code;
	for (u32 word = 5; word < referenceCode.size / 4; word += spirv[word] >> 16)
	{
		if (spirv[word] != (6 << 16 | 82) || spirv[word + 5] != 4)  // OpCompositeInsert
			continue;
		const u32 coordinates = spirv[word + 4];
		spirv[word] = 4 << 16 | 83;                                  // OpCopyObject
		spirv[word + 3] = coordinates;
		spirv[word + 4] = spirv[word + 5] = 1 << 16;                 // OpNop
	}
	// The same rule for NaN, infinity and -0 as our translation asks for: without it the driver may rewrite the
	// reference's arithmetic, which rounds differently (noise made with frc(dot()) shows that) and loses NaN.
	static u32 ruled[1 << 20];
	const u32 ruledSize = PrepareReference(spirv, (u32)(referenceCode.size / 4), ruled, 1 << 20) * 4;
	if (!ruledSize)
	{
		printf("skipped the reference is too long\n");
		return 3;
	}
	if (const char *dump = getenv("DUMP_REFERENCE"))
	{
		FILE *out = fopen(dump, "wb");
		if (out)
		{
			fwrite(ruled, 1, ruledSize, out);
			fclose(out);
		}
	}
	s_which = "the reference";
	Execute(shader, Module(ruled, ruledSize), true, seed, compareTextures, compareSamplers, &theirs);
	s_which = "ours";
	Execute(shader, Module(shader.spirv, shader.wordCount * 4), false, seed, compareTextures, compareSamplers, &ours);

	u32 differing = 0, values = 0, changed = 0;
	char first[256] = "";
	for (u32 i = 0; i < ours.count; i++)
	{
		const Output &a = ours.outputs[i], &b = theirs.outputs[i];
		for (u32 word = 0; word < a.data.size / 4; word++)
		{
			values++;
			const u32 x = a.data.words[word], y = b.data.words[word];
			changed += y != 0;
			if (Close(x, y))
				continue;
			if (!differing++)
			{
				float fx, fy;
				memcpy(&fx, &x, 4);
				memcpy(&fy, &y, 4);
				snprintf(first, sizeof(first), "%s %u word %u: %08x (%g), reference %08x (%g)", a.what, a.index, word, x, fx, y, fy);
			}
		}
	}
	if (!differing)
		printf("same %u %u\n", changed, values);
	else if (differing * 200 < values && differing < 200)
		printf("close %u %u %s\n", differing, values, first);
	else
		printf("DIFFERENT %u %u %s\n", differing, values, first);
	return differing ? 1 : 0;
}
