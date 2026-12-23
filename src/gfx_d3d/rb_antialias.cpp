// The anti-aliasing passes. The PS4 builds have them in gfx_d3d/rb_postfx.cpp. The bodies are in rb_antialias_bodies.h, shared with
// the Vulkan versions.

#include "gfx_d3d/rb_antialias_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/rb_antialias.cpp"
#include <t7_static.h>

// 141D64900  gfx_d3d/rb_antialias.cpp
// FXAA in compute shaders: lists the pixels on an edge, those to smooth across and those to smooth down, then does only them.
// Nothing for a picture with a side of more than 4096.
void RB_FxFXAA(char *state, const char *viewInfo)
{
	antialias::FXAA<Direct3DCompute>(state, viewInfo);
}

// 141D636C0  gfx_d3d/rb_antialias.cpp
// SMAA's first two passes: finds the edges and lists the pixels on them, then smooths those, down and then across. Always true.
// The first half of the PS4 build's RB_FxSMAA_CS.
bool sub_141D636C0(char *state, const char *viewInfo)
{
	return antialias::SMAAEdges<Direct3DCompute>(state, viewInfo);
}

// 141D63D80  gfx_d3d/rb_antialias.cpp
// SMAA's other passes, by the technique: blends with earlier frames along the motion vectors (T2x), or with the filmic filter, whose
// T2x lists the pixels it leaves to a compute shader. Nothing more for plain SMAA 1x but the constant of how fast old frames fade.
// The second half of the PS4 build's RB_FxSMAA_CS.
void sub_141D63D80(char *state, char *viewInfo)
{
	antialias::SMAAResolve<Direct3DCompute>(state, viewInfo);
}
