// universal/com_math.cpp (Microsoft Store build)
// The names are based on behaviour and the PS4 symbols (records/names.tsv).

#include <math.h>
#include <xmmintrin.h>

#include "universal/com_math.h"
#include "universal/com_math_anglevectors.h"
#include "universal/com_math_inline.h"

static float LengthSquared(const float *v)
{
	return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
}

static void Vec3Cross(const float *a, const float *b, float *out)
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

// 1400BF010
float Vec3Normalize(float *v)
{
	const float length = sqrtf(LengthSquared(v));
	const float scale = 1.0f / (-length >= 0.0f ? 1.0f : length);
	for (int i = 0; i < 3; i++)
		v[i] *= scale;
	return length;
}

// 142386E30
double I_normCDF(double x)
{
	// Approximate erf(|x| / sqrt(2)) and restore the sign before mapping into [0,1].
	const double z = fabs(x) / sqrt(2.0);
	const double t = 1.0 / (z * 0.3275911 + 1.0);
	const double polynomial = ((((t * 1.061405429 - 1.453152027) * t + 1.421413741) * t -
	                            0.284496736) * t + 0.254829592) * t;
	const double approx = 1.0 - exp(-z * z) * polynomial;
	return (approx * (x < 0.0 ? -1.0 : 1.0) + 1.0) * 0.5;
}

// 142386F40
double I_invNormCDF(double probability)
{
	const bool lower = probability < 0.5;
	const double t = sqrt(-2.0 * log(lower ? probability : 1.0 - probability));
	const double numerator = (t * 0.010328 + 0.802853) * t + 2.515517;
	const double denominator = ((t * 0.001308 + 0.189269) * t + 1.432788) * t + 1.0;
	const double value = t - numerator / denominator;
	return lower ? -value : value;
}

// 142387070
float LinearTrack(float tgt, float cur, float rate, float deltaTime)
{
	const float err = tgt - cur;
	const float step = (err > 0.0f ? rate : -rate) * deltaTime;
	if (!(fabsf(err) > 0.001f) || fabsf(step) > fabsf(err))
		return tgt;
	return step + cur;
}

// Keep the original loops. They preserve which direction the caller chose at exactly half a turn.
static float NearestAngle(float tgt, float cur)
{
	while (tgt - cur > 180.0f)
		tgt -= 360.0f;
	while (tgt - cur < -180.0f)
		tgt += 360.0f;
	return tgt;
}

static float Normalize180(float angle)
{
	const float turns = angle * (1.0f / 360.0f);
	return (turns - floorf(turns + 0.5f)) * 360.0f;
}

// 1423870F0
float LinearTrackAngle(float tgt, float cur, float rate, float deltaTime)
{
	tgt = NearestAngle(tgt, cur);
	return Normalize180(LinearTrack(tgt, cur, rate, deltaTime));
}

// 1423871A0
float DiffTrackAngle(float tgt, float cur, float rate, float deltaTime)
{
	tgt = NearestAngle(tgt, cur);
	const float err = tgt - cur;
	const float step = err * rate * deltaTime;
	if (fabsf(err) > 0.001f && !(fabsf(step) > fabsf(err)))
		tgt = step + cur;
	return Normalize180(tgt);
}

// 1423872A0
float GraphGetValueFromFraction(int knotCount, const float knots[][2], float fraction)
{
	for (int i = 1; i < knotCount; i++)
	{
		if (knots[i][0] >= fraction)
		{
			const float t = (fraction - knots[i - 1][0]) / (knots[i][0] - knots[i - 1][0]);
			return t * (knots[i][1] - knots[i - 1][1]) + knots[i - 1][1];
		}
	}
	return -1.0f;
}

// 142387310
unsigned char DirToByte(const float *dir)
{
	float bestDot = 0.0f;
	unsigned char best = 0;
	for (unsigned char i = 0; i < 162; i++)
	{
		const float *v = bytedirs[i];
		const float dot = dir[1] * v[1] + dir[0] * v[0] + dir[2] * v[2];
		if (dot > bestDot)
		{
			bestDot = dot;
			best = i;
		}
	}
	return best;
}

