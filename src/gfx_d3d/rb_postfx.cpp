// Post effects. Source path from the PS4 builds (gfx_d3d/rb_postfx.cpp), where RB_CreateVisionLutCS is; RB_SetForwardLightingConstants is
// in rb_lighting.cpp there. The bodies are in rb_postfx_bodies.h, shared with the Vulkan versions.

#include "gfx_d3d/rb_postfx_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/rb_postfx.cpp"
#include <t7_static.h>

// 141D5E360  gfx_d3d/rb_postfx.cpp
// Prepares what the post-effect shaders read for a view: uploads its light buffers (141D5B530) and binds their
// constants to slot 2; points code textures at the view's textures, at render targets (the depth target, two
// fixed ones, and the scene target unless it is the one being drawn to), at effect images, and at the per-frame
// surfaces of three tables; sets the code buffers; and binds sampler states 0xA9 and 0xA7 to slots 14 and 13 of
// the compute, pixel, domain and vertex shaders. Name unknown; reached only through a pointer.
// The shadow image's pool handle is checked against the pool entry's generation, but a mismatch then reads
// through a null entry (B0074).
void RB_SetForwardLightingConstants(char *state, const char *viewInfo)
{
	postfx::SetForwardLightingConstants<Direct3DCompute>(state, viewInfo);
}

// 141D62430  gfx_d3d/rb_postfx.cpp
// Moves a view's exposure towards what the picture's brightness asks for, in a compute shader: from the histogram, into the
// view's own small buffer (shared between the GPUs, when there are several of NVIDIA's) and this frame's. Name unknown: the PS4
// build has it inside RB_PostFxChain.
void sub_141D62430(char *state, const char *viewInfo)
{
	postfx::AdaptExposure<Direct3DCompute>(state, viewInfo);
}

// 141D5E9B0  gfx_d3d/rb_postfx.cpp
// Works out a scene's colour grading as a table of 32 x 32 x 32 colours, in a compute shader: from the view's film settings, its
// "active vision" layers, and up to four of the world's own tables mixed.
void RB_CreateVisionLutCS(char *state, const char *viewInfo)
{
	postfx::CreateVisionLut<Direct3DCompute>(state, viewInfo);
}
