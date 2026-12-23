// gfx_d3d/rb_postfx.cpp, enhanced: the colour grading table. The body is shared (gfx_d3d/rb_postfx_bodies.h), with the Vulkan version
// too.

#include "gfx_d3d/rb_postfx_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

// 141D5E9B0  gfx_d3d/rb_postfx.cpp
// P0086 (B0130): all of the saturation matrix is set.
void RB_CreateVisionLutCS(char *state, const char *viewInfo)
{
	postfx::CreateVisionLut<Direct3DComputeFixed>(state, viewInfo);
}
