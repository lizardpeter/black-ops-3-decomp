// The map's breakable glass: its renderer's memory, buffers and settings. Source path and names from the PS4 builds
// (glass/glass_renderer.cpp).

#include "glass/glass_renderer.h"

#include "glass/glass_renderer_d3d.h"

// 142669A90  glass/glass_renderer.cpp
// GlassRenderer::GlassRenderer. Takes everything from two pieces of memory made for the map; when the vertices don't fit, there are
// fewer of them.
void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses)
{
	return glass::Construct<Direct3DGlass>(self, glasses);
}