// 1423873E0
void RotatePointAroundVector(float *dst, const float *dir, const float *point, float degrees)
{
	float perpendicular[3], up[3], basis[3][3], transpose[3][3];
	PerpendicularVector(dir, perpendicular);
	Vec3Cross(perpendicular, dir, up);
	for (int i = 0; i < 3; i++)
	{
		basis[i][0] = perpendicular[i];
		basis[i][1] = up[i];
		basis[i][2] = dir[i];
	}
	MatrixTranspose(basis, transpose);

	const float radians = degrees * 0.0174532924f;
	const float s = sinf(radians), c = cosf(radians);
	const float turn[3][3] = {{c, s, 0.0f}, {-s, c, 0.0f}, {0.0f, 0.0f, 1.0f}};
	float rotated[3][3], rotation[3][3];
	MatrixMultiply(basis, turn, rotated);
	MatrixMultiply(rotated, transpose, rotation);
	for (int i = 0; i < 3; i++)
		dst[i] = rotation[i][0] * point[0] + rotation[i][1] * point[1] + rotation[i][2] * point[2];
}

// 1423878B0
void RotateAroundDirection(float axis[3][3], float yaw)
{
	PerpendicularVector(axis[0], axis[1]);
	if (yaw != 0.0f)
	{
		const float point[3] = {axis[1][0], axis[1][1], axis[1][2]};
		RotatePointAroundVector(axis[1], axis[0], point, yaw);
	}
	Vec3Cross(axis[0], axis[1], axis[2]);
}

// 142387990
void Vec3Basis_RightHanded(const float *forward, float *left, float *up)
{
	PerpendicularVector(forward, up);
	Vec3Cross(up, forward, left);
}

// 142387A20
float vectoyaw(const float *vec)
{
	if (vec[1] == 0.0f && vec[0] == 0.0f)
		return 0.0f;
	const float yaw = atan2f(vec[1], vec[0]) * 180.0f / 3.14159274f;
	return yaw + (yaw < 0.0f ? 360.0f : 0.0f);
}

// 142387A90
float vectopitch(const float *vec)
{
	const float pitch = vectosignedpitch(vec);
	return pitch + (pitch < 0.0f ? 360.0f : 0.0f);
}

// 142387B60
void vectoangles(const float *vec, float *angles)
{
	const float yaw = vectoyaw(vec);
	const float pitch = vectopitch(vec);
	angles[1] = yaw;
	angles[0] = pitch;
	angles[2] = 0.0f;
}

// 142387CA0
void YawVectors(float yaw, float *forward, float *right)
{
	const float radians = yaw * 0.0174532924f;
	const float sy = sinf(radians), cy = cosf(radians);
	if (forward)
	{
		forward[0] = cy;
		forward[1] = sy;
		forward[2] = 0.0f;
	}
	if (right)
	{
		right[0] = sy;
		right[1] = -cy;
		right[2] = 0.0f;
	}
}

// 142387D20
void PerpendicularVector(const float *src, float *dst)
{
	// Project the least aligned coordinate axis onto the plane perpendicular to src.
	const float square[3] = {src[0] * src[0], src[1] * src[1], src[2] * src[2]};
	int axis = square[1] < square[0] ? 1 : 0;
	if (square[2] < square[axis])
		axis = 2;

	const float scale = -src[axis];
	for (int i = 0; i < 3; i++)
		dst[i] = src[i] * scale;
	dst[axis] += 1.0f;
	Vec3Normalize(dst);
}

// 142387DE0
int ConvexHullIntersectsAABB(const float planes[][4], unsigned int /*numPlanes*/, const float *mins, const float *maxs)
{
	// This copy is specialized for a six-plane frustum. The Store callers leave EDX unused.
	for (int i = 0; i < 6; i++)
	{
		const float *p = planes[i];
		const float x = p[0] >= 0.0f ? mins[0] : maxs[0];
		const float y = p[1] >= 0.0f ? mins[1] : maxs[1];
		const float z = p[2] >= 0.0f ? mins[2] : maxs[2];
		if (y * p[1] + x * p[0] + z * p[2] - p[3] > 0.0f)
			return 0;
	}
	return 1;
}

// 142387E90
void MatrixIdentity33(float out[3][3])
{
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			out[i][j] = i == j ? 1.0f : 0.0f;
}

// 142387EC0
void MatrixSet44(float *out, const float *origin, const float axis[3][3], float scale)
{
	for (int i = 0; i < 3; i++)
	{
		for (int j = 0; j < 3; j++)
			out[4 * i + j] = scale * axis[i][j];
		out[4 * i + 3] = 0.0f;
	}
	for (int i = 0; i < 3; i++)
		out[12 + i] = origin[i];
	out[15] = 1.0f;
}

// 142387F60
void MatrixMultiply(const float in1[3][3], const float in2[3][3], float out[3][3])
{
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			out[i][j] = in1[i][0] * in2[0][j] + in1[i][1] * in2[1][j] + in1[i][2] * in2[2][j];
}

