// Lens flares: the visibility queries drawn each frame. Source path, class and function names from the PS4 builds
// (effectscore/fx_lens_flares_manager.cpp). Only the two functions on the Direct3D boundary are rebuilt so far; their bodies are in
// fx_lens_flares_manager_bodies.h, shared with the Vulkan versions.

#include "effectscore/fx_lens_flares_manager_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

struct Direct3DFlares : Direct3DCompute
{
	static void SetIndexBuffer(char *state, void *buffer)
	{
		ComCall<void>(Context(state), CTX_IASetIndexBuffer, buffer, DXGI_FORMAT_R16_UINT, 0);
	}
	static void DrawIndexed(void *device, unsigned int count, unsigned int instances, unsigned int first, int baseVertex, unsigned int firstInstance)
	{
		ComCall<void>(device, CTX_DrawIndexedInstanced, count, instances, first, baseVertex, firstInstance);
	}
};

// 141582210  effectscore/fx_lens_flares_manager.cpp
// Draws one lens flare's visibility query: the query mesh with the material's unlit technique, counting into the
// two query buffers (pixel-shader UAV slots 6 and 7) while reading the volumetric-lights alpha and the scene depth
// before transparencies. Code constant 0x43 holds the source index, and 0 or 1 by a dvar the PS4 build does not
// have. Index count from the mesh, one instance, starting at the caller's instance id. Nothing is drawn when the
// material has no unlit technique, and then the code textures and UAVs are left as set (B0070).
void DrawMesh(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh,
	unsigned int instanceId, unsigned int sourceIndex)
{
	lensflares::DrawQuery<Direct3DFlares>(state, viewInfo, material, mesh, instanceId, sourceIndex);
}

// 1415824A0  effectscore/fx_lens_flares_manager.cpp
// Clears the two query buffers with a 1x1x1 compute pass, then draws the visibility query of each lens flare
// instance the view asks for. The PS4 build's function also takes the local client.
void FxLensFlaresManager::KickOffVisibilityQueries(const char *viewInfo, char *state)
{
	lensflares::KickOffQueries<Direct3DFlares>((char *)this, viewInfo, state);
}
