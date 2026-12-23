// glass/glass_renderer.cpp, enhanced: the map's breakable glass gets ready also when there is no room for its vertices. The body is
// shared (glass/glass_renderer_bodies.h), with the Vulkan version too.

#include "glass/glass_renderer_d3d.h"

struct Direct3DGlassFixed : Direct3DGlass
{
	enum { FIXED = 1 };
};

// 142669A90  glass/glass_renderer.cpp
// P0083 (B0143): how many vertices fit is worked out once, and can be none, where the original may ask for less and less without end. The
// buffers are then made for one that nothing uses.
void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses)
{
	return glass::Construct<Direct3DGlassFixed>(self, glasses);
}