// 1423880F0
void MatrixMultiply34(const float in1[3][4], const float in2[3][4], float out[3][4])
{
	// These are padded axes. The fourth components of both inputs are ignored.
	for (int i = 0; i < 3; i++)
	{
		for (int j = 0; j < 3; j++)
			out[i][j] = in1[i][0] * in2[0][j] + in1[i][1] * in2[1][j] + in1[i][2] * in2[2][j];
		out[i][3] = 0.0f;
	}
}

// 142388290
void MatrixVecMultiplyProject(const float *matrix, const float *in, float *out)
{
	const float x = in[0], y = in[1], z = in[2];
	const float invW = 1.0f / (y * matrix[13] + x * matrix[12] + z * matrix[14] + matrix[15]);
	for (int i = 0; i < 3; i++, matrix += 4)
		out[i] = (y * matrix[1] + x * matrix[0] + z * matrix[2] + matrix[3]) * invW;
}

// 142388410
void MatrixMultiplyEquals(const float in[3][3], float out[3][3])
{
	float product[3][3];
	MatrixMultiply(in, out, product);
	AxisCopy(product, out);
}

// 142388650
void MatrixMultiply43(const float in1[4][3], const float in2[4][3], float out[4][3])
{
	MatrixMultiply(in1, in2, out);
	MatrixTransformVector43(in1[3], in2, out[3]);
}

// 142388870
void MatrixMultiply44(const float *in1, const float *in2, float *out)
{
	// The original reads both matrices before the first store, so either one can be the destination.
	float product[16];
	for (int i = 0; i < 16; i += 4)
	{
		for (int j = 0; j < 4; j++)
		{
			product[i + j] = in1[i + 1] * in2[4 + j] + in1[i] * in2[j]
			               + in1[i + 2] * in2[8 + j] + in1[i + 3] * in2[12 + j];
		}
	}
	for (int i = 0; i < 16; i++)
		out[i] = product[i];
}

// 1423889B0
void MatrixTranspose(const float in[3][3], float out[3][3])
{
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			out[i][j] = in[j][i];
}

// 1423889F0
void MatrixInverse(const float in[3][3], float out[3][3])
{
	MatrixInverseDet(in, MatrixDeterminant(in), out);
}

// 142388BA0
void MatrixInverseOrthogonal43(const float in[4][3], float out[4][3])
{
	MatrixTranspose(in, out);
	// Subtraction from positive zero keeps a zero translation positive.
	const float x = 0.0f - in[3][0];
	const float y = 0.0f - in[3][1];
	const float z = 0.0f - in[3][2];
	for (int j = 0; j < 3; j++)
		out[3][j] = x * out[0][j] + y * out[1][j] + z * out[2][j];
}

static inline __m128 SwapPairs(__m128 v)
{
	return _mm_shuffle_ps(v, v, _MM_SHUFFLE(1, 0, 3, 2));
}

static inline __m128 PairProducts(__m128 a, __m128 b)
{
	const __m128 v = _mm_mul_ps(a, b);
	return _mm_shuffle_ps(v, v, _MM_SHUFFLE(2, 3, 0, 1));
}

