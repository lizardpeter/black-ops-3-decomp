// What a render state draws through (gfx_context.h).

#include "gfx_context.h"
#include "gfx_format.h"
#include "vk_platform.h"

#include <string.h>

// Binds an object in place of another, holding the new one before letting go of the old.
template <typename T>
static bool Hold(T **slot, T *object)
{
	if (*slot == object)
		return false;
	GfxObject_AddRef(object);
	T *old = *slot;
	*slot = object;
	GfxObject_Release(old);
	return true;
}

void GfxContext::BeginFrame()
{
	VkCommandBuffer commands = GfxVk_BeginFrame();
	if (!begun)
		device.Begin(commands);
	else
		device.Continue(commands);
	begun = true;
	constantCopies = 0;
	constantBytes = 0;
}

bool GfxContext::EndFrame(GfxTextureObject *present, bool vsync)
{
	device.End();
	return GfxVk_EndFrame(present ? &present->image : nullptr, vsync);
}

void GfxContext::Submit()
{
	device.End();
	device.Continue(GfxVk_SubmitPart(), true);
}

void GfxContext::ReleaseAll()
{
	SetTargets(0, nullptr, nullptr);
	for (u32 stage = 0; stage < GFXVK_STAGES; stage++)
	{
		for (u32 slot = 0; slot < GFXVK_RESOURCE_SLOTS; slot++)
			SetView((GfxVkStage)stage, slot, nullptr);
		for (u32 slot = 0; slot < GFXVK_UNORDERED_SLOTS; slot++)
			SetReadWriteView((GfxVkStage)stage, slot, nullptr, ~0u);
		for (u32 slot = 0; slot < GFXVK_CONSTANT_SLOTS; slot++)
			SetConstantBuffer((GfxVkStage)stage, slot, nullptr);
	}
	for (u32 stream = 0; stream < GFXCTX_STREAMS; stream++)
		SetVertexBuffer(stream, nullptr, 0, 0);
	SetIndexBuffer(nullptr);
}

