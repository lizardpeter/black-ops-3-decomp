// The 2D part of a frame and its end, on Vulkan: functions of rb_backend.cpp (layer.h). Their bodies are the original's
// (gfx_d3d/rb_backend_bodies.h).

#include "layer.h"

#include "gfx_d3d/rb_backend_bodies.h"

namespace gfxvk
{
struct VulkanBackend
{
	static void SetScissor(char *state, const int *rect)
	{
		if (GfxContext *context = Context(state))
			context->device.SetScissor(rect);
	}
	static void UnbindIndexBuffer(char *state)
	{
		if (GfxContext *context = Context(state))
			context->SetIndexBuffer(nullptr);
	}
	// The video capture makes the texture it reads with Direct3D (1426848D0): there is none.
	static void CopyCapture(void *)
	{
	}
	static void SetBlend(char *state, void *blendState)
	{
		if (GfxContext *context = Context(state))
			context->SetBlend(GfxObject_As<GfxBlendObject>(blendState));
	}
	static void SetDepthStencil(char *state, void *depthStencilState, unsigned char stencilRef)
	{
		if (GfxContext *context = Context(state))
			context->SetDepthStencil(GfxObject_As<GfxDepthStencilObject>(depthStencilState), stencilRef);
	}
};

void sub_141E0A690(char *state, const char *commands, const char *parts, int which, unsigned short renderTarget)
{
	backend::DrawParts<VulkanBackend>(state, commands, parts, which, renderTarget);
}

void sub_141D46E40()
{
	backend::DrawFrontend2D<VulkanBackend>();
}

void sub_141D469A0(void *, unsigned int flags, void *)
{
	backend::FinishFrame<VulkanBackend>(flags);
}

bool RB_SetUIStencilState(char *state, unsigned char write, unsigned char stencilRef)
{
	return backend::SetUIStencilState<VulkanBackend>(state, write, stencilRef);
}
}