// 142388CA0
void MatrixInverse44(const float *in, float *out)
{
	// Form the four columns, with the two pairs in the odd columns exchanged.
	__m128 a = _mm_loadu_ps(in);
	__m128 b = _mm_loadu_ps(in + 4);
	__m128 c = _mm_loadu_ps(in + 8);
	__m128 d = _mm_loadu_ps(in + 12);
	_MM_TRANSPOSE4_PS(a, b, c, d);
	b = SwapPairs(b);
	d = SwapPairs(d);

	// Each row of the adjugate combines six triple products. Keep the order of the packed
	// additions and subtractions, including the partial sum in the third row.
	const __m128 cd = PairProducts(d, c);
	const __m128 bc = PairProducts(c, b);
	const __m128 bd = PairProducts(SwapPairs(b), d);
	const __m128 ab = PairProducts(b, a);
	const __m128 ac = PairProducts(SwapPairs(c), a);
	const __m128 ad = PairProducts(d, a);
	c = SwapPairs(c);

	__m128 row0 = _mm_sub_ps(_mm_mul_ps(b, SwapPairs(cd)), _mm_mul_ps(b, cd));
	row0 = _mm_add_ps(row0, _mm_mul_ps(d, bc));
	row0 = _mm_sub_ps(row0, _mm_mul_ps(d, SwapPairs(bc)));
	row0 = _mm_add_ps(row0, _mm_mul_ps(c, bd));
	row0 = _mm_sub_ps(row0, _mm_mul_ps(c, SwapPairs(bd)));

	__m128 row1 = SwapPairs(_mm_sub_ps(_mm_mul_ps(a, SwapPairs(cd)), _mm_mul_ps(a, cd)));
	row1 = _mm_sub_ps(row1, _mm_mul_ps(c, ad));
	row1 = _mm_add_ps(row1, _mm_mul_ps(c, SwapPairs(ad)));
	row1 = _mm_add_ps(row1, _mm_mul_ps(d, ac));
	row1 = _mm_sub_ps(row1, _mm_mul_ps(d, SwapPairs(ac)));

	__m128 row2 = SwapPairs(_mm_sub_ps(_mm_mul_ps(a, SwapPairs(bd)), _mm_mul_ps(a, bd)));
	row2 = _mm_add_ps(row2, _mm_mul_ps(d, ab));
	row2 = _mm_sub_ps(_mm_mul_ps(d, SwapPairs(ab)), row2);
	row2 = _mm_add_ps(row2, _mm_mul_ps(b, ad));
	row2 = _mm_sub_ps(row2, _mm_mul_ps(b, SwapPairs(ad)));

	__m128 row3 = SwapPairs(_mm_sub_ps(_mm_mul_ps(a, SwapPairs(bc)), _mm_mul_ps(a, bc)));
	row3 = _mm_sub_ps(_mm_mul_ps(c, ab), row3);
	row3 = _mm_sub_ps(row3, _mm_mul_ps(c, SwapPairs(ab)));
	row3 = _mm_sub_ps(row3, _mm_mul_ps(b, ac));
	row3 = _mm_add_ps(row3, _mm_mul_ps(b, SwapPairs(ac)));

	// Two horizontal adds, then one refinement of the hardware reciprocal: 2r - det * (r*r).
	const __m128 terms = _mm_mul_ps(row0, a);
	const __m128 sums = _mm_add_ps(terms, _mm_shuffle_ps(terms, terms, _MM_SHUFFLE(2, 3, 0, 1)));
	const __m128 det = _mm_add_ss(sums, SwapPairs(sums));
	const __m128 r = _mm_rcp_ss(det);
	const __m128 inv = _mm_sub_ss(_mm_add_ss(r, r), _mm_mul_ss(det, _mm_mul_ss(r, r)));
	const __m128 scale = _mm_shuffle_ps(inv, inv, 0);
	_mm_storeu_ps(out, _mm_mul_ps(scale, row0));
	_mm_storeu_ps(out + 4, _mm_mul_ps(row1, scale));
	_mm_storeu_ps(out + 8, _mm_mul_ps(row2, scale));
	_mm_storeu_ps(out + 12, _mm_mul_ps(row3, scale));
}

// 142388F40
void MatrixTransformVector43(const float *in, const float matrix[4][3], float *out)
{
	for (int j = 0; j < 3; j++)
		out[j] = matrix[0][j] * in[0] + matrix[1][j] * in[1] + matrix[2][j] * in[2] + matrix[3][j];
}

