// universal/com_math.cpp (matrix operations, Microsoft Store build)
// Neighbouring vectoangles is attributed to this file. The matrix names are from behaviour (records/names.tsv).

#include <xmmintrin.h>

#include "universal/com_math.h"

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

// 1423889F0
void MatrixInverse33(const float in[3][3], float out[3][3])
{
	const float *a = in[0], *b = in[1], *c = in[2];
	const float minor00 = b[1] * c[2] - b[2] * c[1];
	const float minor10 = a[1] * c[2] - a[2] * c[1];
	const float minor20 = a[1] * b[2] - a[2] * b[1];
	const float scale = 1.0f / (minor00 * a[0] - minor10 * b[0] + minor20 * c[0]);

	out[0][0] = minor00 * scale;
	out[0][1] = -(a[1] * c[2] - c[1] * a[2]) * scale;
	out[0][2] = (a[1] * b[2] - a[2] * b[1]) * scale;
	out[1][0] = -(b[0] * c[2] - c[0] * b[2]) * scale;
	out[1][1] = (a[0] * c[2] - c[0] * a[2]) * scale;
	out[1][2] = -(a[0] * b[2] - b[0] * a[2]) * scale;
	out[2][0] = (c[1] * b[0] - c[0] * b[1]) * scale;
	out[2][1] = -(c[1] * a[0] - c[0] * a[1]) * scale;
	out[2][2] = (b[1] * a[0] - b[0] * a[1]) * scale;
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

// 1423899C0
void MatrixForViewer(const float *origin, const float (*axis)[3], float *out)
{
	// Invert even when the axes are orthonormal. The columns of the view are right, up and forward.
	float inverse[3][3];
	MatrixInverse33(axis, inverse);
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
