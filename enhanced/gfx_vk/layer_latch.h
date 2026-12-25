// gfx_vk/layer_latch.h: which constants the late latch's last step turns (P0106; vk_latch.h, docs/late-latch.md).
#pragma once

#include "vk_device.h"

struct GfxContext;

namespace gfxvk
{
enum
{
	SCENE_CONSTANTS = 1,           // the shared constant buffer with the scene's matrices (the shaders' PerSceneConsts)
};

// Whether what is drawn through a render state now is the world as the late latch's view sees it: not the gun, which stays where
// the game put it on the screen, and not another camera's scene.
bool LateLatch_Applies(const char *state);
// The context made a copy of the scene's constants for the GPU: notes those of its matrices that are the view's.
void LateLatch_Note(GfxContext *context, u32 index, const void *constants, u32 size);
}  // namespace gfxvk
