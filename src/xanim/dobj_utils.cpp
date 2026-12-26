// xanim/dobj_utils.cpp (reconstructed)
#include <math.h>
#include <windows.h>
#include "universal/q_shared.h"
#include "xanim/dobj.h"

// 1423FCC90
void DObjGetBoneInfo(const DObj *obj, XBoneInfo **boneInfo)
{
    if (obj->numModels == 1 && obj->numSiegeAnimations)
    {
        const GfxSiegeAnimState *state = obj->siegeAnimations[0];
        if (state && state->anims[state->animNow].anim)
        {
            *boneInfo = &state->anims[state->animNow].anim->bonesBounds;
            return;
        }
    }
    for (int i = 0; i < obj->numModels; ++i)
    {
        const XModel *model = obj->models[i];
        for (int j = 0; j < model->numBones; ++j)
            *boneInfo++ = &model->boneInfo[j];
    }
}

// 1423FCD50
int DObjGetModelBoneIndex(const DObj *obj, int modelIndex, unsigned int name, short *index)
{
    short base = 0;
    for (int i = 0; i < obj->numModels; ++i)
    {
        const XModel *model = obj->models[i];
        if (i == modelIndex)
        {
            for (int j = 0; j < model->numBones; ++j)
            {
                if (model->boneNames[j] == name)
                {
                    *index = base + j;
                    return 1;
                }
            }
            break;
        }
        base += model->numBones;
    }
    *index = -1;
    return 0;
}

// 1423FCDF0
void DObjSetLocalTagInternal(DObj *obj, const float *trans, const float *angles, short boneIndex)
{
    DObjAnimMat *mats = (obj->flags & 0x400) ? obj->altMat : obj->mat;
    if (!mats)
        return;

    DObjAnimMat *mat = mats + boneIndex;
    if (angles)
        DObjSetAngles(mat, angles);
    else
    {
        mat->quat[0] = mat->quat[1] = mat->quat[2] = 0.0f;
        mat->quat[3] = 1.0f;
    }
    mat->transWeight = 0.0f;
    for (int i = 0; i < 3; ++i)
        mat->trans[i] = trans[i];
}

// 1423FCE70
void DObjSetAngles(DObjAnimMat *rotTrans, const float *angles)
{
    const float halfRadians = 0.008726646f;
    float yaw = angles[1] * halfRadians;
    float pitch = angles[0] * halfRadians;
    float roll = angles[2] * halfRadians;
    float sy = sinf(yaw), cy = cosf(yaw);
    float sp = sinf(pitch), cp = cosf(pitch);
    float sr = sinf(roll), cr = cosf(roll);

    rotTrans->quat[0] = cp * cy * sr + -sp * sy * cr;
    rotTrans->quat[1] = cp * sy * sr + sp * cy * cr;
    rotTrans->quat[2] = cp * sy * cr - sp * cy * sr;
    rotTrans->quat[3] = cp * cy * cr - -sp * sy * sr;
}

// 1423FD180
int DObjGetBoneIndex(const DObj *obj, unsigned int name, short *index, unsigned int modelMask)
{
    short local = *index;
    if (local == -1)
        return 0;

    // Only the full search checks the model mask. A matching cached index always wins.
    if (local < obj->numBones)
    {
        for (int i = 0; i < obj->numModels; ++i)
        {
            const XModel *model = obj->models[i];
            if (local < model->numBones)
            {
                if (local >= 0 && model->boneNames[local] == name)
                    return 1;
                break;
            }
            local -= model->numBones;
        }
    }

    short base = 0;
    for (int i = 0; i < obj->numModels; ++i)
    {
        const XModel *model = obj->models[i];
        if (modelMask & (1u << (i & 31)))
        {
            for (int j = 0; j < model->numBones; ++j)
            {
                if (model->boneNames[j] == name)
                {
                    *index = base + j;
                    return 1;
                }
            }
        }
        base += model->numBones;
    }
    *index = -1;
    return 0;
}

// 1423FD2A0
int DObjGetModelIndexFromBoneIndex(const DObj *obj, short boneIndex, int *outModelIndex)
{
    if (boneIndex < obj->numBones)
    {
        for (int i = 0; i < obj->numModels; ++i)
        {
            int count = obj->models[i]->numBones;
            if (boneIndex < count)
            {
                *outModelIndex = i;
                return 1;
            }
            boneIndex -= count;
        }
    }
    return 0;
}

// 1423FD310
short DObjGetParentBone(const DObj *obj, short childBoneIndex)
{
    short base = 0;
    for (int i = 0; i < obj->numModels && base <= childBoneIndex; ++i)
    {
        const XModel *model = obj->models[i];
        short local = childBoneIndex - base;
        if (local < model->numBones)
        {
            if (local < model->numRootBones)
                return -1;
            return childBoneIndex - model->parentList[local - model->numRootBones];
        }
        base += model->numBones;
    }
    return -1;
}

// 1423FD3B0
int DObjGetChildBones(const DObj *obj, short parentBone, short *children, int maxChildren, const char *modelName, int offset)
{
    int count = 0;
    short base = 0;
    for (int i = 0; i < obj->numModels; ++i)
    {
        const XModel *model = obj->models[i];
        if (parentBone < model->numBones && (!modelName || !I_stricmp(modelName, model->name)))
        {
            for (int j = model->numRootBones; j < model->numBones; ++j)
            {
                if (parentBone == j - model->parentList[j - model->numRootBones])
                {
                    children[offset + count++] = base + j;
                    if (count == maxChildren)
                        break;
                }
            }
            break;
        }
        parentBone -= model->numBones;
        base += model->numBones;
    }
    return count;
}

// 1423FD4D0
int DObjGetAllChildBones(const DObj *obj, short parentBone, short *children, int maxChildren, const char *modelName, int offset)
{
    int direct = DObjGetChildBones(obj, parentBone, children, maxChildren, modelName, offset);
    int count = direct;
    for (int i = 0; i < direct && count < maxChildren; ++i)
        count += DObjGetAllChildBones(obj, children[offset + i], children, maxChildren - count, modelName, offset + count);
    return count;
}

// 1423FD590
void DObjLock(DObj *obj)
{
    for (;;)
    {
        int expected = 0;
        if (!obj->locked && __atomic_compare_exchange_n(&obj->locked, &expected, 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
            return;
        Sleep(0);
    }
}
