// xanim/xmodel_utils.cpp (reconstructed)
#include "xanim/xmodel.h"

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
