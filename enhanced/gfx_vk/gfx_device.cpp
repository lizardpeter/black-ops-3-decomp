// The device the renderer draws with, on Vulkan (gfx_device.h).

#include <string.h>

#include "gfx_device.h"

void GfxDevice::Begin(VkCommandBuffer commands)
{
	memset(this, 0, sizeof(*this));
	cmd = commands;
	topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	Continue(commands);
}

void GfxDevice::Continue(VkCommandBuffer commands, bool sameFrame)
{
	cmd = commands;
	rendering = false;
	shaderWrites = false;  // what a frame before this one wrote is ordered by the frames' submission barrier
	boundPipeline = VK_NULL_HANDLE;
	boundLayout = VK_NULL_HANDLE;
	pipelineDirty = viewportDirty = scissorDirty = stencilDirty = topologyDirty = true;
	vertexDirty = indexDirty = imagesDirty = true;
	for (u32 i = 0; i < GFXVK_STAGES; i++)
	{
		bindings[i].dirty |= !sameFrame;  // the last frame's sets are gone
		bindings[i].rebind = true;
	}
	if (!sameFrame)
		drawCount = dispatchCount = pipelineBinds = descriptorSets = renderPasses = 0;
	// the frame before wrote through whatever it liked: one barrier for all of it
	VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(cmd, &dependency);
}

// Begun and ended outside a pass, a query may span any number of them.
void GfxDevice::BeginOcclusion(VkQueryPool query)
{
	EndOcclusion();
	EndRendering();
	vk.CmdResetQueryPool(cmd, query, 0, 1);
	vk.CmdBeginQuery(cmd, query, 0, VK_QUERY_CONTROL_PRECISE_BIT);
	occlusion = query;
}

void GfxDevice::EndOcclusion()
{
	if (!occlusion)
		return;
	EndRendering();
	vk.CmdEndQuery(cmd, occlusion, 0);
	occlusion = VK_NULL_HANDLE;
}

void GfxDevice::End()
{
	EndOcclusion();
	EndRendering();
	cmd = VK_NULL_HANDLE;
}

// ---- targets -----------------------------------------------------------------------------------------------
static GfxVkTarget WholeImage(GfxVkImage *image)
{
	GfxVkTarget target = {};
	if (image)
		target = {image, image->view, image->format, image->extent.width, image->extent.height, image->arrayLayers};
	return target;
}

void GfxDevice::SetRenderTargets(u32 count, GfxVkImage *const *images, GfxVkImage *depthImage)
{
	GfxVkTarget targets[GFXVK_MAX_COLOR_TARGETS];
	for (u32 i = 0; i < count; i++)
		targets[i] = WholeImage(images[i]);
	const GfxVkTarget depthTarget = WholeImage(depthImage);
	SetRenderTargets(count, targets, &depthTarget);
}

