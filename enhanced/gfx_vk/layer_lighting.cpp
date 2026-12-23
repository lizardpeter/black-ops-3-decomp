// Deferred lighting and colour grading, on Vulkan: functions of rb_lighting.cpp and rb_postfx.cpp (layer.h). Their bodies are the original's
// (gfx_d3d/rb_lighting_bodies.h, rb_postfx_bodies.h).

#include "layer_compute.h"

#include "gfx_d3d/rb_lighting_bodies.h"
#include "gfx_d3d/rb_postfx_bodies.h"

namespace gfxvk
{
void RB_SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbufferRenderTarget)
{
	lighting::SetTexturesForDeferred<VulkanCompute>(state, viewInfo, gbufferRenderTarget);
}

void sub_141D5BF40(char *state, const char *data, const char *viewInfo, unsigned short gbufferRenderTarget)
{
	lighting::ResolveGBuffer<VulkanCompute>(state, data, viewInfo, gbufferRenderTarget);
}

void RB_DeferredLighting(char *state, char *data, const char *viewInfo)
{
	lighting::DeferredLighting<VulkanCompute>(state, data, viewInfo);
}

void RB_CreateVisionLutCS(char *state, const char *viewInfo)
{
	postfx::CreateVisionLut<VulkanCompute>(state, viewInfo);
}
}
