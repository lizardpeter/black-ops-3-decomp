// universal/com_math_anglevectors.h (reconstructed)
#pragma once

void AngleVectors(const float *angles, float *forward, float *right, float *up);
void QuatToAxis(const float *quat, float axis[3][3]);
void vectosignedangles(const float *vec, float *angles);
float vectosignedpitch(const float *vec);

void AxisToSignedAngles(const float axis[3][3], float *angles);
