// What the worker threads draw: shadow maps, the depth prepass and the scene's draw lists, each into a context of its own that
// the render thread runs later. Names from the PS4 builds, where these two are in rb_depthprepass.cpp and r_draw_lit.cpp. The
// bodies are in r_workercmds_bodies.h.

#include "gfx_d3d/r_workercmds_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/r_workercmds.cpp"
#include <t7_static.h>

// 141D4A2E0  gfx_d3d/r_workercmds.cpp
// Records one shadow map, or one part of the depth prepass.
void R_DrawDepthCmd(const DrawDepthWorkerCmd *cmd)
{
	workers::DrawDepth<Direct3DCompute>(cmd);
}

// 141D903F0  gfx_d3d/r_workercmds.cpp
// Records one of a view's draw lists, or one worker's share of it.
void R_DrawLitCmd(const DrawLitWorkerCmd *cmd)
{
	workers::DrawLit<Direct3DCompute>(cmd);
}
