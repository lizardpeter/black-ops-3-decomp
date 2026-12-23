// Particles that compute shaders light and sort into tiles. Source path and names from the PS4 builds
// (effectscore/fx_compute_render.cpp). The bodies are in gfx_d3d/fx_compute_render_bodies.h, shared with the Vulkan versions.

#include "gfx_d3d/fx_compute_render_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "effectscore/fx_compute_render.cpp"
#include <t7_static.h>

// 14156C5B0  effectscore/fx_compute_render.cpp
// Lights the small light maps, eight texels square, of the particles that asked for one, and forgets them. PS4: the same name.
void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo)
{
	computesprite::DispatchLmapGen<Direct3DCompute>(state, viewInfo);
}

// 14156CD10  effectscore/fx_compute_render.cpp
// Uploads a view's particles in the order they were sorted in, lights them, finds which of them reach each 32 by 32 tile of the
// picture, and binds all that for the shader that draws them (R_OIT_Apply). PS4: the same name.
void FxComputeRender_Dispatch(char *state, const char *viewInfo)
{
	computesprite::DispatchSprites<Direct3DCompute>(state, viewInfo);
}
