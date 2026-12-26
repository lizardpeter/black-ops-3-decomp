// xanim/xanim.cpp (reconstructed)
#include <string.h>
#include "script/scr_memtree.h"
#include "universal/q_shared.h"
#include "xanim/dobj.h"
#include "xanim/xanim.h"

// 1423FDBE0
int XAnimGetAnimIndex(const XAnim *anims, unsigned int name)
{
    const XAnimSearchEntry *list = anims->sortedSearchList;
    if (!list)
        return XAnimGetAnimIndex(anims, ScrStringValue(name));

    // Store checks for a hit only after advancing the search interval.
    int low = 0;
    int high = anims->size - 1;
    int mid = anims->size / 2;
    while (low < high)
    {
        if (list[mid].name <= name)
            low = mid + (low == mid);
        else
            high = mid;
        mid = low + (high - low) / 2;
        if (list[mid].name == name)
            return list[mid].animIndex;
    }
    return -1;
}

// 1423FDC80
int XAnimGetAnimIndex(const XAnim *anims, const char *name)
{
    for (int i = 0; i < anims->size; ++i)
    {
        const XAnimEntry &entry = anims->entries[i];
        if (!entry.numAnims && entry.type && !I_strncmp(entry.parts->name, name, 0x7FFFFFFF))
            return i;
    }
    return -1;
}

static void MapBone(XModelNameMap *modelMap, unsigned int name, unsigned short index)
{
    unsigned int slot = name & 0x7FF;
    while (modelMap[slot].name)
        slot = (slot + 1) & 0x7FF;
    modelMap[slot].name = name;
    modelMap[slot].index = index;
}

// 1423FDD50
void XAnimInitModelMap(const XModel *const *models, unsigned int numModels, XModelNameMap *modelMap)
{
    memset(modelMap, 0, sizeof(XModelNameMap) * 2048);
    unsigned short index = 0;
    for (unsigned int i = 0; i < numModels; ++i)
    {
        const XModel *model = models[i];
        for (int j = 0; j < model->numBones; ++j)
            MapBone(modelMap, model->boneNames[j], index++);
    }

    index = 0;
    for (unsigned int i = 0; i < numModels; ++i)
    {
        const XModel *model = models[i];
        for (int j = 0; j < model->numCosmeticBones; ++j)
            MapBone(modelMap, model->boneNames[model->numBones + j], 0x8000 | index++);
    }
}

// 142402260
bool XAnimHasTime(const XAnim *anims, int animIndex)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    return !entry.numAnims || (entry.flags & 3);
}

// 142404220
bool XAnimIsLooped(const XAnim *anims, int animIndex)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    return entry.numAnims ? entry.flags & 1 : entry.parts->bLoop;
}

// 142404250
bool XAnimIsClientNode(const XAnim *anims, int animIndex)
{
    const XAnimEntry *entry = &anims->entries[animIndex];
    if (!entry->numAnims)
        entry = &anims->entries[entry->parent];
    return (entry->flags & 0x20) != 0;
}

// 142404290
float XAnimGetNotetrackTimeFromPartsCharString(const XAnimParts *parts, const char *name)
{
    if (parts->notify)
    {
        for (int i = 0; i < parts->notifyCount; ++i)
            if (!I_stricmp(ScrStringValue(parts->notify[i].param1), name))
                return parts->notify[i].time;
    }
    return -1.0f;
}

// 142404410
bool XAnimDoesNoteTrackExistAtPosAfterTime(const XAnim *anims, int animIndex, unsigned int name, float startTime, float checkTime)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    if (!entry.numAnims && entry.parts && entry.parts->notify)
    {
        for (int i = 0; i < entry.parts->notifyCount; ++i)
        {
            const XAnimNotifyInfo &note = entry.parts->notify[i];
            if (note.param1 == name && startTime < note.time && note.time < checkTime)
                return true;
        }
    }
    return false;
}
