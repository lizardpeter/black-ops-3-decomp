// universal/com_math_anglevectors.cpp (Microsoft Store build)

#include <math.h>
#include <xmmintrin.h>

#include "universal/com_math_anglevectors.h"
#include "universal/com_math_inline.h"

// 14238B820
void AngleVectors(const float *angles, float *forward, float *right, float *up)
{
	const float yaw = angles[1] * 0.0174532924f;
	const float pitch = angles[0] * 0.0174532924f;
	const float sy = sinf(yaw), cy = cosf(yaw);
	const float sp = sinf(pitch), cp = cosf(pitch);

	if (forward)
	{
		forward[0] = cp * cy;
		forward[1] = cp * sy;
		forward[2] = -sp;
	}
	if (!right && !up)
		return;

	const float roll = angles[2] * 0.0174532924f;
	const float sr = sinf(roll), cr = cosf(roll);
	if (right)
	{
		right[0] = -sy * -cr - sr * sp * cy;
		right[1] = -cr * cy - sr * sp * sy;
		right[2] = -sr * cp;
	}
	if (up)
	{
		up[0] = cr * sp * cy - -sy * sr;
		up[1] = cr * sp * sy - sr * cy;
		up[2] = cr * cp;
	}
}

// The Store converts all three half-angles with the same packed cosine approximation.
// CVTPS2DQ rounds according to MXCSR. The ninth-degree polynomial is evaluated in turns.
static float AngleCos(float radians)
{
	const float turns = (0.0f - fabsf(radians)) * 0.159154937f;
	const float rounded = (float)_mm_cvtss_si32(_mm_set_ss(turns + 0.499f));
	const float x = fabsf(rounded - turns - 0.5f) - 0.25f;
	const float x2 = x * x, x3 = x2 * x, x4 = x2 * x2, x5 = x4 * x;
	return x5 * x4 * 39.710659f + x3 * x4 * -76.57496f + x5 * 81.60223f + x3 * -41.341675f + x * 6.283185f;
}

// 14238B9E0
void AnglesToAxis(const float *angles, float axis[3][3])
{
	float q[4];
	AnglesToQuat(angles, q);
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	const float x2 = x + x, y2 = y + y, z2 = z + z;

	// The diagonal uses two successive subtractions, unlike UnitQuatToAxis.
	axis[0][0] = 1.0f - y2 * y - z2 * z;
	axis[0][1] = w * z2 + x * y2;
	axis[0][2] = x * z2 - w * y2;
	axis[1][0] = x * y2 - w * z2;
	axis[1][1] = 1.0f - x2 * x - z2 * z;
	axis[1][2] = w * x2 + y * z2;
	axis[2][0] = w * y2 + x * z2;
	axis[2][1] = y * z2 - w * x2;
	axis[2][2] = 1.0f - x2 * x - y2 * y;
}

// 14238BCB0
void AnglesToQuat(const float *angles, float *quat)
{
	const float pitch = angles[0] * 0.0174532924f * 0.5f;
	const float yaw = angles[1] * 0.0174532924f * 0.5f;
	const float roll = angles[2] * 0.0174532924f * 0.5f;
	const float shift = 4.712389f;
	const float sp = AngleCos(pitch + shift), cp = AngleCos(pitch);
	const float sy = AngleCos(yaw + shift), cy = AngleCos(yaw);
	const float sr = AngleCos(roll + shift), cr = AngleCos(roll);

	quat[0] = -sp * cr * sy + sr * cp * cy;
	quat[1] = cp * sr * sy + cr * sp * cy;
	quat[2] = -sp * sr * cy + cr * cp * sy;
	quat[3] = sp * sr * sy + cr * cp * cy;
}

// 14238BEB0
void QuatToAxis(const float *quat, float axis[3][3])
{
	// Unlike UnitQuatToAxis the input need not be normalized. A zero quaternion still divides by zero.
	const float x = quat[0], y = quat[1], z = quat[2], w = quat[3];
	const float scale = 2.0f / (y * y + x * x + z * z + w * w);
	const float xx = x * x * scale, yy = y * y * scale, zz = z * z * scale;
	const float xy = y * (x * scale), xz = z * (x * scale), xw = w * (x * scale);
	const float yz = z * (y * scale), yw = w * (y * scale), zw = (z * scale) * w;

	axis[0][0] = 1.0f - (zz + yy);
	axis[0][1] = zw + xy;
	axis[0][2] = xz - yw;
	axis[1][0] = xy - zw;
	axis[1][1] = 1.0f - (zz + xx);
	axis[1][2] = yz + xw;
	axis[2][0] = yw + xz;
	axis[2][1] = yz - xw;
	axis[2][2] = 1.0f - (yy + xx);
}

// 14238C030
void AxisToSignedAngles(const float axis[3][3], float *angles)
{
	vectosignedangles(axis[0], angles);
	angles[2] = AxisRoll(axis[1], angles);
}

// 14238C1B0
void vectosignedangles(const float *vec, float *angles)
{
	const float yaw = vec[1] == 0.0f && vec[0] == 0.0f ? 0.0f :
	                  atan2f(vec[1], vec[0]) * 180.0f / 3.14159274f;
	const float pitch = vectosignedpitch(vec);
	angles[1] = yaw;
	angles[0] = pitch;
	angles[2] = 0.0f;
}

// 14238C2B0
float vectosignedpitch(const float *vec)
{
	if (vec[1] == 0.0f && vec[0] == 0.0f)
		return -vec[2] >= 0.0f ? 90.0f : -90.0f;

	const float forward = sqrtf(vec[0] * vec[0] + vec[1] * vec[1]);
	return atan2f(vec[2], forward) * -180.0f / 3.14159274f;
}
