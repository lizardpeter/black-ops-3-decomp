// Anti-aliasing, the particles compute shaders draw, and order-independent transparency, on Vulkan: functions of rb_antialias.cpp,
// fx_compute_render.cpp and r_oit.cpp (layer.h). Their bodies are the original's (gfx_d3d/rb_antialias_bodies.h and so on).

#include "layer_compute.h"

#include "gfx_d3d/fx_compute_render_bodies.h"
#include "gfx_d3d/r_oit_bodies.h"
#include "gfx_d3d/rb_antialias_bodies.h"

namespace gfxvk
{
void RB_FxFXAA(char *state, const char *viewInfo)
{
	antialias::FXAA<VulkanCompute>(state, viewInfo);
}

bool sub_141D636C0(char *state, const char *viewInfo)
{
	return antialias::SMAAEdges<VulkanCompute>(state, viewInfo);
}

void sub_141D63D80(char *state, char *viewInfo)
{
	antialias::SMAAResolve<VulkanCompute>(state, viewInfo);
}

// The original says that work may overlap from here on, for transparent draws that say so themselves, and nothing takes it back until
// R_OIT_Apply. Here that would leave out the barriers of all the passes in between.
void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo)
{
	computesprite::DispatchLmapGen<VulkanCompute>(state, viewInfo);
	VulkanCompute::EndOverlap(state);
}

// R_OIT_Apply calls this when work may overlap, but each pass here needs what the one before it wrote. Direct3D's drivers still see
// that where it is written one way and read another; here a barrier is all there is.
void FxComputeRender_Dispatch(char *state, const char *viewInfo)
{
	GfxContext *context = Context(state);
	const bool overlap = context && context->device.SetOverlap(false);
	computesprite::DispatchSprites<VulkanCompute>(state, viewInfo);
	if (overlap)
		VulkanCompute::BeginOverlap(state);
}

void R_OIT_Apply(char *state, const char *viewInfo)
{
	oit::Apply<VulkanCompute>(state, viewInfo);
}
}
