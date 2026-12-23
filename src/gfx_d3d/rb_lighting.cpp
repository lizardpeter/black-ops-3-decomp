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
