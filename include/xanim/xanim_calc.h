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

struct XAnimPartTrans
{
    unsigned short size;
    unsigned char smallTrans;
    char pad3[5];
    float mins[3];
    float step[3];
    const void *frames;
    unsigned char indices[1];
};

struct XAnimDeltaQuat
{
    unsigned short size;
    char pad2[6];
    union
    {
        const unsigned short *frames;
        unsigned short frame0[4];
    };
    unsigned char indices[1];
};

struct XAnimDeltaPart
{
    XAnimPartTrans *trans;
    XAnimDeltaQuat *quat2;
    XAnimDeltaQuat *quat;
};

static_assert(__builtin_offsetof(XAnimPartTrans, indices) == 0x28);
static_assert(__builtin_offsetof(XAnimDeltaQuat, indices) == 0x10);

void XAnim_CalcRotDeltaDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcPosDeltaDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcRotDeltaDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcPosDeltaDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcRotDelta3DDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcRotDelta3DDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out);
void XAnim_CalcDeltaForTime(const XAnimParts *anim, float time, float *rotDelta, float *posDelta);
void XAnim_CalcDelta3DForTime(const XAnimParts *anim, float time, float *rotDelta, float *posDelta);

// Weighted accumulation and additive composition. The original Store helper names are unknown.
void sub_142406ED0(int count, const XAnimCalcAnimInfo *info, float weight, const DObjAnimMat *src, DObjAnimMat *dest);
void sub_142407170(int count, const XAnimCalcAnimInfo *info, float weight, const DObjAnimMat *src, DObjAnimMat *dest);
void sub_1424073B0(DObjAnimMat *base, DObjAnimMat *delta, float weight, int count, const XAnimCalcAnimInfo *info);
void sub_1424076D0(DObjAnimMat *base, DObjAnimMat *delta, float weight, int count);
