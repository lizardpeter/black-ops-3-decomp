// The device the renderer draws with, on Vulkan (gfx_device.h).

#include <string.h>

#include "gfx_device.h"

void GfxDevice::Begin(VkCommandBuffer commands)
{
	memset(this, 0, sizeof(*this));
	cmd = commands;
	topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	pipelineDirty = viewportDirty = scissorDirty = stencilDirty = topologyDirty = true;
	vertexDirty = indexDirty = imagesDirty = true;
	for (u32 i = 0; i < GFXVK_STAGES; i++)
		bindings[i].dirty = true;
}

void GfxDevice::End()
{
	EndRendering();
	cmd = VK_NULL_HANDLE;
}

// ---- targets -----------------------------------------------------------------------------------------------
void GfxDevice::SetRenderTargets(u32 count, GfxVkImage *const *images, GfxVkImage *depthImage)
{
	bool same = count == colorCount && depthImage == depth;
	for (u32 i = 0; same && i < count; i++)
		same = images[i] == color[i];
	if (same)
		return;
	EndRendering();
	colorCount = count;
	for (u32 i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
		color[i] = i < count ? images[i] : nullptr;
	depth = depthImage;
	pipelineDirty = true;  // the formats are part of the pipeline
	imagesDirty = true;    // a target may be bound as a texture
}

void GfxDevice::EndRendering()
{
	if (rendering)
	{
		vk.CmdEndRendering(cmd);
		rendering = false;
	}
}

bool GfxDevice::BeginRendering()
{
	if (rendering)
		return true;
	VkRenderingAttachmentInfo colorInfo[GFXVK_MAX_COLOR_TARGETS];
	VkExtent2D area = {0xFFFFFFFF, 0xFFFFFFFF};
	for (u32 i = 0; i < colorCount; i++)
	{
		GfxVkImage_Transition(cmd, color[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
		memset(&colorInfo[i], 0, sizeof(colorInfo[i]));
		colorInfo[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		colorInfo[i].imageView = color[i]->view;
		colorInfo[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		colorInfo[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		colorInfo[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		if (color[i]->extent.width < area.width)
			area.width = color[i]->extent.width;
		if (color[i]->extent.height < area.height)
			area.height = color[i]->extent.height;
	}
	VkRenderingAttachmentInfo depthInfo = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	if (depth)
	{
		GfxVkImage_Transition(cmd, depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
		depthInfo.imageView = depth->view;
		depthInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		depthInfo.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		depthInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		if (depth->extent.width < area.width)
			area.width = depth->extent.width;
		if (depth->extent.height < area.height)
			area.height = depth->extent.height;
	}
	if (!colorCount && !depth)
	{
		GfxVk_SetError("a draw with no render target", 0);
		return false;
	}
	VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
	info.renderArea.extent = area;
	info.layerCount = 1;
	info.colorAttachmentCount = colorCount;
	info.pColorAttachments = colorInfo;
	info.pDepthAttachment = depth ? &depthInfo : nullptr;
	info.pStencilAttachment = depth && (depth->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? &depthInfo : nullptr;
	vk.CmdBeginRendering(cmd, &info);
	rendering = true;
	renderPasses++;
	// dynamic state does not survive into a new render pass instance on every driver: set it again
	viewportDirty = scissorDirty = stencilDirty = topologyDirty = true;
	return true;
}

// Direct3D clears a view whether or not it is bound, so these stand apart from the render pass: any pass in
// progress is ended (the next draw resumes it, keeping what was drawn).
void GfxDevice::ClearColor(GfxVkImage *image, const float *rgba)
{
	EndRendering();
	GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	VkClearColorValue value;
	memcpy(value.float32, rgba, sizeof(value.float32));
	VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0,
		VK_REMAINING_ARRAY_LAYERS};
	vk.CmdClearColorImage(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
	imagesDirty = true;
}

void GfxDevice::ClearDepthStencil(GfxVkImage *image, bool clearDepth, float depthValue, bool clearStencil,
	u8 stencil)
{
	VkImageAspectFlags aspects = 0;
	if (clearDepth)
		aspects |= VK_IMAGE_ASPECT_DEPTH_BIT;
	if (clearStencil)
		aspects |= VK_IMAGE_ASPECT_STENCIL_BIT;
	aspects &= image->aspect;
	if (!aspects)
		return;
	EndRendering();
	GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	VkClearDepthStencilValue value = {depthValue, stencil};
	VkImageSubresourceRange range = {aspects, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
	vk.CmdClearDepthStencilImage(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
	imagesDirty = true;
}

// ---- state -------------------------------------------------------------------------------------------------
// The viewport is given Direct3D's way (y down from the top-left, clip-space y up). Vulkan's clip-space y points
// down, so the viewport is flipped with a negative height: the same pixels, and triangles keep their winding.
void GfxDevice::SetViewport(const int *rect, float minDepth, float maxDepth)
{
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
	scissor.offset.x = rect[0];
	scissor.offset.y = rect[1];
	scissor.extent.width = (u32)rect[2];
	scissor.extent.height = (u32)rect[3];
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
	vertexBuffer[stream] = buffer;
	vertexOffset[stream] = buffer ? offset : 0;
	vertexStride[stream] = stride;
	vertexDirty = true;
}

void GfxDevice::SetIndexBuffer(VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
{
	indexBuffer = buffer;
	indexOffset = offset;
	indexType = type;
	indexDirty = true;
}

// ---- bindings ----------------------------------------------------------------------------------------------
void GfxDevice::SetConstants(GfxVkStage stage, u32 slot, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range)
{
	GfxVkStageBindings *b = &bindings[stage];
	b->constantBuffer[slot] = buffer;
	b->constantOffset[slot] = offset;
	b->constantRange[slot] = range;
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

static bool IsTarget(const GfxVkImage *image, GfxVkImage *const *color, u32 colorCount, const GfxVkImage *depth)
{
	if (image == depth)
		return true;
	for (u32 i = 0; i < colorCount; i++)
		if (color[i] == image)
			return true;
	return false;
}

static VkImageLayout ReadLayout(const GfxVkImage *image)
{
	return image->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
		: VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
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
					layout = ReadLayout(image);
			}
			else if (type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
			{
				image = bindings[stage].unordered[binding - GFXVK_BINDING_UNORDERED].image;
			}
			if (!image || image->layout == layout)
				continue;
			if (graphics && IsTarget(image, color, colorCount, depth))
				continue;
			EndRendering();
			GfxVkImage_Transition(cmd, image, layout);
		}
	}
	return true;
}

bool GfxDevice::BindDescriptors(u32 firstStage, u32 stageCount, VkPipelineBindPoint bindPoint,
	VkPipelineLayout layout)
{
	const bool graphics = firstStage != GFXVK_CS;
	for (u32 stage = firstStage; stage < firstStage + stageCount; stage++)
	{
		const GfxVkShader *shader = shaders[stage];
		GfxVkStageBindings *b = &bindings[stage];
		if (!shader || !b->dirty)
			continue;
		b->dirty = false;
		if (!shader->bindingCount)
			continue;
		VkDescriptorSetAllocateInfo alloc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		alloc.descriptorPool = gfxVk.frames[gfxVk.frame].descriptors;
		alloc.descriptorSetCount = 1;
		alloc.pSetLayouts = &shader->setLayout;
		VkDescriptorSet set;
		VkResult result = vk.AllocateDescriptorSets(gfxVk.device, &alloc, &set);
		if (result != VK_SUCCESS)
		{
			GfxVk_SetError("the frame's descriptor pool is full", result);
			return false;
		}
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
			if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
			{
				buffers[i].buffer = b->constantBuffer[binding];
				buffers[i].offset = b->constantOffset[binding];
				buffers[i].range = b->constantRange[binding];
				if (!buffers[i].buffer)
				{
					buffers[i].offset = 0;
					buffers[i].range = VK_WHOLE_SIZE;
				}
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
				if (image && graphics && IsTarget(image, color, colorCount, depth))
					image = nullptr;
				if (image)
				{
					images[i].imageView = view->imageView ? view->imageView : image->view;
					images[i].imageLayout = sampled ? ReadLayout(image) : VK_IMAGE_LAYOUT_GENERAL;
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
		vk.CmdBindDescriptorSets(cmd, bindPoint, layout, graphics ? stage : 0, 1, &set, 0, nullptr);
		descriptorSets++;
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
			key.colorFormats[i] = color[i]->format;
		key.depthFormat = depth ? depth->format : VK_FORMAT_UNDEFINED;
		key.samples = colorCount ? color[0]->samples : depth ? depth->samples : VK_SAMPLE_COUNT_1_BIT;
		pipeline = GfxVkPipeline_Get(&key, shaders, vertexLayout, blend, depthStencil, rasterizer);
		if (!pipeline)
			return false;
		pipelineDirty = false;
	}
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
				bindings[i].dirty = true;
		}
	}
	if (viewportDirty)
	{
		vk.CmdSetViewport(cmd, 0, 1, &viewport);
		viewportDirty = false;
	}
	if (scissorDirty)
	{
		vk.CmdSetScissor(cmd, 0, 1, &scissor);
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

bool GfxDevice::DrawIndexed(u32 indexCount, u32 instanceCount, u32 firstIndex, int vertexOffsetValue,
	u32 firstInstance)
{
	if (!FlushDraw())
		return false;
	if (indexDirty)
	{
		vk.CmdBindIndexBuffer(cmd, indexBuffer, indexOffset, indexType);
		indexDirty = false;
	}
	vk.CmdDrawIndexed(cmd, indexCount, instanceCount, firstIndex, vertexOffsetValue, firstInstance);
	drawCount++;
	return true;
}

// Compute runs outside the render pass. Direct3D's driver ordered a dispatch against the draws around it; here the
// pass is ended, and the images the shader reads or writes are moved to the layouts it uses them in.
bool GfxDevice::Dispatch(u32 x, u32 y, u32 z)
{
	const GfxVkShader *shader = shaders[GFXVK_CS];
	if (!shader)
	{
		GfxVk_SetError("a dispatch without a compute shader", 0);
		return false;
	}
	EndRendering();
	if (!PrepareImages(GFXVK_CS, 1))
		return false;
	imagesDirty = true;  // what it wrote may be read by the next draw in another layout
	vk.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, shader->computePipeline);
	bindings[GFXVK_CS].dirty = true;
	if (!BindDescriptors(GFXVK_CS, 1, VK_PIPELINE_BIND_POINT_COMPUTE, shader->computeLayout))
		return false;
	vk.CmdDispatch(cmd, x, y, z);
	dispatchCount++;
	return true;
}

void GfxDevice::CopyImageToBuffer(GfxVkImage *image, GfxVkBuffer *buffer)
{
	EndRendering();
	GfxVkImage_Transition(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy region = {};
	region.imageSubresource.aspectMask = image->aspect & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT
		: VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.layerCount = 1;
	region.imageExtent = image->extent;
	vk.CmdCopyImageToBuffer(cmd, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer->buffer, 1, &region);
	imagesDirty = true;
}
