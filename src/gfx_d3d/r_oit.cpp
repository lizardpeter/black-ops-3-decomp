// Order-independent transparency. Source path and names from the PS4 builds (gfx_d3d/r_oit.cpp). The body is in r_oit_bodies.h,
// shared with the Vulkan version.

#include "gfx_d3d/r_oit_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/r_oit.cpp"
#include <t7_static.h>

// 141DC80B0  gfx_d3d/r_oit.cpp
// Puts what was drawn for order-independent transparency, and the particles compute shaders draw, on the picture in one compute
// shader, which also writes the depth and coverage that later passes want.
void R_OIT_Apply(char *state, const char *viewInfo)
{
	oit::Apply<Direct3DCompute>(state, viewInfo);
}
