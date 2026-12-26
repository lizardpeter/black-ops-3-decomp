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

// Store expands the packed sign and 15 magnitude bits and applies the exponent bias with a multiply.
// This also preserves the original treatment of the largest exponent values.
static float UnpackRotation(unsigned short value)
{
    unsigned int bits = ((value & 0x8000u) << 16) | ((value & 0x7FFFu) << 13);
    return __builtin_bit_cast(float, bits) * 0x1p112f;
}

template <typename Index>
static void DeltaKey(float time, int frameCount, const unsigned char *indices, int size, int *key, float *frac)
{
    float frame = frameCount * time;
    XAnimTime t = { time, frame, (unsigned int)(int)frame };
    GetTimeIndex(&t, (const Index *)indices, size, key, frac);
}

template <int Components, typename Index>
static void RotationDelta(const XAnimDeltaQuat *quat, float time, int frameCount, bool end, float *out)
{
    if (!quat)
    {
        for (int i = 0; i < Components; ++i)
            out[i] = (i == Components - 1) ? 1.0f : 0.0f;
        return;
    }
    if (!quat->size || end)
    {
        const unsigned short *packed = quat->size ? quat->frames + Components * quat->size : quat->frame0;
        for (int i = 0; i < Components; ++i)
            out[i] = UnpackRotation(packed[i]);
        return;
    }
    int key;
    float frac;
    DeltaKey<Index>(time, frameCount, quat->indices, quat->size, &key, &frac);
    const unsigned short *frames = quat->frames + Components * key;
    for (int i = 0; i < Components; ++i)
    {
        float a = UnpackRotation(frames[i]);
        float b = UnpackRotation(frames[i + Components]);
        out[i] = (b - a) * frac + a;
    }
}

static float PositionFrame(const XAnimPartTrans *trans, int index)
{
    if (trans->smallTrans)
        return ((const unsigned char *)trans->frames)[index];
    return ((const unsigned short *)trans->frames)[index];
}

template <typename Index>
static void PositionDelta(const XAnimPartTrans *trans, float time, int frameCount, bool end, float *out)
{
    if (!trans)
    {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        return;
    }
    if (!trans->size)
    {
        for (int i = 0; i < 3; ++i)
            out[i] = trans->mins[i];
    }
    else
    {
        int key = trans->size;
        float frac = 0.0f;
        if (!end)
            DeltaKey<Index>(time, frameCount, trans->indices, trans->size, &key, &frac);
        for (int i = 0; i < 3; ++i)
        {
            float value = PositionFrame(trans, key * 3 + i);
            if (!end)
                value += (PositionFrame(trans, (key + 1) * 3 + i) - value) * frac;
            out[i] = trans->step[i] * value + trans->mins[i];
        }
    }
    out[3] = 0.0f;
}

// 1424079C0
void XAnim_CalcRotDeltaDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    RotationDelta<2, unsigned char>(delta->quat2, time, frameCount, false, out);
}

// 142407BC0
void XAnim_CalcPosDeltaDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    PositionDelta<unsigned char>(delta->trans, time, frameCount, false, out);
}

// 142407DC0
void XAnim_CalcRotDeltaDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    RotationDelta<2, unsigned short>(delta->quat2, time, frameCount, false, out);
}

// 142407FC0
void XAnim_CalcPosDeltaDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    PositionDelta<unsigned short>(delta->trans, time, frameCount, false, out);
}

// 1424081C0
void XAnim_CalcRotDelta3DDuring8(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    RotationDelta<4, unsigned char>(delta->quat, time, frameCount, false, out);
}

// 1424083F0
void XAnim_CalcRotDelta3DDuring16(const XAnimDeltaPart *delta, float time, int frameCount, float *out)
{
    RotationDelta<4, unsigned short>(delta->quat, time, frameCount, false, out);
}

// 1424061F0
void XAnim_CalcDeltaForTime(const XAnimParts *anim, float time, float *rotDelta, float *posDelta)
{
    const XAnimDeltaPart *delta = anim->deltaPart;
    int frames = anim->numframes;
    if (time == 1.0f || !frames)
    {
        RotationDelta<2, unsigned char>(delta->quat2, time, frames, true, rotDelta);
        PositionDelta<unsigned char>(delta->trans, time, frames, true, posDelta);
    }
    else if (frames < 256)
    {
        XAnim_CalcRotDeltaDuring8(delta, time, frames, rotDelta);
        XAnim_CalcPosDeltaDuring8(delta, time, frames, posDelta);
    }
    else
    {
        XAnim_CalcRotDeltaDuring16(delta, time, frames, rotDelta);
        XAnim_CalcPosDeltaDuring16(delta, time, frames, posDelta);
    }
}

// 142406380
void XAnim_CalcDelta3DForTime(const XAnimParts *anim, float time, float *rotDelta, float *posDelta)
{
    const XAnimDeltaPart *delta = anim->deltaPart;
    int frames = anim->numframes;
    if (time == 1.0f || !frames)
    {
        RotationDelta<4, unsigned char>(delta->quat, time, frames, true, rotDelta);
        PositionDelta<unsigned char>(delta->trans, time, frames, true, posDelta);
    }
    else if (frames < 256)
    {
        XAnim_CalcRotDelta3DDuring8(delta, time, frames, rotDelta);
        XAnim_CalcPosDeltaDuring8(delta, time, frames, posDelta);
    }
    else
    {
        XAnim_CalcRotDelta3DDuring16(delta, time, frames, rotDelta);
        XAnim_CalcPosDeltaDuring16(delta, time, frames, posDelta);
    }
}
