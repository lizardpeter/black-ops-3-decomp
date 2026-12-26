// xanim/xanim_calc.h (reconstructed)
#pragma once
#include "xanim/dobj.h"
#include "xanim/xanim.h"

struct XAnimTime
{
    float time;
    float frameFrac;
    unsigned int frameIndex;
};

struct XAnimCalcAnimInfo
{
    char pad0[0x18030];
    unsigned int ignorePartBits[12];
};

static_assert(__builtin_offsetof(DObj, numCosmeticBones) == 0x11A);
static_assert(__builtin_offsetof(XAnimParts, bExtraChannel) == 0x2A);
static_assert(__builtin_offsetof(XAnimParts, deltaPart) == 0xF0);

void XAnimClearRotTransArray(const DObj *obj, DObjAnimMat *rotTransArray, const XAnimCalcAnimInfo *info, DObjAnimMat *cosmeticBones);
bool DObjAnimHasExtraChannel_r(const XAnimInfo *info);
void XAnimMergePartBits(unsigned int *bits, const unsigned int *other);
void XAnim_GetTimeIndex8(const XAnimTime *time, const unsigned char *indices, int tableSize, int *index, float *frac);
void XAnim_GetTimeIndex16(const XAnimTime *time, const unsigned short *indices, int tableSize, int *index, float *frac);
