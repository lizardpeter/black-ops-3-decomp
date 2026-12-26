// xanim/xmodel.cpp (reconstructed)
#include "xanim/xmodel.h"

// 1424189F0
void ConvertQuatToInverseMat(const DObjAnimMat *mat, float axis[4][3])
{
    const float x = mat->quat[0], y = mat->quat[1], z = mat->quat[2], w = mat->quat[3];
    const float sx = x * mat->transWeight;
    const float sy = y * mat->transWeight;
    const float sz = z * mat->transWeight;

    axis[0][0] = 1.0f - (sz * z + sy * y);
    axis[0][1] = y * sx - sz * w;
    axis[0][2] = sy * w + z * sx;
    axis[1][0] = sz * w + y * sx;
    axis[1][1] = 1.0f - (sz * z + sx * x);
    axis[1][2] = z * sy - sx * w;
    axis[2][0] = z * sx - sy * w;
    axis[2][1] = z * sy + sx * w;
    axis[2][2] = 1.0f - (sy * y + sx * x);

    for (int i = 0; i < 3; ++i)
        axis[3][i] = -(axis[1][i] * mat->trans[1] + axis[0][i] * mat->trans[0] + axis[2][i] * mat->trans[2]);
}
