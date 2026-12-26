// universal/com_math.h (reconstructed)
// Row-major matrices, with vectors multiplied on the left.
#pragma once

void MatrixMultiply44(const float *in1, const float *in2, float *out);
void MatrixTranspose(const float in[3][3], float out[3][3]);
void MatrixInverse(const float in[3][3], float out[3][3]);
void MatrixInverseOrthogonal43(const float in[4][3], float out[4][3]);
void MatrixInverse44(const float *in, float *out);
void MatrixTransformVector43(const float *in, const float matrix[4][3], float *out);
void UnitQuatToAxis(const float *quat, float axis[3][3]);
void MatrixForViewer(const float *origin, const float (*axis)[3], float *out);
