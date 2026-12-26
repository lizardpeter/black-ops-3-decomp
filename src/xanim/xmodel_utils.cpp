// xanim/xmodel_utils.cpp (reconstructed)
#include "xanim/xmodel.h"

extern XModelMesh xmodelMeshPool[];
extern unsigned int streamMeshRequestBits[][0x460];
extern unsigned int streamMeshRequests[][0x8C00];
extern int streamMeshBufferIndex;

// 14241B1B0
int XModelCalcLodForDist(const GfxLodParms *parms, float dist, float cullRadius, float scaledRadius,
                         float areaScale, int numLods, const float *averageTriArea)
{
    const float extent = dist - scaledRadius;
    if (extent <= 0.0f || parms->autoLodCullFactor == 0.0f)
        return numLods - 1;

    float minSize = parms->autoMinCullSize;
    if (minSize < 0.0f)
        minSize = 0.0f;
    else if (cullRadius - minSize >= 0.0f)
        minSize = cullRadius;
    if (parms->autoLodCullFactor * scaledRadius < minSize * dist)
        return -1;

    float threshold = parms->autoLodThresholdFactor * parms->autoLodThresholdFactor;
    for (int i = numLods - 1; i > 0; --i)
        if (extent * extent < areaScale * averageTriArea[i] * threshold)
            return i;
    return 0;
}

static void MarkMesh(unsigned int index)
{
    __atomic_fetch_or(&streamMeshRequestBits[streamMeshBufferIndex][index >> 5], 1u << (index & 31), __ATOMIC_SEQ_CST);
}

static void RequestMesh(unsigned int index)
{
    __atomic_fetch_add(&streamMeshRequests[streamMeshBufferIndex][index], 1u, __ATOMIC_SEQ_CST);
    MarkMesh(index);
}

static void UseMesh(unsigned int index)
{
    __atomic_fetch_or(&streamMeshRequests[streamMeshBufferIndex][index], 0x40000000u, __ATOMIC_SEQ_CST);
    MarkMesh(index);
}

// 14241B330
signed char XModelSelectStreamableLod(const XModel *model, signed char desiredLod)
{
    int last = model->numLods - 1;
    if (desiredLod == -1)
    {
        if (last >= 0)
        {
            const XModelMesh *mesh = model->meshes[0];
            if (mesh->shared && (mesh->shared->flags & 1))
                RequestMesh(mesh - xmodelMeshPool);
        }
        return -1;
    }

    const XModelMesh *desired = model->meshes[desiredLod];
    if (!desired->shared || !(desired->shared->flags & 1))
        return desiredLod;

    unsigned int index = desired - xmodelMeshPool;
    RequestMesh(index);
    if (desired->shared && (desired->shared->flags & 0x16) == 2)
    {
        UseMesh(index);
        return desiredLod;
    }

    for (int i = desiredLod + 1; i <= last; ++i)
    {
        const XModelMesh *mesh = model->meshes[i];
        if (!mesh->shared || !(mesh->shared->flags & 1))
            return i;
        if ((mesh->shared->flags & 0x16) == 2)
        {
            UseMesh(mesh - xmodelMeshPool);
            return i;
        }
    }

    // Falling back to a lower numbered mesh raises the requested mesh's priority.
    unsigned int priority = 16;
    for (int i = desiredLod - 1; i >= 0; --i, priority *= 2)
    {
        const XModelMesh *mesh = model->meshes[i];
        bool streamed = mesh->shared && (mesh->shared->flags & 1);
        if (!streamed || (mesh->shared->flags & 0x16) == 2)
        {
            __atomic_fetch_add(&streamMeshRequests[streamMeshBufferIndex][index], priority, __ATOMIC_SEQ_CST);
            if (streamed)
                UseMesh(mesh - xmodelMeshPool);
            return i;
        }
    }
    return -1;
}

// 14241B6D0
int XModelGetNextDObjBoneIndex(const XModel *model, unsigned int name, short *index)
{
    short base = 0;
    for (int i = 0; i <= model->numSubmodels; ++i)
    {
        const XModel *part = i ? model->submodels[i - 1].model : model;
        if (*index < base)
        {
            for (int j = 0; j < part->numBones; ++j)
            {
                if (part->boneNames[j] == name)
                {
                    *index = base + j;
                    return 1;
                }
            }
        }
        base += part->numBones;
    }
    return 0;
}

// 14241B7C0
int XModelGetAllChildBones(const XModel *model, short parentBone, short *children, int maxChildren, int offset)
{
    int direct = 0;
    short base = 0;
    for (int i = 0; i <= model->numSubmodels; ++i)
    {
        const XModel *part = i ? model->submodels[i - 1].model : model;
        if (parentBone < base + part->numBones)
        {
            for (int j = part->numRootBones; j < part->numBones; ++j)
            {
                if (parentBone == base + j - part->parentList[j - part->numRootBones])
                {
                    children[offset + direct++] = base + j;
                    if (direct == maxChildren)
                        return direct;
                }
            }
        }
        base += part->numBones;
    }

    int count = direct;
    for (int i = 0; i < direct && count < maxChildren; ++i)
        count += XModelGetAllChildBones(model, children[offset + i], children, maxChildren - count, offset + count);
    return count;
}

// 14241B9B0
signed char XModelGetLodForDist(const GfxLodParms *parms, const XModel *model, float scaledRadius, float baseDist,
                               float scale, int flags)
{
    float dist = baseDist * parms->distanceScale + parms->distanceBias;
    float cullRadius = model->cullScales[parms->profile] * model->cullOutRadius;
    float area = model->areaScales[parms->profile] * model->areaScale * (scale * parms->areaScale);
    int lod = XModelCalcLodForDist(parms, dist, cullRadius, scaledRadius, area, model->numLods, model->averageTriArea);
    if (lod == -1 && dist != baseDist)
        lod = XModelCalcLodForDist(parms, baseDist, cullRadius, scaledRadius, area, model->numLods, model->averageTriArea);

    if ((flags & 1) && lod < 0)
        lod = 0;
    if ((flags & 2) && lod > model->highestRenderLod)
        lod = model->highestRenderLod;
    if ((flags & 4) && lod > model->highestShadowLod)
        lod = model->highestShadowLod;

    int limit = model->numLods - 1 - parms->lodLimit;
    if (limit < 0)
        limit = 0;
    if (lod > limit)
        lod = limit;
    return XModelSelectStreamableLod(model, lod < 0 ? -1 : lod);
}
