// xanim/xanim_calc.cpp (reconstructed)
#include <math.h>
#include <string.h>
#include "script/scr_memtree.h"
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

// 142404DC0
void XAnimCalcExtraLeaf(const XAnimInfo *info, float weight, float *dest, short numBones,
                        float *cosmetic, unsigned short numCosmeticBones, bool *initialized)
{
    if (!info->parts->bExtraChannel)
        return;
    if (*initialized)
    {
        XAnimAccumulateExtra(info->parts, info->animToModel, info->state.currentAnimTime, weight, dest, nullptr, cosmetic);
        return;
    }

    unsigned int bits[12] = {};
    unsigned int cosmeticBits[24] = {};
    XAnimSetExtra(info->parts, info->animToModel, info->state.currentAnimTime, weight, dest, bits, cosmetic, cosmeticBits);
    for (int i = 0; i < numBones; ++i)
        if (!(bits[i >> 5] & (0x80000000u >> (i & 31))))
            dest[i] = 0.0f;
    for (int i = 0; i < numCosmeticBones; ++i)
        if (!(cosmeticBits[i >> 5] & (0x80000000u >> (i & 31))))
            cosmetic[i] = 0.0f;
    *initialized = true;
}

// 142405200
void XAnimCalcExtra(const DObj *obj, const XAnimInfo *info, float weight, float *dest, short numBones,
                    float *cosmetic, unsigned short numCosmeticBones, bool *initialized)
{
    if (info->animToModel)
        XAnimCalcExtraLeaf(info, weight, dest, numBones, cosmetic, numCosmeticBones, initialized);
    else
    {
        for (unsigned int i = info->children; i; i = g_xAnimInfo[i].next)
        {
            const XAnimInfo &child = g_xAnimInfo[i];
            if (child.state.weight != 0.0f)
                XAnimCalcExtra(obj, &child, child.state.weight * weight, dest, numBones, cosmetic, numCosmeticBones, initialized);
        }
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

// Wide frame indices can follow a byte-packed value array at an odd address.
template <typename Index>
static Index FrameIndex(const Index *indices, int key)
{
    Index frame;
    __builtin_memcpy(&frame, (const unsigned char *)indices + key * sizeof(Index), sizeof(Index));
    return frame;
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
        if (time->frameIndex < FrameIndex(indices, key))
            high = key;
        else if (time->frameIndex >= FrameIndex(indices, key + 1))
            low = key + 1;
        else
            break;
        key = (low + high) >> 1;
    }
    *index = key;
    int start = FrameIndex(indices, key);
    *frac = (time->frameFrac - start) / (FrameIndex(indices, key + 1) - start);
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

static float QuatDot(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

static void AccumulatePose(const DObjAnimMat &src, DObjAnimMat &dest, float weight)
{
    float dot = QuatDot(src.quat, dest.quat);
    float lengthSq = QuatDot(src.quat, src.quat);
    if (lengthSq != 0.0f)
    {
        int bits = 0x5F3759DF - (__builtin_bit_cast(int, lengthSq) >> 1);
        float estimate = __builtin_bit_cast(float, bits);
        float factor = (1.5f - lengthSq * 0.5f * estimate * estimate) * estimate * weight;
        for (int i = 0; i < 4; ++i)
            dest.quat[i] += (dot < 0.0f ? -src.quat[i] : src.quat[i]) * factor;
    }
    if (src.transWeight != 0.0f)
    {
        float factor = weight / src.transWeight;
        for (int i = 0; i < 3; ++i)
            dest.trans[i] += factor * src.trans[i];
        dest.transWeight += weight;
    }
}

// Packed channel headers are byte-aligned: a run of skipped bones is just a 16-bit tag,
// otherwise the tag gives the count of frame indices followed by that many byte values.
template <typename Index, bool Accumulate>
static void ExtraChannels(const XAnimParts *parts, const unsigned short *map, float time, float weight,
                          float *dest, unsigned int *bits, float *cosmetic, unsigned int *cosmeticBits, bool end)
{
    const unsigned char *data = parts->extra;
    for (int i = 0; i < parts->extraChannelCount; ++i)
    {
        unsigned short count;
        __builtin_memcpy(&count, data, 2);
        data += 2;
        if (count & 0x8000)
        {
            i += count & 0x7FFF;
            continue;
        }
        float scale, bias;
        __builtin_memcpy(&scale, data, 4);
        __builtin_memcpy(&bias, data + 4, 4);
        const unsigned char *indices = data + 8;
        const unsigned char *values = indices + count * sizeof(Index);
        data = values + count;
        unsigned short bone = map[i];
        if (bone == 0x17F)
            continue;

        int index = bone & 0x7FFF;
        float *out = (bone & 0x8000) ? cosmetic : dest;
        float sample;
        if (end)
            sample = values[count - 1];
        else
        {
            int key;
            float frac;
            DeltaKey<Index>(time, parts->numframes, indices, count, &key, &frac);
            sample = (values[key + 1] - values[key]) * frac + values[key];
        }

        float value = (sample * scale + bias) * weight;
        if (Accumulate)
            out[index] += value;
        else
        {
            unsigned int *written = (bone & 0x8000) ? cosmeticBits : bits;
            written[index >> 5] |= 0x80000000u >> (index & 31);
            out[index] = value;
        }
    }
}

// 142406810
void XAnimAccumulateExtra(const XAnimParts *parts, unsigned int animToModel, float time, float weight,
                          float *dest, unsigned int *bits, float *cosmetic)
{
    const unsigned short *map = (const unsigned short *)(ScrStringValue(animToModel) + 0x32);
    if (time < 1.0f && parts->numframes)
    {
        if (parts->numframes < 256)
            XAnimAccumulateExtra8(parts, map, time, weight, dest, bits, cosmetic);
        else
            XAnimAccumulateExtra16(parts, map, time, weight, dest, bits, cosmetic);
    }
    else if (parts->numframes < 256)
        ExtraChannels<unsigned char, true>(parts, map, time, weight, dest, bits, cosmetic, nullptr, true);
    else
        ExtraChannels<unsigned short, true>(parts, map, time, weight, dest, bits, cosmetic, nullptr, true);
}

// 142406A10
void XAnimSetExtra(const XAnimParts *parts, unsigned int animToModel, float time, float weight,
                   float *dest, unsigned int *bits, float *cosmetic, unsigned int *cosmeticBits)
{
    const unsigned short *map = (const unsigned short *)(ScrStringValue(animToModel) + 0x32);
    if (time < 1.0f && parts->numframes)
    {
        if (parts->numframes < 256)
            XAnimSetExtra8(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits);
        else
            XAnimSetExtra16(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits);
    }
    else if (parts->numframes < 256)
        ExtraChannels<unsigned char, false>(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits, true);
    else
        ExtraChannels<unsigned short, false>(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits, true);
}

// 142406ED0  Accumulate the pose for unmasked bones.
void sub_142406ED0(int count, const XAnimCalcAnimInfo *info, float weight, const DObjAnimMat *src, DObjAnimMat *dest)
{
    for (int i = 0; i < count; ++i)
        if (!(info->ignorePartBits[i >> 5] & (0x80000000u >> (i & 31))))
            AccumulatePose(src[i], dest[i], weight);
}

// 142407170  Accumulate the entire cosmetic pose.
void sub_142407170(int count, const XAnimCalcAnimInfo *info, float weight, const DObjAnimMat *src, DObjAnimMat *dest)
{
    for (int i = 0; i < count; ++i)
        AccumulatePose(src[i], dest[i], weight);
}

static void ApplyAdditivePose(DObjAnimMat &base, DObjAnimMat &delta, float weight)
{
    float *q = delta.quat;
    float lengthSq = QuatDot(q, q);
    if (lengthSq != 0.0f)
    {
        // The weighted rotation is written back to the delta array before composition.
        float length = sqrtf(lengthSq);
        float inv = 1.0f / length;
        float factor = length * weight;
        for (int i = 0; i < 4; ++i)
            q[i] *= inv;
        for (int i = 0; i < 3; ++i)
            q[i] *= factor;
        q[3] = factor * q[3] + (1.0f - factor);

        float x = base.quat[0], y = base.quat[1], z = base.quat[2], w = base.quat[3];
        base.quat[0] = q[3] * x + q[0] * w + y * q[2] - z * q[1];
        base.quat[1] = w * q[1] - x * q[2] + y * q[3] + q[0] * z;
        base.quat[2] = x * q[1] + w * q[2] - q[0] * y + z * q[3];
        base.quat[3] = w * q[3] - x * q[0] - y * q[1] - z * q[2];
    }
    for (int i = 0; i < 3; ++i)
        base.trans[i] += weight * delta.trans[i];
}

// 1424073B0  Compose an additive layer on the unmasked bones.
void sub_1424073B0(DObjAnimMat *base, DObjAnimMat *delta, float weight, int count, const XAnimCalcAnimInfo *info)
{
    for (int i = 0; i < count; ++i)
        if (!(info->ignorePartBits[i >> 5] & (0x80000000u >> (i & 31))))
            ApplyAdditivePose(base[i], delta[i], weight);
}

// 1424076D0  Compose the entire additive cosmetic layer.
void sub_1424076D0(DObjAnimMat *base, DObjAnimMat *delta, float weight, int count)
{
    for (int i = 0; i < count; ++i)
        ApplyAdditivePose(base[i], delta[i], weight);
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

// 142408620
void XAnimAccumulateExtra8(const XAnimParts *parts, const unsigned short *map, float time, float weight,
                           float *dest, unsigned int *bits, float *cosmetic)
{
    ExtraChannels<unsigned char, true>(parts, map, time, weight, dest, bits, cosmetic, nullptr, false);
}

// 142408840
void XAnimAccumulateExtra16(const XAnimParts *parts, const unsigned short *map, float time, float weight,
                            float *dest, unsigned int *bits, float *cosmetic)
{
    ExtraChannels<unsigned short, true>(parts, map, time, weight, dest, bits, cosmetic, nullptr, false);
}

// 142408A60
void XAnimSetExtra8(const XAnimParts *parts, const unsigned short *map, float time, float weight,
                    float *dest, unsigned int *bits, float *cosmetic, unsigned int *cosmeticBits)
{
    ExtraChannels<unsigned char, false>(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits, false);
}

// 142408CC0
void XAnimSetExtra16(const XAnimParts *parts, const unsigned short *map, float time, float weight,
                     float *dest, unsigned int *bits, float *cosmetic, unsigned int *cosmeticBits)
{
    ExtraChannels<unsigned short, false>(parts, map, time, weight, dest, bits, cosmetic, cosmeticBits, false);
}
