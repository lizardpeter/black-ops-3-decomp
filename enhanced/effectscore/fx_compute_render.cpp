// effectscore/fx_compute_render.cpp, enhanced: the driver is told that work may overlap only where it may. The bodies are shared
// (gfx_d3d/fx_compute_render_bodies.h), with the Vulkan versions too; the samplers they set are noted in the state (B0132).

#include "gfx_d3d/fx_compute_render_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

// 14156C5B0  effectscore/fx_compute_render.cpp
// P0087 (B0133): the overlap it begins is ended again. The original leaves it on for all the passes until R_OIT_Apply.
void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo)
{
	computesprite::DispatchLmapGen<Direct3DComputeFixed>(state, viewInfo);
	Direct3DComputeFixed::EndOverlap(state);
}

// 14156CD10  effectscore/fx_compute_render.cpp
// P0088 (B0134): R_OIT_Apply calls this while work may overlap, but each pass here needs what the one before it wrote. So the overlap
// is taken back for as long as they run.
void FxComputeRender_Dispatch(char *state, const char *viewInfo)
{
	const bool overlap = *(const int *)(state + STATE_UAV_OVERLAP) != 0;
	if (overlap)
		Direct3DComputeFixed::EndOverlap(state);
	computesprite::DispatchSprites<Direct3DComputeFixed>(state, viewInfo);
	if (overlap)
		Direct3DComputeFixed::BeginOverlap(state);
}
