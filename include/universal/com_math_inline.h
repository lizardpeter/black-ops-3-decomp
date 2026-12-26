// Roll calculation inlined into all three Store axis-to-angle conversions.
#pragma once

#include <math.h>

#include "universal/com_math_anglevectors.h"

static inline float AxisRoll(const float *left, const float *angles)
{
	// Remove yaw and pitch from the left vector, then use its elevation and hemisphere.
	const float yaw = -angles[1] * 0.0174532924f;
	const float sy = sinf(yaw), cy = cosf(yaw);
	const float x = cy * left[0] - sy * left[1];
	const float y = cy * left[1] + sy * left[0];
	const float pitch = -angles[0] * 0.0174532924f;
	const float sp = sinf(pitch), cp = cosf(pitch);
	const float rotated[3] = {left[2] * sp + x * cp, y, left[2] * cp - x * sp};
	const float elevation = vectosignedpitch(rotated);
	if (y < 0.0f)
		return elevation < 0.0f ? 180.0f + elevation : -180.0f + elevation;
	return -elevation;
}
