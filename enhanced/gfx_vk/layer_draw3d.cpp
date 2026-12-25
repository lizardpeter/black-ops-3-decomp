// Drawing a scene, on Vulkan: rb_draw3d.cpp's functions (layer.h). Their bodies are the original's (gfx_d3d/rb_draw3d_bodies.h).

#include "r_latency.h"
#include "layer_compute.h"

#include "gfx_d3d/rb_draw3d_bodies.h"

namespace gfxvk
{
void RB_RenderVolumetricLights(char *state, const char *, const char *viewInfo, unsigned char mode)
{
	draw3d::RenderVolumetricLights<VulkanCompute>(state, viewInfo, mode);
}

void RB_RenderDownsampledDepthForVolumetricsAfterOIT(char *state, char *data, const char *viewInfo)
{
	draw3d::DownsampleDepthAfterOIT<VulkanCompute>(state, data, viewInfo);
}

void RB_PrepareVolumetricLightingData(char *state, char *data, const char *viewInfo)
{
	draw3d::PrepareVolumetricLighting<VulkanCompute>(state, data, viewInfo);
}

void RB_ApplyVolumetricLights(char *state, char *data, const char *viewInfo)
{
	draw3d::ApplyVolumetricLights<VulkanCompute>(state, data, viewInfo);
}

void RB_StandardDrawCommands(char *state, char *data, char *viewInfo)
{
	R_VkFrameDrawn(data);
	draw3d::StandardDrawCommands<VulkanCompute>(state, data, viewInfo);
}
}
