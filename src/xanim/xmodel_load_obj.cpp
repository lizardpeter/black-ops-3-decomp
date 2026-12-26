// xanim/xmodel_load_obj.cpp (reconstructed)
#include "xanim/xmodel.h"

// 14241B020
int XModelGetStaticBounds(const XModel *model, const float axis[3][3], float *mins, float *maxs)
{
    if (!model->numCollSurfs)
        return 0;

    mins[0] = mins[1] = mins[2] = 3.4028235e+38f;
    maxs[0] = maxs[1] = maxs[2] = -3.4028235e+38f;
    for (int i = 0; i < model->numCollSurfs; ++i)
    {
        const XModelCollSurf &surf = model->collSurfs[i];
        for (int corner = 0; corner < 8; ++corner)
        {
            float x = (corner & 1) ? surf.mins[0] : surf.maxs[0];
            float y = (corner & 2) ? surf.mins[1] : surf.maxs[1];
            float z = (corner & 4) ? surf.mins[2] : surf.maxs[2];
            for (int j = 0; j < 3; ++j)
            {
                float p = x * axis[0][j] + y * axis[1][j] + z * axis[2][j];
                if (p < mins[j])
                    mins[j] = p;
                if (p > maxs[j])
                    maxs[j] = p;
            }
        }
    }
    return 1;
}
