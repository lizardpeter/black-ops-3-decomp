// gfx_d3d/rb_lighting.cpp, enhanced: two of the deferred lighting's functions without the original's mistakes. The bodies are shared
// (gfx_d3d/rb_lighting_bodies.h), with the Vulkan versions too.

#include "gfx_d3d/rb_lighting_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

// 141D5BA00  gfx_d3d/rb_lighting.cpp
// P0084 (B0132): the samplers it sets are noted in the state.
void RB_SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbufferRenderTarget)
{
	lighting::SetTexturesForDeferred<Direct3DComputeFixed>(state, viewInfo, gbufferRenderTarget);
}

// 141D5CA10  gfx_d3d/rb_lighting.cpp
// P0085 (B0131): the clear colour is written into the lights' data before that goes to the GPU, not after.
void RB_DeferredLighting(char *state, char *data, const char *viewInfo)
{
	lighting::DeferredLighting<Direct3DComputeFixed>(state, data, viewInfo);
}