void GfxContext::SetTargets(u32 count, GfxTargetObject *const *colors, GfxTargetObject *depth)
{
	GfxVkTarget newTargets[GFXVK_MAX_COLOR_TARGETS] = {};
	for (u32 i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
	{
		GfxTargetObject *color = i < count ? colors[i] : nullptr;
		if (color)
			newTargets[i] = color->target;
		Hold(&targets[i], color);
	}
	Hold(&depthTarget, depth);
	device.SetRenderTargets(count, newTargets, depth ? &depth->target : nullptr);
}

void GfxContext::SetTargetsOnly(u32 count, GfxTargetObject *const *colors, GfxTargetObject *depth)
{
	SetTargets(count, colors, depth);
	for (u32 slot = 0; slot < GFXVK_UNORDERED_SLOTS; slot++)
		SetReadWriteView(GFXVK_PS, slot, nullptr, ~0u);
}

void GfxContext::SetView(GfxVkStage stage, u32 slot, GfxViewObject *view)
{
	if (!Hold(&views[stage][slot], view))
		return;
	const u64 bit = 1ull << slot;
	if (view && view->resource->kind == GFXOBJ_BUFFER)
		bufferViews[stage] |= bit;
	else
		bufferViews[stage] &= ~bit;
	device.SetResource(stage, slot, view ? GfxViewObject_Use(view) : nullptr);
}

void GfxContext::SetReadWriteView(GfxVkStage stage, u32 slot, GfxViewObject *view, u32 initialCount)
{
	if (view && view->view.counter && initialCount != ~0u)
		device.SetCounter(&view->counter, initialCount);
	if (!Hold(&readWriteViews[stage][slot], view))
		return;
	const u8 bit = (u8)(1u << slot);
	if (view && view->resource->kind == GFXOBJ_BUFFER)
		readWriteBufferViews[stage] |= bit;
	else
		readWriteBufferViews[stage] &= (u8)~bit;
	device.SetUnordered(stage, slot, view ? GfxViewObject_Use(view) : nullptr);
}

void GfxContext::SetSampler(GfxVkStage stage, u32 slot, GfxSamplerObject *sampler)
{
	device.SetSampler(stage, slot, sampler ? sampler->sampler : VK_NULL_HANDLE);
}

void GfxContext::BindConstants(GfxVkStage stage, u32 slot)
{
	GfxBufferObject *buffer = constants[stage][slot];
	if (!buffer)
	{
		device.SetConstants(stage, slot, VK_NULL_HANDLE, 0, 0);
		return;
	}
	if (buffer->constantSlot >= 0)
	{
		if (shared[buffer->constantSlot].frame == gfxVk.frameNumber)
			device.SetConstants(stage, slot, shared[buffer->constantSlot].at.buffer, shared[buffer->constantSlot].at.offset,
				shared[buffer->constantSlot].size);
		return;  // otherwise before the next draw that reads it
	}
	GfxVkBuffer *copy = GfxBufferObject_Use(buffer);
	const u32 most = gfxVk.properties.limits.maxUniformBufferRange;
	device.SetConstants(stage, slot, copy->buffer, 0, buffer->size < most ? buffer->size : most);
}

void GfxContext::SetConstantBuffer(GfxVkStage stage, u32 slot, GfxBufferObject *buffer)
{
	GfxBufferObject *old = constants[stage][slot];
	if (old == buffer)
		return;
	const u16 bit = (u16)(1u << slot);
	if (old && old->constantSlot >= 0)
		shared[old->constantSlot].slots[stage] &= (u16)~bit;
	if (buffer && buffer->constantSlot >= 0)
		shared[buffer->constantSlot].slots[stage] |= bit;
	Hold(&constants[stage][slot], buffer);
	BindConstants(stage, slot);
}

bool GfxContext::WriteSharedConstants(u32 index, const void *data, u32 size)
{
	auto &buffer = shared[index];
	size &= ~15u;  // constant buffers are whole registers
	if (buffer.contentSize != size)
	{
		u8 *contents = (u8 *)GfxVkPlatform_Realloc(buffer.contents, size);
		if (!contents)
			return false;
		buffer.contents = contents;
		buffer.contentSize = size;
		buffer.changedFrom = 0;
		memcpy(contents, data, size);
		return true;
	}
	// the engine marks a buffer changed whenever it sets something in it, often to what it was
	const u64 *from = (const u64 *)data, *old = (const u64 *)buffer.contents;
	u32 at = 0;
	while (at < size && !((from[at / 8] ^ old[at / 8]) | (from[at / 8 + 1] ^ old[at / 8 + 1])))
		at += 16;
	if (at == size)
		return true;
	memcpy(buffer.contents + at, (const u8 *)data + at, size - at);
	if (at < buffer.changedFrom)
		buffer.changedFrom = at;
	return true;
}

// Before a draw or dispatch: a copy for the GPU of each shared constant buffer its shaders read, unless the last one will do.
bool GfxContext::PrepareShared(u32 firstStage, u32 stageCount)
{
	for (u32 index = 0; index < GFXCTX_SHARED_CONSTANTS; index++)
	{
		auto &buffer = shared[index];
		if (!buffer.contents)
			continue;
		u32 needed = 0;
		for (u32 stage = firstStage; stage < firstStage + stageCount; stage++)
			for (u32 slots = buffer.slots[stage]; slots; slots &= slots - 1)
			{
				const u32 read = device.ConstantsRead((GfxVkStage)stage, (u32)__builtin_ctz(slots));
				needed = read > needed ? read : needed;
			}
		if (needed > buffer.contentSize)
			needed = buffer.contentSize;
		if (!needed || (buffer.frame == gfxVk.frameNumber && buffer.size >= needed && buffer.changedFrom >= needed && buffer.copyLatched == buffer.latched))
			continue;
		if (!GfxVkUpload_Alloc(needed, gfxVk.properties.limits.minUniformBufferOffsetAlignment, &buffer.at))
			return false;
		memcpy(buffer.at.data, buffer.contents, needed);
		buffer.size = needed;
		buffer.frame = gfxVk.frameNumber;
		buffer.changedFrom = buffer.contentSize;
		buffer.copyLatched = buffer.latched;
		constantCopies++;
		constantBytes += needed;
		for (u32 stage = 0; stage < GFXVK_STAGES; stage++)
			for (u32 slots = buffer.slots[stage]; slots; slots &= slots - 1)
				device.SetConstants((GfxVkStage)stage, (u32)__builtin_ctz(slots), buffer.at.buffer, buffer.at.offset, needed);
		if (buffer.latched && onLatchedCopy)
			onLatchedCopy(this, index, buffer.contents, needed);
	}
	return true;
}

void GfxContext::SetShader(GfxVkStage stage, GfxShaderObject *shader)
{
	device.SetShader(stage, shader ? shader->shader : nullptr);
}

void GfxContext::SetVertexLayout(GfxVertexLayoutObject *layout)
{
	device.SetVertexLayout(layout ? layout->state : nullptr);
}

void GfxContext::SetStates(GfxBlendObject *blend, GfxDepthStencilObject *depthStencil, GfxRasterizerObject *rasterizer,
	u8 stencilRef)
{
	device.SetRenderStates(blend ? blend->state : nullptr, depthStencil ? depthStencil->state : nullptr,
		rasterizer ? rasterizer->state : nullptr, stencilRef);
}

void GfxContext::SetBlend(GfxBlendObject *blend)
{
	device.SetBlend(blend ? blend->state : nullptr);
}

void GfxContext::SetDepthStencil(GfxDepthStencilObject *depthStencil, u8 stencilRef)
{
	device.SetDepthStencil(depthStencil ? depthStencil->state : nullptr, stencilRef);
}

void GfxContext::SetVertexBuffer(u32 stream, GfxBufferObject *buffer, u32 offset, u32 stride)
{
	Hold(&streams[stream], buffer);
	streamOffsets[stream] = offset;
	streamStrides[stream] = stride;
}

void GfxContext::SetIndexBuffer(GfxBufferObject *buffer)
{
	Hold(&indexBuffer, buffer);
}

// Settles which copy of each buffer the stages read, and notes that this frame reads it.
bool GfxContext::PrepareBuffers(u32 firstStage, u32 stageCount)
{
	for (u32 stage = firstStage; stage < firstStage + stageCount; stage++)
	{
		for (u64 slots = bufferViews[stage]; slots; slots &= slots - 1)
		{
			const u32 slot = (u32)__builtin_ctzll(slots);
			const GfxVkView *view = GfxViewObject_Use(views[stage][slot]);
			if (device.bindings[stage].resources[slot].buffer != view->buffer)
				device.SetResource((GfxVkStage)stage, slot, view);
		}
		for (u32 slots = readWriteBufferViews[stage]; slots; slots &= slots - 1)
			GfxViewObject_Use(readWriteViews[stage][__builtin_ctz(slots)]);
		for (u32 slot = 0; slot < GFXVK_CONSTANT_SLOTS; slot++)
			if (constants[stage][slot] && constants[stage][slot]->constantSlot < 0)
				BindConstants((GfxVkStage)stage, slot);
	}
	return PrepareShared(firstStage, stageCount);
}

bool GfxContext::PrepareDraw()
{
	if (!PrepareBuffers(0, GFXVK_GRAPHICS_STAGES))
		return false;
	for (u32 stream = 0; stream < GFXCTX_STREAMS; stream++)
		device.SetVertexBuffer(stream, streams[stream] ? GfxBufferObject_Use(streams[stream])->buffer : VK_NULL_HANDLE,
			streamOffsets[stream], streamStrides[stream]);
	device.SetIndexBuffer(indexBuffer ? GfxBufferObject_Use(indexBuffer)->buffer : VK_NULL_HANDLE, 0, VK_INDEX_TYPE_UINT16);
	return true;
}

bool GfxContext::DrawIndexed(u32 indexCount, u32 instanceCount, u32 firstIndex, int baseVertex, u32 firstInstance)
{
	if (!PrepareDraw())
		return false;
	return device.DrawIndexed(indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
}

bool GfxContext::DrawIndexedIndirect(GfxBufferObject *arguments, u32 offset)
{
	if (!arguments)
		return false;
	if (!PrepareDraw())
		return false;
	return device.DrawIndexedIndirect(GfxBufferObject_Use(arguments)->buffer, offset);
}

bool GfxContext::Dispatch(u32 x, u32 y, u32 z)
{
	if (!PrepareBuffers(GFXVK_CS, 1))
		return false;
	return device.Dispatch(x, y, z);
}

bool GfxContext::DispatchIndirect(GfxBufferObject *arguments, u32 offset)
{
	if (!arguments)
		return false;
	if (!PrepareBuffers(GFXVK_CS, 1))
		return false;
	return device.DispatchIndirect(GfxBufferObject_Use(arguments)->buffer, offset);
}

bool GfxContext::ClearReadWriteView(GfxViewObject *view, const u32 *values)
{
	if (!view)
		return false;
	const bool zero = !(values[0] | values[1] | values[2] | values[3]);
	const GfxVkView *of = GfxViewObject_Use(view);
	if (of->buffer)
	{
		const bool words = view->texels == VK_FORMAT_UNDEFINED || view->texels == VK_FORMAT_R32_UINT || view->texels == VK_FORMAT_R32_SINT;
		if (!zero && !words)
		{
			GfxVk_SetError("clearing a buffer of small or several values to other than 0", 0);
			return false;
		}
		device.ClearUnordered(of->buffer, of->offset, of->range, values[0]);
		return true;
	}
	if (!zero && (!GfxVkFormat_IsInteger(view->format) || view->format != of->image->format))
	{
		GfxVk_SetError("clearing an image that isn't of integers to integers other than 0", 0);
		return false;
	}
	VkClearColorValue value;
	memcpy(value.uint32, values, sizeof(value.uint32));
	device.ClearUnordered(of->image, &view->range, &value);
	return true;
}