void GfxDevice::SetRenderTargets(u32 count, const GfxVkTarget *targets, const GfxVkTarget *depthTarget)
{
	const GfxVkTarget none = {};
	const GfxVkTarget newDepth = depthTarget ? *depthTarget : none;
	bool same = count == colorCount && newDepth.view == depth.view;
	for (u32 i = 0; same && i < count; i++)
		same = targets[i].view == color[i].view;
	if (same)
		return;
	EndRendering();
	colorCount = count;
	for (u32 i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
		color[i] = i < count ? targets[i] : none;
	depth = newDepth;
	pipelineDirty = true;  // the formats are part of the pipeline
	imagesDirty = true;    // a target may be bound as a texture
	for (u32 i = 0; i < GFXVK_GRAPHICS_STAGES; i++)
		bindings[i].dirty = true;  // and reads as empty while it is one
}

void GfxDevice::EndRendering()
{
	if (rendering)
	{
		vk.CmdEndRendering(cmd);
		rendering = false;
	}
}

static void Shrink(VkExtent2D *area, const GfxVkTarget *target)
{
	if (target->width < area->width)
		area->width = target->width;
	if (target->height < area->height)
		area->height = target->height;
}

static VkRenderingAttachmentInfo Attachment(const GfxVkTarget *target, VkImageLayout layout)
{
	VkRenderingAttachmentInfo info = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	info.imageView = target->view;
	info.imageLayout = layout;
	info.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	info.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	return info;
}

bool GfxDevice::BeginRendering()
{
	if (rendering)
		return true;
	VkRenderingAttachmentInfo colorInfo[GFXVK_MAX_COLOR_TARGETS], depthInfo;
	VkExtent2D area = {0xFFFFFFFF, 0xFFFFFFFF};
	for (u32 i = 0; i < colorCount; i++)
	{
		if (color[i].image)
		{
			GfxVkImage_Transition(cmd, color[i].image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			Shrink(&area, &color[i]);
		}
		colorInfo[i] = Attachment(&color[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	}
	if (depth.image)
	{
		GfxVkImage_Transition(cmd, depth.image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
		depthInfo = Attachment(&depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
		Shrink(&area, &depth);
	}
	if (area.width == 0xFFFFFFFF)
	{
		GfxVk_SetError("a draw with no render target", 0);
		return false;
	}
	VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
	info.renderArea.extent = area;
	info.layerCount = 1;
	info.colorAttachmentCount = colorCount;
	info.pColorAttachments = colorInfo;
	info.pDepthAttachment = depth.image ? &depthInfo : nullptr;
	info.pStencilAttachment = depth.image && (depth.image->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? &depthInfo : nullptr;
	vk.CmdBeginRendering(cmd, &info);
	rendering = true;
	renderPasses++;
	// dynamic state does not survive into a new render pass instance on every driver: set it again
	viewportDirty = scissorDirty = stencilDirty = topologyDirty = true;
	return true;
}

// Direct3D clears a view whether or not it is bound, so these stand apart from the draws' render pass: any pass in
// progress is ended (the next draw resumes it, keeping what was drawn). The clear is a pass of its own that starts by
// clearing, so the value goes through the view's format: an sRGB view stores it encoded, as Direct3D does.
void GfxDevice::ClearView(const GfxVkTarget *target, VkImageAspectFlags aspects, const VkClearValue *value)
{
	const bool isColor = aspects & VK_IMAGE_ASPECT_COLOR_BIT;
	const VkImageLayout layout = isColor ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
		: VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	EndRendering();
	WaitForWrites();
	GfxVkImage_Transition(cmd, target->image, layout);
	VkRenderingAttachmentInfo first = Attachment(target, layout), stencil = first;
	first.clearValue = stencil.clearValue = *value;
	if (aspects & (VK_IMAGE_ASPECT_COLOR_BIT | VK_IMAGE_ASPECT_DEPTH_BIT))
		first.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	if (aspects & VK_IMAGE_ASPECT_STENCIL_BIT)
		stencil.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
	info.renderArea.extent = {target->width, target->height};
	info.layerCount = target->layerCount;
	info.colorAttachmentCount = isColor ? 1 : 0;
	info.pColorAttachments = isColor ? &first : nullptr;
	if (!isColor && (target->image->aspect & VK_IMAGE_ASPECT_DEPTH_BIT))
		info.pDepthAttachment = &first;
	if (!isColor && (target->image->aspect & VK_IMAGE_ASPECT_STENCIL_BIT))
		info.pStencilAttachment = &stencil;
	vk.CmdBeginRendering(cmd, &info);
	vk.CmdEndRendering(cmd);
	imagesDirty = true;
}

void GfxDevice::ClearColor(const GfxVkTarget *target, const float *rgba)
{
	VkClearValue value;
	memcpy(value.color.float32, rgba, sizeof(value.color.float32));
	ClearView(target, VK_IMAGE_ASPECT_COLOR_BIT, &value);
}

void GfxDevice::ClearColor(GfxVkImage *image, const float *rgba)
{
	const GfxVkTarget target = WholeImage(image);
	ClearColor(&target, rgba);
}

void GfxDevice::ClearDepthStencil(const GfxVkTarget *target, bool clearDepth, float depthValue, bool clearStencil,
	u8 stencil)
{
	const VkImageAspectFlags aspects = ((clearDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0)
		| (clearStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) & target->image->aspect;
	if (!aspects)
		return;
	VkClearValue value = {};
	value.depthStencil = {depthValue, stencil};
	ClearView(target, aspects, &value);
}

void GfxDevice::ClearDepthStencil(GfxVkImage *image, bool clearDepth, float depthValue, bool clearStencil,
	u8 stencil)
{
	const GfxVkTarget target = WholeImage(image);
	ClearDepthStencil(&target, clearDepth, depthValue, clearStencil, stencil);
}

// Direct3D's driver orders everything a shader wrote through a read-write view against whatever uses it next. Here that is
// one barrier, put in before the next work that could see it. It can't be inside a render pass, so a pass is ended for it.
void GfxDevice::WaitForWrites()
{
	if (!shaderWrites || overlap)
		return;
	EndRendering();
	VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(cmd, &dependency);
	shaderWrites = false;
}

bool GfxDevice::SetOverlap(bool overlapping)
{
	const bool was = overlap;
	// what came before the overlapping work is still waited for
	if (overlapping && !overlap)
		WaitForWrites();
	overlap = overlapping;
	return was;
}

// ---- state -------------------------------------------------------------------------------------------------
// The viewport is given Direct3D's way (y down from the top-left, clip-space y up). Vulkan's clip-space y points
// down, so the viewport is flipped with a negative height: the same pixels, and triangles keep their winding.
void GfxDevice::SetViewport(const int *rect, float minDepth, float maxDepth)
{
	const bool empty = rect[2] <= 0 || rect[3] <= 0;
	if (empty != viewportEmpty)
		scissorDirty = true;
	viewportEmpty = empty;
	viewport.x = (float)rect[0];
	viewport.y = (float)rect[1] + (float)rect[3];
	viewport.width = (float)rect[2];
	viewport.height = -(float)rect[3];
	viewport.minDepth = minDepth;
	viewport.maxDepth = maxDepth;
	viewportDirty = true;
}

void GfxDevice::SetScissor(const int *rect)
{
	// Direct3D takes any rectangle; Vulkan's starts at 0 or later and has no negative size
	const long long right = (long long)rect[0] + rect[2], bottom = (long long)rect[1] + rect[3];
	scissor.offset.x = rect[0] > 0 ? rect[0] : 0;
	scissor.offset.y = rect[1] > 0 ? rect[1] : 0;
	scissor.extent.width = right > scissor.offset.x ? (u32)(right - scissor.offset.x) : 0;
	scissor.extent.height = bottom > scissor.offset.y ? (u32)(bottom - scissor.offset.y) : 0;
	if (scissor.extent.width > 0x7FFFFFFFu - (u32)scissor.offset.x)
		scissor.extent.width = 0x7FFFFFFFu - (u32)scissor.offset.x;
	if (scissor.extent.height > 0x7FFFFFFFu - (u32)scissor.offset.y)
		scissor.extent.height = 0x7FFFFFFFu - (u32)scissor.offset.y;
	scissorDirty = true;
}

void GfxDevice::SetRenderStates(const GfxVkBlendState *newBlend, const GfxVkDepthStencilState *newDepthStencil,
	const GfxVkRasterizerState *newRasterizer, u8 newStencilRef)
{
	if (blend != newBlend || depthStencil != newDepthStencil || rasterizer != newRasterizer)
	{
		blend = newBlend;
		depthStencil = newDepthStencil;
		rasterizer = newRasterizer;
		pipelineDirty = true;
	}
	if (stencilRef != newStencilRef)
	{
		stencilRef = newStencilRef;
		stencilDirty = true;
	}
}

void GfxDevice::SetShader(GfxVkStage stage, const GfxVkShader *shader)
{
	if (shaders[stage] == shader)
		return;
	shaders[stage] = shader;
	bindings[stage].dirty = true;  // its descriptor set is laid out for the shader
	imagesDirty = true;
	if (stage != GFXVK_CS)
		pipelineDirty = true;
}

void GfxDevice::SetVertexLayout(const GfxVkVertexLayout *layout)
{
	if (vertexLayout != layout)
	{
		vertexLayout = layout;
		pipelineDirty = true;
		vertexDirty = true;
	}
}

static u32 TopologyClass(VkPrimitiveTopology topology)
{
	switch (topology)
	{
	case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:
		return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
	case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
	case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:
	case VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY:
	case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY:
		return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
	case VK_PRIMITIVE_TOPOLOGY_PATCH_LIST:
		return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
	default:
		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	}
}

void GfxDevice::SetTopology(VkPrimitiveTopology newTopology)
{
	if (topology == newTopology)
		return;
	if (TopologyClass(topology) != TopologyClass(newTopology))
		pipelineDirty = true;
	topology = newTopology;
	topologyDirty = true;
}

void GfxDevice::SetVertexBuffer(u32 stream, VkBuffer buffer, VkDeviceSize offset, u32 stride)
{
	if (vertexBuffer[stream] == buffer && vertexOffset[stream] == (buffer ? offset : 0) && vertexStride[stream] == stride)
		return;
	vertexBuffer[stream] = buffer;
	vertexOffset[stream] = buffer ? offset : 0;
	vertexStride[stream] = stride;
	vertexDirty = true;
}

void GfxDevice::SetIndexBuffer(VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
{
	if (indexBuffer == buffer && indexOffset == offset && indexType == type)
		return;
	indexBuffer = buffer;
	indexOffset = offset;
	indexType = type;
	indexDirty = true;
}

// ---- bindings ----------------------------------------------------------------------------------------------
void GfxDevice::SetConstants(GfxVkStage stage, u32 slot, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range)
{
	GfxVkStageBindings *b = &bindings[stage];
	if (b->constantBuffer[slot] == buffer && b->constantOffset[slot] == offset && b->constantRange[slot] == range)
		return;
	const bool moved = b->constantBuffer[slot] == buffer && buffer && GfxVkConstants_AreDynamic(stage, slot);
	b->constantBuffer[slot] = buffer;
	b->constantOffset[slot] = offset;
	b->constantRange[slot] = range;
	if (shaders[stage] && !shaders[stage]->constantSizes[slot])
		return;  // it doesn't read it, and another shader has another set
	if (moved)
		b->rebind = true;
	else
		b->dirty = true;
}

bool GfxDevice::UploadConstants(u32 slot, const void *data, u32 size)
{
	GfxVkUpload upload;
	if (!GfxVkUpload_Alloc(size, gfxVk.properties.limits.minUniformBufferOffsetAlignment, &upload))
		return false;
	memcpy(upload.data, data, size);
	for (u32 stage = 0; stage < GFXVK_STAGES; stage++)
		SetConstants((GfxVkStage)stage, slot, upload.buffer, upload.offset, size);
	return true;
}

void GfxDevice::SetSampler(GfxVkStage stage, u32 slot, VkSampler sampler)
{
	if (bindings[stage].samplers[slot] == sampler)
		return;
	bindings[stage].samplers[slot] = sampler;
	bindings[stage].dirty = true;
}

static void SetView(GfxVkView *view, GfxVkImage *image, VkImageView imageView, GfxVkBuffer *buffer,
	VkDeviceSize offset, VkDeviceSize range)
{
	view->image = image;
	view->imageView = imageView;
	view->buffer = buffer;
	view->offset = offset;
	view->range = range;
	view->bufferView = VK_NULL_HANDLE;
	view->counter = nullptr;
}

void GfxDevice::SetTexture(GfxVkStage stage, u32 slot, GfxVkImage *image, VkImageView view)
{
	SetView(&bindings[stage].resources[slot], image, view, nullptr, 0, 0);
	bindings[stage].dirty = true;
	imagesDirty = true;
}

void GfxDevice::SetBuffer(GfxVkStage stage, u32 slot, GfxVkBuffer *buffer, VkDeviceSize offset, VkDeviceSize range)
{
	SetView(&bindings[stage].resources[slot], nullptr, VK_NULL_HANDLE, buffer, offset, range);
	bindings[stage].dirty = true;
}

void GfxDevice::SetTypedBuffer(GfxVkStage stage, u32 slot, VkBufferView view)
{
	SetView(&bindings[stage].resources[slot], nullptr, VK_NULL_HANDLE, nullptr, 0, 0);
	bindings[stage].resources[slot].bufferView = view;
	bindings[stage].dirty = true;
}

void GfxDevice::SetUnorderedTypedBuffer(GfxVkStage stage, u32 slot, VkBufferView view)
{
	SetView(&bindings[stage].unordered[slot], nullptr, VK_NULL_HANDLE, nullptr, 0, 0);
	bindings[stage].unordered[slot].bufferView = view;
	bindings[stage].dirty = true;
}

void GfxDevice::SetUnorderedCounter(GfxVkStage stage, u32 slot, GfxVkBuffer *counter)
{
	bindings[stage].unordered[slot].counter = counter;
	bindings[stage].dirty = true;
}

void GfxDevice::SetUnorderedTexture(GfxVkStage stage, u32 slot, GfxVkImage *image, VkImageView view)
{
	SetView(&bindings[stage].unordered[slot], image, view, nullptr, 0, 0);
	bindings[stage].dirty = true;
	imagesDirty = true;
}

void GfxDevice::SetUnorderedBuffer(GfxVkStage stage, u32 slot, GfxVkBuffer *buffer, VkDeviceSize offset,
	VkDeviceSize range)
{
	SetView(&bindings[stage].unordered[slot], nullptr, VK_NULL_HANDLE, buffer, offset, range);
	bindings[stage].dirty = true;
}

void GfxDevice::SetResource(GfxVkStage stage, u32 slot, const GfxVkView *view)
{
	const GfxVkView none = {};
	bindings[stage].resources[slot] = view ? *view : none;
	bindings[stage].dirty = true;
	imagesDirty = true;
}

void GfxDevice::SetUnordered(GfxVkStage stage, u32 slot, const GfxVkView *view)
{
	const GfxVkView none = {};
	bindings[stage].unordered[slot] = view ? *view : none;
	bindings[stage].dirty = true;
	imagesDirty = true;
}

// Before a write by the GPU's transfers, which don't overlap with shaders whatever SetOverlap says
void GfxDevice::WaitForAllWrites()
{
	EndRendering();
	shaderWrites = true;  // the shaders before may still be counting, or reading
	const bool wasOverlap = overlap;
	overlap = false;
	WaitForWrites();
	overlap = wasOverlap;
}

void GfxDevice::WaitForTransfer()
{
	VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &barrier;
	vk.CmdPipelineBarrier2(cmd, &dependency);
}

void GfxDevice::SetCounter(GfxVkBuffer *counter, u32 value)
{
	WaitForAllWrites();
	vk.CmdFillBuffer(cmd, counter->buffer, 0, 4, value);
	WaitForTransfer();
}

void GfxDevice::ClearUnordered(GfxVkImage *image, const VkImageSubresourceRange *range, const VkClearColorValue *value)
{
	WaitForAllWrites();
	GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	vk.CmdClearColorImage(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, value, 1, range);
	imagesDirty = true;  // its next use moves it to another layout, which waits for this
}

void GfxDevice::ClearUnordered(GfxVkBuffer *buffer, VkDeviceSize offset, VkDeviceSize size, u32 value)
{
	WaitForAllWrites();
	vk.CmdFillBuffer(cmd, buffer->buffer, offset, size, value);
	WaitForTransfer();
}

static bool IsTarget(const GfxVkImage *image, const GfxVkTarget *color, u32 colorCount, const GfxVkTarget *depth)
{
	if (image == depth->image)
		return true;
	for (u32 i = 0; i < colorCount; i++)
		if (color[i].image == image)
			return true;
	return false;
}

// Puts every image the stages' shaders can reach into the layout they read it in. Vulkan allows no layout change
// inside a render pass, so when one is needed the pass is ended first (the draw resumes it). An image that is also
// a current render target is left alone: its slot reads as empty, as Direct3D unbinds such a view.
bool GfxDevice::PrepareImages(u32 firstStage, u32 stageCount)
{
	const bool graphics = firstStage != GFXVK_CS;
	for (u32 stage = firstStage; stage < firstStage + stageCount; stage++)
	{
		const GfxVkShader *shader = shaders[stage];
		if (!shader)
			continue;
		for (u32 i = 0; i < shader->bindingCount; i++)
		{
			const u32 binding = shader->bindings[i].binding;
			const VkDescriptorType type = shader->bindings[i].type;
			GfxVkImage *image = nullptr;
			VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
			if (type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)
			{
				image = bindings[stage].resources[binding - GFXVK_BINDING_RESOURCE].image;
				if (image)
					layout = GfxVkImage_ReadLayout(image);
			}
			else if (type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
			{
				image = bindings[stage].unordered[binding - GFXVK_BINDING_UNORDERED].image;
			}
			if (!image || image->layout == layout)
				continue;
			if (graphics && IsTarget(image, color, colorCount, &depth))
				continue;
			EndRendering();
			GfxVkImage_Transition(cmd, image, layout);
		}
	}
	return true;
}

// How much of a constant buffer the shader is given: what it can read, so that this stays the same from copy to copy.
static VkDeviceSize RangeOf(const GfxVkShader *shader, const GfxVkStageBindings *b, u32 slot)
{
	if (!b->constantBuffer[slot])
		return VK_WHOLE_SIZE;
	const VkDeviceSize size = shader->constantSizes[slot], range = b->constantRange[slot];
	return size != GFXVK_CONSTANTS_ALL && size < range ? size : range;
}

bool GfxDevice::BindDescriptors(u32 firstStage, u32 stageCount, VkPipelineBindPoint bindPoint,
	VkPipelineLayout layout)
{
	const bool graphics = firstStage != GFXVK_CS;
	for (u32 stage = firstStage; stage < firstStage + stageCount; stage++)
	{
		const GfxVkShader *shader = shaders[stage];
		GfxVkStageBindings *b = &bindings[stage];
		if (!shader || !(b->dirty || b->rebind))
			continue;
		if (!shader->bindingCount)
		{
			b->dirty = b->rebind = false;
			continue;
		}
		u32 offsets[GFXVK_CONSTANT_SLOTS], offsetCount = 0;  // by slot, as the bindings go
		for (u32 slot = 0; slot < GFXVK_CONSTANT_SLOTS; slot++)
			if (shader->constantSizes[slot] && GfxVkConstants_AreDynamic((GfxVkStage)stage, slot))
			{
				offsets[offsetCount++] = b->constantBuffer[slot] ? (u32)b->constantOffset[slot] : 0;
				b->dirty |= b->written[slot] != RangeOf(shader, b, slot);
			}
		if (!b->dirty)
		{
			vk.CmdBindDescriptorSets(cmd, bindPoint, layout, graphics ? stage : 0, 1, &b->set, offsetCount, offsets);
			b->rebind = false;
			continue;
		}
		VkDescriptorSet &set = b->set;
		if (!GfxVkDescriptors_Alloc(shader->setLayout, &set))
			return false;
		VkWriteDescriptorSet writes[GFXVK_BINDINGS];
		VkDescriptorImageInfo images[GFXVK_BINDINGS];
		VkDescriptorBufferInfo buffers[GFXVK_BINDINGS];
		// an empty slot is a null descriptor: it reads 0 whatever the shader wants there, and drops what is written
		for (u32 i = 0; i < shader->bindingCount; i++)
		{
			const u32 binding = shader->bindings[i].binding;
			const VkDescriptorType type = shader->bindings[i].type;
			VkWriteDescriptorSet *write = &writes[i];
			memset(write, 0, sizeof(*write));
			write->sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			write->dstSet = set;
			write->dstBinding = binding;
			write->descriptorCount = 1;
			write->descriptorType = type;
			write->pImageInfo = &images[i];
			write->pBufferInfo = &buffers[i];
			memset(&images[i], 0, sizeof(images[i]));
			if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC)
			{
				buffers[i].buffer = b->constantBuffer[binding];
				buffers[i].range = b->written[binding] = RangeOf(shader, b, binding);
				buffers[i].offset = buffers[i].buffer && type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ? b->constantOffset[binding] : 0;
			}
			else if (type == VK_DESCRIPTOR_TYPE_SAMPLER)
			{
				images[i].sampler = b->samplers[binding - GFXVK_BINDING_SAMPLER];
				if (!images[i].sampler)
					images[i].sampler = gfxVk.nullSampler;
			}
			else if (type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE || type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
			{
				const bool sampled = type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
				const GfxVkView *view = sampled ? &b->resources[binding - GFXVK_BINDING_RESOURCE]
					: &b->unordered[binding - GFXVK_BINDING_UNORDERED];
				const GfxVkImage *image = view->image;
				if (image && graphics && IsTarget(image, color, colorCount, &depth))
					image = nullptr;
				if (image)
				{
					images[i].imageView = view->imageView ? view->imageView : image->view;
					images[i].imageLayout = sampled ? GfxVkImage_ReadLayout(image) : VK_IMAGE_LAYOUT_GENERAL;
				}
				else
				{
					images[i].imageView = VK_NULL_HANDLE;
					images[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
				}
			}
			else if (type == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER)
			{
				write->pTexelBufferView = &b->resources[binding - GFXVK_BINDING_RESOURCE].bufferView;
			}
			else if (type == VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER)
			{
				write->pTexelBufferView = &b->unordered[binding - GFXVK_BINDING_UNORDERED].bufferView;
			}
			else if (binding >= GFXVK_BINDING_COUNTER)
			{
				const GfxVkBuffer *counter = b->unordered[binding - GFXVK_BINDING_COUNTER].counter;
				buffers[i].buffer = counter ? counter->buffer : VK_NULL_HANDLE;
				buffers[i].offset = 0;
				buffers[i].range = VK_WHOLE_SIZE;
			}
			else  // storage buffers: t slots read-only, u slots read-write
			{
				const GfxVkView *view = binding >= GFXVK_BINDING_UNORDERED
					? &b->unordered[binding - GFXVK_BINDING_UNORDERED]
					: &b->resources[binding - GFXVK_BINDING_RESOURCE];
				if (view->buffer)
				{
					buffers[i].buffer = view->buffer->buffer;
					buffers[i].offset = view->offset;
					buffers[i].range = view->range ? view->range : VK_WHOLE_SIZE;
				}
				else
				{
					buffers[i].buffer = VK_NULL_HANDLE;
					buffers[i].offset = 0;
					buffers[i].range = VK_WHOLE_SIZE;
				}
			}
		}
		vk.UpdateDescriptorSets(gfxVk.device, shader->bindingCount, writes, 0, nullptr);
		vk.CmdBindDescriptorSets(cmd, bindPoint, layout, graphics ? stage : 0, 1, &set, offsetCount, offsets);
		descriptorSets++;
		b->dirty = b->rebind = false;
	}
	return true;
}

// ---- drawing -----------------------------------------------------------------------------------------------
bool GfxDevice::FlushDraw()
{
	if (!shaders[GFXVK_VS] || !blend || !depthStencil || !rasterizer)
	{
		GfxVk_SetError("a draw without a vertex shader or its state objects", 0);
		return false;
	}
	if (pipelineDirty)
	{
		GfxVkPipelineKey key;
		memset(&key, 0, sizeof(key));
		for (u32 i = 0; i < GFXVK_GRAPHICS_STAGES; i++)
			key.shaders[i] = shaders[i] ? shaders[i]->id : 0;
		key.vertexLayout = vertexLayout ? vertexLayout->id : 0;
		key.blend = blend->id;
		key.depthStencil = depthStencil->id;
		key.rasterizer = rasterizer->id;
		key.topologyClass = TopologyClass(topology);
		key.patchControlPoints = shaders[GFXVK_HS] ? shaders[GFXVK_HS]->patchControlPoints : 0;
		key.colorCount = colorCount;
		for (u32 i = 0; i < colorCount; i++)
			key.colorFormats[i] = color[i].format;  // none: VK_FORMAT_UNDEFINED, and nothing is written
		key.depthFormat = depth.format;
		key.samples = VK_SAMPLE_COUNT_1_BIT;
		for (u32 i = 0; i < colorCount; i++)
			if (color[i].image)
				key.samples = color[i].image->samples;
		if (depth.image)
			key.samples = depth.image->samples;
		pipeline = GfxVkPipeline_Get(&key, shaders, vertexLayout, blend, depthStencil, rasterizer);
		if (!pipeline)
			return false;
		pipelineDirty = false;
	}
	WaitForWrites();
	if (imagesDirty)
	{
		if (!PrepareImages(0, GFXVK_GRAPHICS_STAGES))
			return false;
		imagesDirty = false;
	}
	if (!BeginRendering())
		return false;
	if (boundPipeline != pipeline->pipeline)
	{
		vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
		boundPipeline = pipeline->pipeline;
		pipelineBinds++;
		if (boundLayout != pipeline->layout)
		{
			// sets bound for another layout do not carry over: every stage binds again
			boundLayout = pipeline->layout;
			for (u32 i = 0; i < GFXVK_GRAPHICS_STAGES; i++)
				bindings[i].rebind = true;
		}
	}
	if (viewportDirty)
	{
		VkViewport any = viewport;
		if (viewportEmpty)
			any.width = any.height = 1;  // the scissor is empty too
		vk.CmdSetViewport(cmd, 0, 1, &any);
		viewportDirty = false;
	}
	if (scissorDirty)
	{
		const VkRect2D nothing = {};
		vk.CmdSetScissor(cmd, 0, 1, viewportEmpty ? &nothing : &scissor);
		scissorDirty = false;
	}
	if (stencilDirty)
	{
		vk.CmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, stencilRef);
		stencilDirty = false;
	}
	if (topologyDirty)
	{
		vk.CmdSetPrimitiveTopology(cmd, topology);
		topologyDirty = false;
	}
	if (vertexDirty && vertexLayout && vertexLayout->streamCount)
	{
		VkBuffer streams[GFXVK_VERTEX_STREAMS];
		for (u32 i = 0; i < vertexLayout->streamCount; i++)
			streams[i] = vertexBuffer[i];  // none: a null buffer, which reads 0
		vk.CmdBindVertexBuffers2(cmd, 0, vertexLayout->streamCount, streams, vertexOffset, nullptr, vertexStride);
		vertexDirty = false;
	}
	for (u32 stage = 0; stage < GFXVK_GRAPHICS_STAGES; stage++)
		shaderWrites |= shaders[stage] && shaders[stage]->writes;
	return BindDescriptors(0, GFXVK_GRAPHICS_STAGES, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->layout);
}

bool GfxDevice::Draw(u32 vertexCount, u32 instanceCount, u32 firstVertex, u32 firstInstance)
{
	if (!FlushDraw())
		return false;
	vk.CmdDraw(cmd, vertexCount, instanceCount, firstVertex, firstInstance);
	drawCount++;
	return true;
}

bool GfxDevice::PrepareIndexed()
{
	if (!indexBuffer)
	{
		GfxVk_SetError("an indexed draw without an index buffer", 0);
		return false;
	}
	if (!FlushDraw())
		return false;
	if (indexDirty)
	{
		vk.CmdBindIndexBuffer(cmd, indexBuffer, indexOffset, indexType);
		indexDirty = false;
	}
	return true;
}

bool GfxDevice::DrawIndexedIndirect(VkBuffer arguments, VkDeviceSize offset)
{
	if (!PrepareIndexed())
		return false;
	vk.CmdDrawIndexedIndirect(cmd, arguments, offset, 1, sizeof(VkDrawIndexedIndirectCommand));
	drawCount++;
	return true;
}

bool GfxDevice::DrawIndexed(u32 indexCount, u32 instanceCount, u32 firstIndex, int vertexOffsetValue,
	u32 firstInstance)
{
	if (!PrepareIndexed())
		return false;
	vk.CmdDrawIndexed(cmd, indexCount, instanceCount, firstIndex, vertexOffsetValue, firstInstance);
	drawCount++;
	return true;
}

// Compute runs outside the render pass. Direct3D's driver ordered a dispatch against the draws around it; here the
// pass is ended, and the images the shader reads or writes are moved to the layouts it uses them in.
bool GfxDevice::PrepareDispatch()
{
	const GfxVkShader *shader = shaders[GFXVK_CS];
	if (!shader)
	{
		GfxVk_SetError("a dispatch without a compute shader", 0);
		return false;
	}
	EndRendering();
	WaitForWrites();
	if (!PrepareImages(GFXVK_CS, 1))
		return false;
	imagesDirty = true;  // what it wrote may be read by the next draw in another layout
	vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, shader->computePipeline);
	bindings[GFXVK_CS].rebind = true;
	if (!BindDescriptors(GFXVK_CS, 1, VK_PIPELINE_BIND_POINT_COMPUTE, shader->computeLayout))
		return false;
	shaderWrites |= shader->writes;
	dispatchCount++;
	return true;
}

bool GfxDevice::Dispatch(u32 x, u32 y, u32 z)
{
	if (!PrepareDispatch())
		return false;
	vk.CmdDispatch(cmd, x, y, z);
	return true;
}

// The counts are often what a shader just wrote: the barrier before (WaitForWrites) covers reading them too.
bool GfxDevice::DispatchIndirect(VkBuffer arguments, VkDeviceSize offset)
{
	if (!PrepareDispatch())
		return false;
	vk.CmdDispatchIndirect(cmd, arguments, offset);
	return true;
}

void GfxDevice::CopyImageToBuffer(GfxVkImage *image, GfxVkBuffer *buffer)
{
	EndRendering();
	WaitForWrites();
	GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy region = {};
	region.imageSubresource.aspectMask = image->aspect & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT
		: VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.layerCount = 1;
	region.imageExtent = image->extent;
	vk.CmdCopyImageToBuffer(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer->buffer, 1, &region);
	imagesDirty = true;
}

void GfxDevice::CopyImage(GfxVkImage *to, GfxVkImage *from)
{
	if (to == from)
		return;
	EndRendering();
	WaitForWrites();
	GfxVkImage_Transition(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	GfxVkImage_RecordLevels(cmd, to, 0, from, 0, from->mipLevels < to->mipLevels ? from->mipLevels : to->mipLevels,
		from->arrayLayers < to->arrayLayers ? from->arrayLayers : to->arrayLayers);
	imagesDirty = true;
}

// CopySubresourceRegion for whole mip levels, ordered with the work around it.
void GfxDevice::CopyLevels(GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count)
{
	EndRendering();
	WaitForWrites();
	GfxVkImage_Transition(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	GfxVkImage_RecordLevels(cmd, to, toLevel, from, fromLevel, count);
	imagesDirty = true;
}

void GfxDevice::WriteImage(GfxVkImage *to, VkBuffer from, u32 count, const VkBufferImageCopy *parts)
{
	EndRendering();
	WaitForWrites();
	GfxVkImage_Transition(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	vk.CmdCopyBufferToImage(cmd, from, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, count, parts);
	imagesDirty = true;
}
