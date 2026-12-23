// Drawing a scene on the render thread, and the volumetric lights in it. The bodies are in rb_draw3d_bodies.h, shared with the
// Vulkan versions.

#include "gfx_d3d/rb_draw3d_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/rb_draw3d.cpp"
#include <t7_static.h>

// 141D4BB60  gfx_d3d/rb_draw3d.cpp
// Draws the volumetric lights into their own, smaller target: what the light culling found, or everything in one go (mode 0).
void RB_RenderVolumetricLights(char *state, const char *, const char *viewInfo, unsigned char mode)
{
	draw3d::RenderVolumetricLights<Direct3DCompute>(state, viewInfo, mode);
}

// 141D4C090  gfx_d3d/rb_draw3d.cpp
// Makes the smaller depth buffer for volumetric lights again, now with what order-independent transparency drew.
void RB_RenderDownsampledDepthForVolumetricsAfterOIT(char *state, char *data, const char *viewInfo)
{
	draw3d::DownsampleDepthAfterOIT<Direct3DCompute>(state, data, viewInfo);
}

// 141D4C3F0  gfx_d3d/rb_draw3d.cpp
// Makes the smaller depth buffer, finds which lights reach which part of the view, and works out the light that fog scatters
// into a volume over the view.
void RB_PrepareVolumetricLightingData(char *state, char *data, const char *viewInfo)
{
	draw3d::PrepareVolumetricLighting<Direct3DCompute>(state, data, viewInfo);
}

// 141D4CED0  gfx_d3d/rb_draw3d.cpp
// Draws the volumetric lights and blurs them, one way and then the other, where the depth is alike.
void RB_ApplyVolumetricLights(char *state, char *data, const char *viewInfo)
{
	draw3d::ApplyVolumetricLights<Direct3DCompute>(state, data, viewInfo);
}

// 141D4E220  gfx_d3d/rb_draw3d.cpp
// Draws one scene, for the screen or into an image: uploads what the frontend prepared for it, draws the 2D that goes to images,
// the view's draw lists in order with copies of the picture and the depth between them, the volumetric lights, and last what
// goes over the scene.
void RB_StandardDrawCommands(char *state, char *data, char *viewInfo)
{
	draw3d::StandardDrawCommands<Direct3DCompute>(state, data, viewInfo);
}
