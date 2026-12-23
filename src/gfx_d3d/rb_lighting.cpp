// Lighting a scene in compute shaders. The bodies are in rb_lighting_bodies.h, shared with the Vulkan versions.

#include "gfx_d3d/rb_lighting_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/rb_lighting.cpp"
#include <t7_static.h>

// 141D5B6F0  gfx_d3d/rb_lighting.cpp
// Binds what the lighting compute shaders read of a view's lights: constants, lists, shadow maps and samplers.
void RB_SetDeferredLightingConstants(char *state, const char *viewInfo)
{
	lighting::SetDeferredConstants<Direct3DCompute>(state, viewInfo);
}

// 141D5DE20  gfx_d3d/rb_lighting.cpp
// Finds which lights, reflection probes and decals reach which part of the view, in screen tiles and steps of depth, one bit
// for each, so that the shaders after it only look at those.
void RB_GpuCullLights(char *state, const char *viewInfo)
{
	lighting::CullLights<Direct3DCompute>(state, viewInfo);
}

// 141D5BA00  gfx_d3d/rb_lighting.cpp
// Points the code textures at what the deferred lighting shaders read: the G-buffer's parts, the reflection probes, the shadow maps,
// ambient occlusion, and the last frame's picture if there are motion vectors.
void RB_SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbufferRenderTarget)
{
	lighting::SetTexturesForDeferred<Direct3DCompute>(state, viewInfo, gbufferRenderTarget);
}

// 141D5BF40  gfx_d3d/rb_lighting.cpp
// Copies the G-buffer's depth and normals out of it, and with that what lighting by tiles needs to know of each tile. Name unknown:
// the PS4 build has it inside RB_DeferredLighting.
void sub_141D5BF40(char *state, const char *data, const char *viewInfo, unsigned short gbufferRenderTarget)
{
	lighting::ResolveGBuffer<Direct3DCompute>(state, data, viewInfo, gbufferRenderTarget);
}

// 141D5CA10  gfx_d3d/rb_lighting.cpp
// Fills the G-buffer, draws the shadow maps and ambient occlusion, and lights the scene from them in compute shaders: every tile
// with one, or each with the one for what is in it.
void RB_DeferredLighting(char *state, char *data, const char *viewInfo)
{
	lighting::DeferredLighting<Direct3DCompute>(state, data, viewInfo);
}
