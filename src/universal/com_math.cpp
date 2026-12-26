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
