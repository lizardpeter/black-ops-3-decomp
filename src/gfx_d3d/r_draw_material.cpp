// Time and subpixel offsets for the material shaders. Names from PS4 gfx_d3d/r_draw_material.cpp.

#include <math.h>

#include "gfx_d3d/rb_antialias_bodies.h"
#include "gfx_d3d/rb_draw3d.h"

static int FrameParity(const char *state)
{
	const char *data = *(const char *const *)(state + STATE_FRONTEND);
	return *(const unsigned int *)(data + antialias::FRONTEND_FRAME_COUNT) & 1;
}

static bool TemporalSuperSampling(unsigned char enabled)
{
	const int technique = sub_141D634D0();
	return (technique == antialias::AA_FILMIC_1X || technique == antialias::AA_FILMIC_T2X) && enabled;
}

// 141D909A0
void R_SetGameTime(char *state, unsigned char temporalSuperSampling, float time)
{
	const float fraction = time - floorf(time);
	const float angle = fraction * 6.2831855f;
	const float sine = sinf(angle);
	const float cosine = cosf(angle);
	compute::SetConstant(state, 3, sine, cosine, fraction, time);

	const float tick = (float)FrameParity(state);
	if (TemporalSuperSampling(temporalSuperSampling))
		compute::SetConstant(state, 4, tick, tick + tick - 1.0f, 0.0f, tick * 3.1415927f);
	else
		compute::SetConstant(state, 4, tick, 1.0f, 1.0f, 0.0f);
}

// 141D90AE0
void R_SetSubpixelOffset(char *state, unsigned char temporalSuperSampling)
{
	if (TemporalSuperSampling(temporalSuperSampling))
	{
		const float offsets[2][2] = {{-0.25f, 0.25f}, {0.25f, -0.25f}};
		const float *offset = offsets[FrameParity(state)];
		float x = offset[0], y = offset[1];
		if (Dvar_GetBool(r_smaaQuincunx))
		{
			x += 0.25f;
			y -= 0.25f;
		}
		compute::SetConstant(state, 5, x, -y, 0.0f, 0.0f);
	}
	else
		compute::SetConstant(state, 5, 0.0f, 0.0f, 0.0f, 0.0f);
}
