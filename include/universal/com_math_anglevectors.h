// universal/com_math_anglevectors.h (reconstructed)
#pragma once
void AngleVectors(const float *angles, float *forward, float *right, float *up);
void AnglesToAxis(const float *angles, float axis[3][3]);
void AnglesToQuat(const float *angles, float *quat);
void QuatToAxis(const float *quat, float axis[3][3]);
void AxisToSignedAngles(const float axis[3][3], float *angles);
void vectosignedangles(const float *vec, float *angles);
float vectosignedpitch(const float *vec);
