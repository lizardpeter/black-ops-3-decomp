// The lens flares' visibility queries, on Vulkan: fx_lens_flares_manager.cpp's functions (layer.h). Their bodies are the original's
// (effectscore/fx_lens_flares_manager_bodies.h).

#include "layer_compute.h"

#include "effectscore/fx_lens_flares_manager_bodies.h"

namespace gfxvk
{
struct VulkanFlares : VulkanCompute
{
	static void SetIndexBuffer(char *state, void *buffer)
	{
		if (GfxContext *context = Context(state))
			context->SetIndexBuffer(GfxObject_As<GfxBufferObject>(buffer));
	}
	static void DrawIndexed(void *device, unsigned int count, unsigned int instances, unsigned int first, int baseVertex, unsigned int firstInstance)
	{
		if (GfxContext *context = GfxObject_As<GfxContext>(device))
			context->DrawIndexed(count, instances, first, baseVertex, firstInstance);
	}
};

void DrawMesh(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh, unsigned int instanceId, unsigned int sourceIndex)
{
	lensflares::DrawQuery<VulkanFlares>(state, viewInfo, material, mesh, instanceId, sourceIndex);
}

void FxLensFlaresManager::KickOffVisibilityQueries(const char *viewInfo, char *state)
{
	lensflares::KickOffQueries<VulkanFlares>((char *)this, viewInfo, state);
}
}
