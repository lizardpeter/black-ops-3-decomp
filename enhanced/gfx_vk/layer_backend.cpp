// The 2D part of a frame and its end, on Vulkan: functions of rb_backend.cpp and rb_query.cpp (layer.h). Their bodies are the original's
// (gfx_d3d/rb_backend_bodies.h, rb_query_bodies.h).

#include "layer.h"
#include "r_latency.h"

#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_query_bodies.h"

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
	static void UnbindPixelShader(char *state)
	{
		if (GfxContext *context = Context(state))
			context->SetShader(GFXVK_PS, nullptr);
	}
	static void UnbindVertexShader(char *state)
	{
		if (GfxContext *context = Context(state))
			context->SetShader(GFXVK_VS, nullptr);
	}
	static void UnbindInputLayout(char *state)
	{
		if (GfxContext *context = Context(state))
			context->SetVertexLayout(nullptr);
	}
	static void CopyCapture(void *targetView)
	{
		gfxvk::CopyCapture(targetView);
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
	R_VkFrameDrawn(backEndData);
	backend::DrawFrontend2D<VulkanBackend>();
}

void sub_141D469A0(void *, unsigned int flags, void *)
{
	backend::FinishFrame<VulkanBackend>(flags);
}

void sub_1414E03E0()
{
	backend::UnbindAssets<VulkanBackend>();
}

bool RB_SetUIStencilState(char *state, unsigned char write, unsigned char stencilRef)
{
	return backend::SetUIStencilState<VulkanBackend>(state, write, stencilRef);
}

// ---- rb_query.cpp ----------------------------------------------------------------------------------------------
struct VulkanQuery
{
	static void BeginQuery(void *query)
	{
		GfxQueryObject *object = GfxObject_As<GfxQueryObject>(query);
		GfxContext *context = GfxObject_As<GfxContext>(dx_context);
		if (object && object->pool && context)
			context->device.BeginOcclusion(object->pool);
	}
};

void RB_DrawOcclusionQuerySprite(char *state, OcclusionQuery *occlusionQuery)
{
	query::DrawSprite<VulkanQuery>(state, occlusionQuery);
}
}
