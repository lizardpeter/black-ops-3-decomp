// The sun's shadow maps that are kept from frame to frame. The bodies are in rb_sunshadow_bodies.h, shared with the Vulkan versions.

#include "gfx_d3d/rb_sunshadow_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/rb_sunshadow.cpp"
#include <t7_static.h>

// 141D6FB00  gfx_d3d/rb_sunshadow.cpp
// Runs the compute shader in use over a list of tiles. Name unknown.
void sub_141D6FB00(char *state, const GfxShadowTileList *tiles, unsigned int perElement)
{
	sunshadow::DispatchTiles<Direct3DCompute>(state, tiles, perElement);
}

// 141D6FBA0  gfx_d3d/rb_sunshadow.cpp
// Brings one cascade of the kept shadow map up to date: copies tiles that moved, clears those that are to be drawn again, and
// draws what stays into the shadow map.
void RB_SunShadowCacheUpdate(char *state, char *, void *, const char *viewInfo, int part)
{
	sunshadow::UpdateCache<Direct3DCompute>(state, viewInfo, part);
}
