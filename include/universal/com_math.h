// universal/com_math.h (reconstructed)
// Row-major matrices, with vectors multiplied on the left.
#pragma once

void MatrixMultiply44(const float *in1, const float *in2, float *out);
void MatrixInverse33(const float in[3][3], float out[3][3]);
void MatrixInverse44(const float *in, float *out);
void MatrixForViewer(const float *origin, const float (*axis)[3], float *out);
