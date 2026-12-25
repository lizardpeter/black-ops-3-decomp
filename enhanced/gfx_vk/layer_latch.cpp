// The late latch's last step in the game's frame (layer_latch.h, vk_latch.h).

#include "layer_latch.h"

#include "gfx_context.h"
#include "gfx_d3d/r_state.h"
#include "../gfx_d3d/r_late_latch.h"
#include "vk_latch.h"

namespace gfxvk
{
enum  // PerSceneConsts, in floats
{
	SCENE_VIEW = 16,
	SCENE_VIEW_PROJECTION = 32,
	SCENE_INVERSE_VIEW = 64,
};

bool LateLatch_Applies(const char *state)
{
	if (!GfxVkLatch_Armed())
		return false;
	return *(const char *const *)(state + SOURCE_VIEW_INFO) == RB_LateLatchGpuView()->viewInfo
		&& *(const int *)(state + SOURCE_VIEW_MODEL_MODE) == 0;
}

static bool Near(float a, float b)
{
	const float d = a - b;
	return d < 1e-5f && d > -1e-5f;
}

// A shader's constants are only written for the shaders that use them, so the buffer also holds matrices of whatever was drawn
// before (shadows, the 2D pass). The view's are known by their contents: its axes, wherever it is seen from.
static u32 Matrices(const float *constants, u32 size, const float *view)
{
	// the copy ends with what the shaders read
	bool isView = size >= (SCENE_VIEW + 16) * 4, isProjected = size >= (SCENE_VIEW_PROJECTION + 16) * 4, isInverse = size >= (SCENE_INVERSE_VIEW + 12) * 4;
	for (int row = 0; row < 3; row++)
	{
		isProjected = isProjected && Near(constants[SCENE_VIEW_PROJECTION + row * 4 + 3], view[row * 4 + 2]);  // the distance ahead
		for (int column = 0; column < 3; column++)
		{
			isView = isView && Near(constants[SCENE_VIEW + row * 4 + column], view[row * 4 + column]);
			isInverse = isInverse && Near(constants[SCENE_INVERSE_VIEW + column * 4 + row], view[row * 4 + column]);
		}
	}
	return (isView ? GFXVK_LATCH_VIEW : 0) | (isProjected ? GFXVK_LATCH_VIEW_PROJECTION : 0) | (isInverse ? GFXVK_LATCH_INVERSE_VIEW : 0);
}

void LateLatch_Note(GfxContext *context, u32, const void *constants, u32 size)
{
	const LateLatchGpuView *view = RB_LateLatchGpuView();
	const u32 what = Matrices((const float *)constants, size, (const float *)view->viewInfo);
	if (!what)
		return;
	const bool first = !GfxVkLatch_Turned();
	if (GfxVkLatch_StartsPart())
		context->device.EndPass();
	GfxVkLatch_Note(context->device.Commands(), &context->shared[SCENE_CONSTANTS].at, what);
	if (!first)
		return;
	// the scene's motion vector blocks were written before anything of it was drawn (UploadScene)
	for (void *const *buffer : view->motion)
		if (GfxBufferObject *object = buffer ? GfxObject_As<GfxBufferObject>(*buffer) : nullptr)
		{
			GfxVkUpload at = {GfxBufferObject_Use(object)->buffer, 0, nullptr};
			GfxVkLatch_Note(context->device.Commands(), &at, GFXVK_LATCH_MOTION);
		}
}
}  // namespace gfxvk
