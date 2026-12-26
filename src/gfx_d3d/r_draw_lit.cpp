// Drawing a view's lists. The names of the draw functions and callbacks come from PS4 gfx_d3d/r_draw_lit.cpp.

#include "gfx_d3d/r_draw_lit.h"
#include "gfx_d3d/rb_lighting_bodies.h"

// 141D4A810
// The world gets 63/64 of the depth range. The viewmodel gets the rest. Mode 2 uses all of it.
void sub_141D4A810(char *state, int mode)
{
	int &current = *(int *)(state + STATE_UNKNOWN_566C);
	if (current == mode)
		return;
	current = mode;
	float *range = (float *)(state + STATE_DEPTH_RANGE);
	range[0] = mode == 0 ? 0.984375f : 1.0f;
	range[1] = mode == 1 ? 0.984375f : 0.0f;
	if (void *device = *(void **)(state + STATE_DEVICE))
		sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), range[0], range[1]);
}

// 141DF18A0
// The shader constant is an integer mask in all four lanes (the bit pattern of 1, not the float 1.0).
void sub_141DF18A0(char *state, int one, int viewmodel, int cameraMode)
{
	*(int *)(state + lighting::STATE_22BC) = one;
	if (viewmodel != *(const int *)(state + SOURCE_VIEW_MODEL_MODE))
	{
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 2);
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 4);
		*(int *)(state + SOURCE_VIEW_MODEL_MODE) = viewmodel;
	}
	sub_141D4A810(state, viewmodel);
	int *mask = (int *)(state + STATE_CODE_CONSTANTS + lighting::STATE_CODE_CONSTANT_D4 * 16);
	mask[0] = mask[1] = mask[2] = mask[3] = viewmodel == 1;
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + lighting::STATE_CODE_CONSTANT_D4 * 2);
	*(int *)(state + SOURCE_CAMERA_MODE) = cameraMode;
}

static GfxDrawSurfListInfo *DrawList(const char *viewInfo, int type)
{
	return draw3d::View<GfxDrawSurfListInfo *>(viewInfo, draw3d::VI_DRAW_LISTS) + type;
}

// 141D8F970
void RB_SetSonarCodeImages(char *state, const char *viewInfo)
{
	if (DrawList(viewInfo, DRAWLIST_SONAR)->drawSurfCount)
	{
		const unsigned short sonar = draw3d::View<unsigned short>(viewInfo, 0xB0E64);
		compute::SetCodeTargetPart(state, 42, sonar, RT_COLOR0);
		compute::SetCodeTargetPart(state, 43, sonar, RT_DEPTH);
		compute::SetCodeTargetPart(state, 19, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_COPY2_TARGET), RT_DEPTH);
	}
	else
	{
		compute::SetCodeSource(state, 42, unk_1486EFA98, nullptr);
		compute::SetCodeSource(state, 43, unk_1486EFA98, nullptr);
		compute::SetCodeSource(state, 19, unk_1486EFA98, nullptr);
	}
}
