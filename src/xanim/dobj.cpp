// xanim/dobj.cpp (reconstructed)
#include "universal/q_shared.h"
#include "xanim/dobj.h"
#include "script/scr_memtree.h"

bool IKImport_IsIKEntity(const unsigned char *obj);
void IKImport_SetIKPartBits(const DObj *obj, unsigned int *partBits);

struct DObjDuplicateParts
{
    unsigned int partBits[12];
    struct Pair
    {
        short child;
        short parent;
    } pairs[1];
};

// 1423F56D0
void DObjAddHierarchyBits(DObj *obj, short boneIndex, unsigned int *partBits)
{
    const DObjDuplicateParts *duplicates = (const DObjDuplicateParts *)ScrStringValue(obj->duplicatePartsRef);
    const XModel **models = obj->models;
    int startIndex[32];
    int modelIndex = 0;
    int total = 0;
    for (; modelIndex < obj->numModels; ++modelIndex)
    {
        startIndex[modelIndex] = total;
        total += models[modelIndex]->numBones;
        if (boneIndex < total)
            break;
    }
    if (modelIndex == obj->numModels)
        return;

    partBits[0] |= 0x80000000u;
    if (IKImport_IsIKEntity((const unsigned char *)obj))
        IKImport_SetIKPartBits(obj, partBits);

    const short *modelParents = (const short *)(models + obj->numModels);
    for (;;)
    {
        unsigned int mask = 0x80000000u >> (boneIndex & 31);
        partBits[boneIndex >> 5] |= mask;
        if (duplicates->partBits[boneIndex >> 5] & mask)
        {
            const DObjDuplicateParts::Pair *pair = duplicates->pairs;
            while (pair->child != boneIndex)
                ++pair;
            boneIndex = pair->parent;
        }
        else
        {
            const XModel *model = models[modelIndex];
            int local = boneIndex - startIndex[modelIndex] - model->numRootBones;
            if (local >= 0)
            {
                boneIndex -= model->parentList[local];
                continue;
            }
            boneIndex = modelParents[modelIndex];
            if (boneIndex == -1)
                return;
        }
        do
            --modelIndex;
        while (boneIndex < startIndex[modelIndex]);
    }
}

// 1423F66D0
void DObjGetBounds(const DObj *obj, float *mins, float *maxs)
{
    mins[0] = mins[1] = mins[2] = -obj->radius;
    maxs[0] = maxs[1] = maxs[2] = obj->radius;
}

// 1423F6710
unsigned int DObjGetBoneNameId(const DObj *obj, short boneIndex)
{
    int base = 0;
    for (int i = 0; i < obj->numModels; ++i)
    {
        const XModel *model = obj->models[i];
        if (boneIndex - base < model->numBones)
            return model->boneNames[boneIndex - base];
        base += model->numBones;
    }
    return 0;
}

static unsigned int ModelContents(const XModel *model)
{
    unsigned int contents = model->contents;
    for (int i = 0; i < model->numCollmaps; ++i)
    {
        const PhysGeomList *geom = model->collmaps[i].geomList;
        if (geom)
            contents |= geom->contents;
    }
    return contents;
}

// 1423F76E0
int DObjHasContents(const DObj *obj, unsigned int contentmask)
{
    for (int i = 0; i < obj->numModels; ++i)
        if (ModelContents(obj->models[i]) & contentmask)
            return 1;
    return 0;
}

// 1423F7760
unsigned int DObjGetContents(const DObj *obj)
{
    unsigned int contents = 0;
    for (int i = 0; i < obj->numModels; ++i)
        contents |= ModelContents(obj->models[i]);
    return contents;
}

// 1423F77C0
PhysGeomList *DObjGetCollmap(const DObj *obj)
{
    if (obj->numModels && obj->models[0]->numCollmaps)
        return obj->models[0]->collmaps[0].geomList;
    return nullptr;
}

// 1423F77F0
int DObjGetModelBoneIndex(const DObj *obj, const char *modelName, unsigned int name, short *index)
{
    short local = *index;
    if (local == -1)
        return 0;
    if (local < obj->numBones)
    {
        for (int i = 0; i < obj->numModels; ++i)
        {
            const XModel *model = obj->models[i];
            if (local < model->numBones)
            {
                if (model->boneNames[local] == name && !I_stricmp(modelName, model->name))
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
        if (!I_stricmp(modelName, model->name))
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

// 1423F79B0
void DObjGetBasePoseMatrix(DObj *obj, short boneIndex, DObjAnimMat *outMat)
{
    const XModel *first = obj->models[0];
    if (boneIndex < first->numBones)
    {
        *outMat = first->baseMat[boneIndex];
        return;
    }

    unsigned int parentBits[12] = {};
    DObjAnimMat skel[384];
    DObjAddHierarchyBits(obj, boneIndex, parentBits);
    DObjCalcBaseSkel(obj, skel, parentBits);
    *outMat = skel[boneIndex];
}

// 1423F7A70
int DObjGetBoneBounds(const DObj *obj, int modelIndex, short boneIndex, float *mins, float *maxs)
{
    const XModel *model = obj->models[modelIndex];
    for (int i = 0; i < model->numCollSurfs; ++i)
    {
        const XModelCollSurf &surf = model->collSurfs[i];
        if (surf.boneIndex == boneIndex)
        {
            for (int j = 0; j < 3; ++j)
                mins[j] = surf.mins[j];
            for (int j = 0; j < 3; ++j)
                maxs[j] = surf.maxs[j];
            return 1;
        }
    }
    return -1;
}
