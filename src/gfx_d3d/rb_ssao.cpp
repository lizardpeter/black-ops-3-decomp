// Selecting the occlusion targets for a view. Modes 2 to 5 use the preceding frame's resolve.
// A secondary view can still use the fixed targets.

#include "gfx_d3d/rb_ssao.h"
#include "gfx_d3d/rb_lighting_bodies.h"

static int OcclusionMode(const char *viewInfo)
{
	const int mode = Dvar_GetInt(unk_1486BF5A0);
	if (viewInfo && (viewInfo[lighting::VI_3A0] || viewInfo[draw3d::VI_TO_IMAGE]))
		return 0;
	return mode;
}

// 141D6DCC0
bool sub_141D6DCC0(const char *viewInfo)
{
	const int mode = OcclusionMode(viewInfo);
	return dx_gpuCount <= 1 && mode >= 2 && mode <= 4;
}

// 141D6DD20
unsigned short sub_141D6DD20(char *state, const char *viewInfo)
{
	const int mode = OcclusionMode(viewInfo);
	if (mode < 2 || mode > 5)
		return 25;
	return (unsigned short)(27 + (lighting::Frame(state) + 2) % 3);
}

// 141D6DDB0
void *const *sub_141D6DDB0(char *state, const char *viewInfo)
{
	const int mode = OcclusionMode(viewInfo);
	if (mode < 2 || mode > 5)
		return &compute::PartsOf(state, 26)->textures[RT_COLOR0];
	return PreviousUberResolve(state, lighting::Frame(state));
}
