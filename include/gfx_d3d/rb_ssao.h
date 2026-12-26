// gfx_d3d/rb_ssao.h: ambient occlusion and the three frames of the half-resolution resolve.
#pragma once

#include "gfx_d3d/rb_draw3d_bodies.h"

bool sub_141D6DCC0(const char *viewInfo);

inline void *const *PreviousUberResolve(const char *state, unsigned int frame)
{
	return &unk_14A4FE020[draw3d::Surface(state)].uberResolve[(frame + 2) % 3].texture;
}