// 142388FD0
void UnitQuatToAxis(const float *quat, float axis[3][3])
{
	const float x = quat[0], y = quat[1], z = quat[2], w = quat[3];
	const float x2 = x + x, y2 = y + y, z2 = z + z;
	const float xx = x * x2, xy = y * x2, xz = z * x2, xw = w * x2;
	const float yy = y * y2, yz = z * y2, yw = w * y2;
	const float zz = z * z2, zw = w * z2;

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

// 142389100
void QuatTransform(const float *quat, const float *in, float *out)
{
	const float x = quat[0], y = quat[1], z = quat[2], w = quat[3];
	const float vx = in[0], vy = in[1], vz = in[2];
	// Apply the rotation as a correction to the original vector, doubling after the dot products.
	const float dx = (-z * z - y * y) * vx + (y * x - w * z) * vy + (w * y + z * x) * vz;
	const float dy = (w * z + y * x) * vx + (-z * z - x * x) * vy + (z * y - w * x) * vz;
	const float dz = (z * x - w * y) * vx + (z * y + w * x) * vy + (-y * y - x * x) * vz;
	out[0] = dx + dx + vx;
	out[1] = dy + dy + vy;
	out[2] = dz + dz + vz;
}

static float QuatDot(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

// 1423892A0
void QuatSlerp(const float *from, const float *to, float frac, float *result)
{
	const float dot = QuatDot(from, to);
	float a = 1.0f - frac;
	float b = frac;
	if (!(fabsf(dot) > 0.95f))
	{
		const float angle = acosf(fabsf(dot));
		const float sine = sinf(angle);
		a = sinf(a * angle) / sine;
		b = sinf(angle * b) / sine;
	}
	for (int i = 0; i < 4; i++)
		result[i] = dot < 0.0f ? from[i] * a - to[i] * b : from[i] * a + to[i] * b;
}

static void RotateSpotView(const float *view, float rotation, float *out)
{
	// Spotlight rotation is already in radians.
	const float s = sinf(rotation), c = cosf(rotation);
	const float turn[16] = {c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	MatrixMultiply44(view, turn, out);
}

// 142389480
void SpotLightViewMatrix(const float *direction, float rotation, float *out)
{
	const float forward[3] = {-direction[0], -direction[1], -direction[2]};
	float left[3], up[3];
	Vec3Basis_RightHanded(forward, left, up);
	const float view[16] = {
		-left[0], up[0], forward[0], 0,
		-left[1], up[1], forward[1], 0,
		-left[2], up[2], forward[2], 0,
		0, 0, 0, 1
	};
	RotateSpotView(view, rotation, out);
}

// 142389660
void SpotLightViewMatrixOrientedUp(const float *direction, float rotation, float *out)
{
	float axis[3][3] = {{-direction[0], -direction[1], -direction[2]}};
	float angles[3], view[16];
	vectosignedangles(axis[0], angles);
	AngleVectors(angles, nullptr, nullptr, axis[2]);
	Vec3Cross(axis[2], axis[0], axis[1]);
	const float origin[3] = {};
	MatrixForViewer(origin, axis, view);
	RotateSpotView(view, rotation, out);
}

// 1423899C0
void MatrixForViewer(const float *origin, const float (*axis)[3], float *out)
{
	// Invert even when the axes are orthonormal. The columns of the view are right, up and forward.
	float inverse[3][3];
	MatrixInverse(axis, inverse);
	for (int j = 0; j < 3; j++)
	{
		const int column = (j + 1) % 3;
		for (int i = 0; i < 3; i++)
			out[4 * i + j] = j == 0 ? -inverse[i][column] : inverse[i][column];
		out[12 + j] = -(out[j] * origin[0] + out[4 + j] * origin[1] + out[8 + j] * origin[2]);
	}
	out[3] = out[7] = out[11] = 0.0f;
	out[15] = 1.0f;
}

// 142389B10
void AnglesSubtract(const float *v1, const float *v2, float *out)
{
	for (int i = 0; i < 3; i++)
		out[i] = Normalize180(v1[i] - v2[i]);
}

// 142389BE0
float AngleNormalize360(float angle)
{
	const float turns = angle * (1.0f / 360.0f);
	const float degrees = (turns - floorf(turns)) * 360.0f;
	// A small negative fraction can round to a whole turn after subtracting -1.
	return degrees - 360.0f >= 0.0f ? degrees - 360.0f : degrees;
}

// 142389C30
float AngleDelta(float angle1, float angle2)
{
	return Normalize180(angle1 - angle2);
}

// 142389C80
void ExpandBoundsToWidth(float *mins, float *maxs)
{
	const float x = maxs[0] - mins[0];
	const float y = maxs[1] - mins[1];
	const float width = x - y < 0.0f ? y : x;
	const float height = maxs[2] - mins[2];
	if (width > height)
	{
		const float extra = (width - height) * 0.5f;
		mins[2] -= extra;
		maxs[2] += extra;
	}
}

// 142389CE0
void AddPointToBounds(const float *point, float *mins, float *maxs)
{
	for (int i = 0; i < 3; i++)
	{
		if (mins[i] > point[i])
			mins[i] = point[i];
		if (point[i] > maxs[i])
			maxs[i] = point[i];
	}
}

// 142389D50
void AxisCopy(const float in[3][3], float out[3][3])
{
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			out[i][j] = in[i][j];
}

// 142389D90
void AxisToAngles(const float axis[3][3], float *angles)
{
	vectoangles(axis[0], angles);
	angles[2] = AxisRoll(axis[1], angles);
}

// 142389F10
void Axis4ToAngles(const float axis[3][4], float *angles)
{
	vectoangles(axis[0], angles);
	angles[2] = AxisRoll(axis[1], angles);
}

// 14238A0A0
int IntersectPlanes(const float *const *planes, float *xyz)
{
	// The Store code widens every component before evaluating the determinants.
	double a[4], b[4], c[4];
	for (int i = 0; i < 4; i++)
	{
		a[i] = planes[0][i];
		b[i] = planes[1][i];
		c[i] = planes[2][i];
	}
	const double ax = c[2] * b[1] - c[1] * b[2];
	const double bx = c[1] * a[2] - c[2] * a[1];
	const double cx = b[2] * a[1] - b[1] * a[2];
	const double det = bx * b[0] + ax * a[0] + cx * c[0];
	if (fabs(det) < 0.001f)
		return 0;

	const double inv = 1.0 / det;
	xyz[0] = (float)((bx * b[3] + ax * a[3] + cx * c[3]) * inv);
	xyz[1] = (float)(((b[2] * c[0] - c[2] * b[0]) * a[3] +
	                  (c[2] * a[0] - a[2] * c[0]) * b[3] + (a[2] * b[0] - b[2] * a[0]) * c[3]) * inv);
	xyz[2] = (float)(((a[1] * c[0] - c[1] * a[0]) * b[3] +
	                  (c[1] * b[0] - b[1] * c[0]) * a[3] + (b[1] * a[0] - a[1] * b[0]) * c[3]) * inv);
	return 1;
}

static float PlaneError(const float *plane, const float *point)
{
	return fabsf(plane[0] * point[0] + plane[1] * point[1] + plane[2] * point[2] - plane[3]);
}

// 14238A350
void SnapPointToIntersectingPlanes(const float *const *planes, float *xyz, float snapGrid, float snapEpsilon)
{
	float snapped[3];
	for (int i = 0; i < 3; i++)
	{
		const float nearest = floorf(xyz[i] / snapGrid + 0.5f);
		const float candidate = (float)_mm_cvttss_si32(_mm_set_ss(nearest)) * snapGrid;
		snapped[i] = fabsf(candidate - xyz[i]) < snapEpsilon ? candidate : xyz[i];
	}
	if (snapped[0] == xyz[0] && snapped[1] == xyz[1] && snapped[2] == xyz[2])
		return;

	float oldError = snapEpsilon, newError = 0.0f;
	for (int i = 0; i < 3; i++)
	{
		const float before = PlaneError(planes[i], xyz);
		const float after = PlaneError(planes[i], snapped);
		if (before > oldError)
			oldError = before;
		if (after > newError)
			newError = after;
	}
	if (newError < oldError)
	{
		for (int i = 0; i < 3; i++)
			xyz[i] = snapped[i];
	}
}

// 14238A620
int PlaneFromPoints(float *plane, const float *v0, const float *v1, const float *v2, float degenerateEpsilon)
{
	float a[3], b[3];
	for (int i = 0; i < 3; i++)
	{
		a[i] = v2[i] - v0[i];
		b[i] = v1[i] - v0[i];
	}
	Vec3Cross(a, b, plane);
	float lengthSq = LengthSquared(plane);
	if (lengthSq < 2.0f)
	{
		if (lengthSq == 0.0f)
			return 0;
		const float epsilonSq = degenerateEpsilon * degenerateEpsilon;
		if (lengthSq <= LengthSquared(a) * LengthSquared(b) * epsilonSq)
		{
			// Retry with the other vertex as the origin. Failure leaves the unnormalized normal in plane.
			for (int i = 0; i < 3; i++)
			{
				a[i] = v0[i] - v1[i];
				b[i] = v2[i] - v1[i];
			}
			Vec3Cross(a, b, plane);
			lengthSq = LengthSquared(plane);
			if (lengthSq <= LengthSquared(b) * LengthSquared(a) * epsilonSq)
				return 0;
		}
	}

	const float length = sqrtf(lengthSq);
	for (int i = 0; i < 3; i++)
		plane[i] /= length;
	plane[3] = plane[0] * v0[0] + plane[1] * v0[1] + plane[2] * v0[2];
	return 1;
}

// 14238A900
void VectorRotateAngles(const float *in, const float *angles, float *out)
{
	// Rotate about X, Y, then Z. Each angle is multiplied by single-precision pi before widening.
	float v[3] = {in[0], in[1], in[2]};
	for (int i = 0; i < 3; i++)
	{
		if (angles[i] == 0.0f)
			continue;
		const double radians = (angles[i] * 3.14159274f) / 180.0;
		const double s = sin(radians), c = cos(radians);
		const int j = (i + 1) % 3, k = (i + 2) % 3;
		const double a = v[j], b = v[k];
		v[k] = (float)(b * c + a * s);
		v[j] = (float)(a * c - b * s);
	}
	for (int i = 0; i < 3; i++)
		out[i] = v[i];
}

// 14238AAC0
void AxisToQuat(const float mat[3][3], float *out)
{
	// Try the w, z, x and y constructions in that order. Take the first long enough to normalize.
	const float xx = mat[0][0], yy = mat[1][1], zz = mat[2][2];
	const float dx = mat[1][2] - mat[2][1];
	const float dy = mat[2][0] - mat[0][2];
	const float dz = mat[0][1] - mat[1][0];
	float x = dx, y = dy, z = dz, w = xx + yy + zz + 1.0f;
	float lengthSq = x * x + y * y + z * z + w * w;
	if (!(lengthSq >= 1.0f))
	{
		const float xz = mat[0][2] + mat[2][0];
		const float yz = mat[2][1] + mat[1][2];
		x = xz;
		y = yz;
		z = zz - yy - xx + 1.0f;
		w = dz;
		lengthSq = x * x + y * y + z * z + w * w;
		if (!(lengthSq >= 1.0f))
		{
			const float xy = mat[1][0] + mat[0][1];
			x = xx - yy - zz + 1.0f;
			y = xy;
			z = xz;
			w = dx;
			lengthSq = x * x + y * y + z * z + w * w;
			if (!(lengthSq >= 1.0f))
			{
				x = xy;
				y = yy - xx - zz + 1.0f;
				z = yz;
				w = dy;
				lengthSq = y * y + x * x + z * z + w * w;
			}
		}
	}
	const float invLength = 1.0f / sqrtf(lengthSq);
	out[0] = x * invLength;
	out[1] = y * invLength;
	out[2] = z * invLength;
	out[3] = w * invLength;
}

// 14238AD20
void QuatLerp(const float *qa, const float *qb, float frac, float *out)
{
	if (!(QuatDot(qa, qb) >= 0.0f))
	{
		for (int i = 0; i < 4; i++)
			out[i] = -qb[i];
		qb = out;
	}
	for (int i = 0; i < 4; i++)
		out[i] = (qb[i] - qa[i]) * frac + qa[i];
}

// 14238AE70
void colorTempToXYZ(float temperature, float *xyz)
{
	// Approximate the Planckian locus in CIE 1960 (u,v), then convert to XYZ with Y = 1.
	const double t = temperature;
	const double t2 = t * t;
	const double u = (t * 1e-4 * 1.54118254 + 0.860117757 + t2 * 1e-7 * 1.28641212) /
	                 (t * 1e-4 * 8.42420235 + 1.0 + t2 * 1e-7 * 7.08145163);
	const double v = (t2 * 1e-8 * 4.20481691 + (t * 1e-5 * 4.22806245 + 0.317398726)) /
	                 (1.0 - t * 1e-5 * 2.89741816 + t2 * 1e-7 * 1.61456053);
	const double denominator = u + u - v * 8.0 + 4.0;
	const double x = u * 3.0 / denominator;
	const double y = (v + v) / denominator;
	xyz[0] = (float)(x / y);
	xyz[1] = 1.0f;
	xyz[2] = (float)((1.0 - x - y) / y);
	xyz[3] = 0.0f;
}

// 14238AFA0
void colorTempMatrix(float *matrix, float temperature)
{
	// Bradford chromatic adaptation. The Store coefficients are row-major (143387FB0..1433880AF).
	static const float xyzToRGB[16] = {
		3.24071f, -0.969258f, 0.0556352f, 0,
		-1.53726f, 1.87599f, -0.203996f, 0,
		-0.498571f, 0.0415557f, 1.05707f, 0,
		0, 0, 0, 1
	};
	static const float invBradford[16] = {
		0.986993f, 0.432305f, -0.008529f, 0,
		-0.147054f, 0.51836f, 0.040043f, 0,
		0.159963f, 0.049291f, 0.968487f, 0,
		0, 0, 0, 1
	};
	static const float bradford[16] = {
		0.8951f, -0.7502f, 0.0389f, 0,
		0.2664f, 1.7135f, -0.0685f, 0,
		-0.1614f, 0.0367f, 1.0296f, 0,
		0, 0, 0, 1
	};
	static const float rgbToXYZ[16] = {
		0.4124f, 0.2126f, 0.0193f, 0,
		0.3576f, 0.7152f, 0.1192f, 0,
		0.1805f, 0.0722f, 0.9505f, 0,
		0, 0, 0, 1
	};

	float reference[4], target[4], adaptation[16] = {};
	colorTempToXYZ(6500.0f, reference);
	colorTempToXYZ(temperature, target);
	for (int i = 0; i < 3; i++)
	{
		const float ref = bradford[4 + i] + (reference[0] * bradford[i] + reference[2] * bradford[8 + i]);
		const float dst = bradford[4 + i] + (target[0] * bradford[i] + target[2] * bradford[8 + i]);
		adaptation[i * 5] = dst / ref;
	}
	adaptation[15] = 1.0f;

	float a[16], b[16];
	MatrixMultiply44(bradford, adaptation, a);
	MatrixMultiply44(a, invBradford, b);
	MatrixMultiply44(rgbToXYZ, b, a);
	MatrixMultiply44(a, xyzToRGB, matrix);
	for (int i = 0; i < 12; i += 4)
		for (int j = 0; j < 3; j++)
			matrix[i + j] = floorf((matrix[i + j] + 0.5f / 1024.0f) * 1024.0f) / 1024.0f;
}

// 14238B2B0
int IntersectLineSegments2D(const float *a0, const float *a1, const float *b0, const float *b1, float *point)
{
	for (int i = 0; i < 2; i++)
	{
		const bool reverseA = a1[i] - a0[i] < 0.0f;
		const bool reverseB = b0[i] - b1[i] > 0.0f;
		if ((reverseB ? b1[i] : b0[i]) > (reverseA ? a0[i] : a1[i]) ||
		    (reverseA ? a1[i] : a0[i]) > (reverseB ? b0[i] : b1[i]))
			return 0;
	}

	const float ax = a1[0] - a0[0], ay = a1[1] - a0[1];
	const float bx = b0[0] - b1[0], by = b0[1] - b1[1];
	const float dx = a0[0] - b0[0], dy = a0[1] - b0[1];
	const float denominator = ay * bx - by * ax;
	const float a = dx * by - dy * bx;
	const float b = dy * ax - dx * ay;
	const float lower = denominator > 0.0f ? 0.0f : denominator;
	const float upper = denominator > 0.0f ? denominator : 0.0f;
	if (a < lower || a > upper || b < lower || b > upper || fabsf(denominator) < 0.001f)
		return 0;

	// The original adds a signed half-unit before division, including a negative half for zero displacement.
	for (int i = 0; i < 2; i++)
	{
		const float n = a * (i == 0 ? ax : ay);
		const bool sameSign = (n > 0.0f && denominator > 0.0f) || (n < 0.0f && denominator < 0.0f);
		const float bias = sameSign ? denominator : -denominator;
		point[i] = (bias * 0.5f + n) / denominator + a0[i];
	}
	return 1;
}

// 14238B530
bool ObbSphereIntersect(const float worldToBox[4][3], const float *halfExtents, const float *center, float radius)
{
	float local[3];
	MatrixTransformVector43(center, worldToBox, local);
	float delta[3];
	for (int i = 0; i < 3; i++)
	{
		const float hi = halfExtents[i];
		const float capped = hi < local[i] ? hi : local[i];
		delta[i] = local[i] - (-hi > capped ? -hi : capped);
	}
	return radius * radius >= delta[1] * delta[1] + delta[0] * delta[0] + delta[2] * delta[2];
}

// 14238B640
float MatrixDeterminant(const float in[3][3])
{
	const float *a = in[0], *b = in[1], *c = in[2];
	const float minor00 = b[1] * c[2] - b[2] * c[1];
	const float minor10 = a[1] * c[2] - a[2] * c[1];
	const float minor20 = a[1] * b[2] - a[2] * b[1];
	return minor00 * a[0] - minor10 * b[0] + minor20 * c[0];
}

// 14238B6D0
void MatrixInverseDet(const float in[3][3], float determinant, float out[3][3])
{
	const float *a = in[0], *b = in[1], *c = in[2];
	const float scale = 1.0f / determinant;

	out[0][0] = (b[1] * c[2] - b[2] * c[1]) * scale;
	out[0][1] = -(a[1] * c[2] - c[1] * a[2]) * scale;
	out[0][2] = (a[1] * b[2] - a[2] * b[1]) * scale;
	out[1][0] = -(b[0] * c[2] - c[0] * b[2]) * scale;
	out[1][1] = (a[0] * c[2] - c[0] * a[2]) * scale;
	out[1][2] = -(a[0] * b[2] - b[0] * a[2]) * scale;
	out[2][0] = (c[1] * b[0] - c[0] * b[1]) * scale;
	out[2][1] = -(c[1] * a[0] - c[0] * a[1]) * scale;
	out[2][2] = (b[1] * a[0] - b[0] * a[1]) * scale;
}
