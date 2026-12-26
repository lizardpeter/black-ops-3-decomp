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

void MatrixIdentity33(float out[3][3]);
void MatrixSet44(float *out, const float *origin, const float axis[3][3], float scale);
void MatrixMultiply(const float in1[3][3], const float in2[3][3], float out[3][3]);
void MatrixMultiply34(const float in1[3][4], const float in2[3][4], float out[3][4]);
void MatrixVecMultiplyProject(const float *matrix, const float *in, float *out);
void MatrixMultiplyEquals(const float in[3][3], float out[3][3]);
void MatrixMultiply43(const float in1[4][3], const float in2[4][3], float out[4][3]);

void AxisCopy(const float in[3][3], float out[3][3]);

float LinearTrack(float tgt, float cur, float rate, float deltaTime);
float LinearTrackAngle(float tgt, float cur, float rate, float deltaTime);
float DiffTrackAngle(float tgt, float cur, float rate, float deltaTime);
float GraphGetValueFromFraction(int knotCount, const float knots[][2], float fraction);

void AnglesSubtract(const float *v1, const float *v2, float *out);
float AngleNormalize360(float angle);
float AngleDelta(float angle1, float angle2);

float vectoyaw(const float *vec);
float vectopitch(const float *vec);
void vectoangles(const float *vec, float *angles);
void YawVectors(float yaw, float *forward, float *right);

void AxisToAngles(const float axis[3][3], float *angles);
void Axis4ToAngles(const float axis[3][4], float *angles);

void QuatTransform(const float *quat, const float *in, float *out);
void QuatSlerp(const float *from, const float *to, float frac, float *result);

void AxisToQuat(const float mat[3][3], float *out);
void QuatLerp(const float *qa, const float *qb, float frac, float *out);

float MatrixDeterminant(const float in[3][3]);
void MatrixInverseDet(const float in[3][3], float determinant, float out[3][3]);

int ConvexHullIntersectsAABB(const float planes[][4], unsigned int numPlanes, const float *mins, const float *maxs);

void ExpandBoundsToWidth(float *mins, float *maxs);
void AddPointToBounds(const float *point, float *mins, float *maxs);

int IntersectLineSegments2D(const float *a0, const float *a1, const float *b0, const float *b1, float *point);
bool ObbSphereIntersect(const float worldToBox[4][3], const float *halfExtents, const float *center, float radius);

int IntersectPlanes(const float *const *planes, float *xyz);
void SnapPointToIntersectingPlanes(const float *const *planes, float *xyz, float snapGrid, float snapEpsilon);
int PlaneFromPoints(float *plane, const float *v0, const float *v1, const float *v2, float degenerateEpsilon);

float Vec3Normalize(float *v);

void RotatePointAroundVector(float *dst, const float *dir, const float *point, float degrees);
void RotateAroundDirection(float axis[3][3], float yaw);
void Vec3Basis_RightHanded(const float *forward, float *left, float *up);

void PerpendicularVector(const float *src, float *dst);

double I_normCDF(double x);
double I_invNormCDF(double probability);

void VectorRotateAngles(const float *in, const float *angles, float *out);

void colorTempToXYZ(float temperature, float *xyz);
void colorTempMatrix(float *matrix, float temperature);
