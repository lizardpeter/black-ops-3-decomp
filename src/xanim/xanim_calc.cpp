// xanim/xanim_calc.cpp (reconstructed)
#include <string.h>
#include "xanim/xanim_calc.h"

// 142404D00
void XAnimClearRotTransArray(const DObj *obj, DObjAnimMat *rotTransArray, const XAnimCalcAnimInfo *info, DObjAnimMat *cosmeticBones)
{
    if (cosmeticBones)
    {
        for (int i = 0; i < obj->numCosmeticBones; ++i)
            memset(cosmeticBones + i, 0, sizeof(DObjAnimMat));
    }
    else
    {
        for (int i = 0; i < obj->numBones; ++i)
            if (!(info->ignorePartBits[i >> 5] & (0x80000000u >> (i & 31))))
                memset(rotTransArray + i, 0, sizeof(DObjAnimMat));
    }
}

// 142406150
bool DObjAnimHasExtraChannel_r(const XAnimInfo *info)
{
    if (info->animToModel)
        return info->parts->bExtraChannel != 0;

    for (unsigned int i = info->children; i; i = g_xAnimInfo[i].next)
        if (g_xAnimInfo[i].state.weight != 0.0f && DObjAnimHasExtraChannel_r(&g_xAnimInfo[i]))
            return true;
    return false;
}

// 142406560
void XAnimMergePartBits(unsigned int *bits, const unsigned int *other)
{
    for (int i = 0; i < 12; ++i)
        bits[i] |= other[i];
}

template <typename Index>
static void GetTimeIndex(const XAnimTime *time, const Index *indices, int tableSize, int *index, float *frac)
{
    // Start near the proportional frame. A nonuniform key table can put the frame on either side.
    int key = (int)(time->time * tableSize);
    int low = 0;
    int high = tableSize;
    while (true)
    {
        if (time->frameIndex < indices[key])
            high = key;
        else if (time->frameIndex >= indices[key + 1])
            low = key + 1;
        else
            break;
        key = (low + high) >> 1;
    }
    *index = key;
    *frac = (time->frameFrac - indices[key]) / (indices[key + 1] - indices[key]);
}

// 1424065D0
void XAnim_GetTimeIndex8(const XAnimTime *time, const unsigned char *indices, int tableSize, int *index, float *frac)
{
    GetTimeIndex(time, indices, tableSize, index, frac);
}

// 1424066F0
void XAnim_GetTimeIndex16(const XAnimTime *time, const unsigned short *indices, int tableSize, int *index, float *frac)
{
    GetTimeIndex(time, indices, tableSize, index, frac);
}
