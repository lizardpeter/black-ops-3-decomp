// universal/com_math.cpp (matrix operations, Microsoft Store build)
// Neighbouring vectoangles is attributed to this file. The matrix names are from behaviour (records/names.tsv).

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
