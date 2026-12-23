// Vulkan's side of the compute passes' bodies (gfx_d3d/rb_compute.h).
#pragma once

#include "layer.h"

#include "gfx_d3d/rb_compute.h"

namespace gfxvk
{
struct VulkanCompute
{
	enum { FIXED = 1 };
	static void SetReadWriteView(char *state, unsigned int slot, void *const *view, const unsigned int *initialCount = nullptr)
	{
		if (GfxContext *context = Context(state))
			context->SetReadWriteView(GFXVK_CS, slot, view ? GfxObject_As<GfxViewObject>(*view) : nullptr, initialCount ? *initialCount : ~0u);
	}
	static void SetShader(char *state, void *shader)
	{
		if (GfxContext *context = Context(state))
			context->SetShader(GFXVK_CS, GfxObject_As<GfxShaderObject>(shader));
	}
	static void SetSampler(char *state, MaterialShaderType type, unsigned int slot, unsigned short samplerState)
	{
		GfxVkStage stage;
		GfxContext *context = Context(state);
		if (context && StageOf(type, &stage))
			context->SetSampler(stage, slot, GfxObject_As<GfxSamplerObject>(dx_samplerStates[samplerState]));
	}
	static void Dispatch(char *state, unsigned int x, unsigned int y, unsigned int z)
	{
		if (GfxContext *context = Context(state))
			context->Dispatch(x, y, z);
	}
	static void DispatchIndirect(char *state, void *arguments, unsigned int offset)
	{
		if (GfxContext *context = Context(state))
			context->DispatchIndirect(GfxObject_As<GfxBufferObject>(arguments), offset);
	}
	static void ClearReadWriteView(void *view, const unsigned int *values)
	{
		if (GfxContext *context = GfxObject_As<GfxContext>(dx_context))
			context->ClearReadWriteView(GfxObject_As<GfxViewObject>(view), values);
	}
	static void Unmap(char *, void *) {}  // a mapped buffer stays so
	static void SetBufferView(char *state, unsigned int slot, void *const *view)
	{
		if (GfxContext *context = Context(state))
			context->SetView(GFXVK_CS, slot, GfxObject_As<GfxViewObject>(*view));
	}
	static void BeginOverlap(char *state)
	{
		if (GfxContext *context = Context(state))
			context->device.SetOverlap(true);
	}
	static void EndOverlap(char *state)
	{
		if (GfxContext *context = Context(state))
			context->device.SetOverlap(false);
	}
	// One GPU
	static void BeginShared(void *) {}
	static void EndShared(void *) {}
	static void SetScissor(char *state, const int *rect)
	{
		if (GfxContext *context = Context(state))
			context->device.SetScissor(rect);
	}
};
}
