// Compute passes of a scene, on Vulkan: functions of rb_lighting.cpp, rb_postfx.cpp and rb_sunshadow.cpp (layer.h). Their bodies are the original's
// (gfx_d3d/rb_lighting_bodies.h and so on).

#include "layer_compute.h"

#include "gfx_d3d/rb_lighting_bodies.h"
#include "gfx_d3d/rb_postfx_bodies.h"
#include "gfx_d3d/rb_sunshadow_bodies.h"

namespace gfxvk
{
void RB_SetForwardLightingConstants(char *state, const char *viewInfo)
{
	postfx::SetForwardLightingConstants<VulkanCompute>(state, viewInfo);
}

void RB_SetDeferredLightingConstants(char *state, const char *viewInfo)
{
	lighting::SetDeferredConstants<VulkanCompute>(state, viewInfo);
}

void RB_GpuCullLights(char *state, const char *viewInfo)
{
	lighting::CullLights<VulkanCompute>(state, viewInfo);
}

void sub_141D62430(char *state, const char *viewInfo)
{
	postfx::AdaptExposure<VulkanCompute>(state, viewInfo);
}

void sub_141D6FB00(char *state, const GfxShadowTileList *tiles, unsigned int perElement)
{
	sunshadow::DispatchTiles<VulkanCompute>(state, tiles, perElement);
}

void RB_SunShadowCacheUpdate(char *state, char *, void *, const char *viewInfo, int part)
{
	sunshadow::UpdateCache<VulkanCompute>(state, viewInfo, part);
}
}
