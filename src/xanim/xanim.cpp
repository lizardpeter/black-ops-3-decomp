// xanim/xanim.cpp (reconstructed)
#include <math.h>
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

// 1423FE780
float XAnimGetAverageRateFrequency(const XAnimTree *tree, unsigned int infoIndex)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.animToModel)
        return info.parts->frequency;

    float totalWeight = 0.0f;
    float totalDtime = 0.0f;
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
    {
        float weight = g_xAnimInfo[i].state.weight;
        if (weight != 0.0f)
        {
            float frequency = XAnimGetAverageRateFrequency(tree, i);
            if (frequency != 0.0f)
            {
                totalWeight += weight;
                totalDtime += frequency * weight * g_xAnimInfo[i].state.rate;
            }
        }
    }
    return totalWeight != 0.0f ? totalDtime / totalWeight : 0.0f;
}

// 1423FE860
unsigned short XAnimGetNextNotifyIndex(const XAnimParts *parts, float time)
{
    float nextTime = 2.0f;
    const XAnimNotifyInfo *next = nullptr;
    for (int i = 0; i < parts->notifyCount; ++i)
    {
        float t = parts->notify[i].time;
        if ((time < t || (time == 0.0f && t == 0.0f)) && t < nextTime)
        {
            nextTime = t;
            next = parts->notify + i;
        }
    }
    // The original also subtracts the notify base from a null result when no event qualifies.
    return ((unsigned long long)next - (unsigned long long)parts->notify) >> 4;
}

// 1423FF120
void XAnimResetTime(unsigned int infoIndex)
{
    XAnimInfo &info = g_xAnimInfo[infoIndex];
    info.state.currentAnimTime = info.state.oldTime = 0.0f;
    info.state.cycleCount = info.state.oldCycleCount = 0;
    info.notifyIndex = -1;
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
        XAnimResetTime(i);
}

// 142400070
unsigned int XAnimGetSubtreeInfoIndex(int animIndex, unsigned int infoIndex)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.animIndex == animIndex)
        return infoIndex;

    // Consecutive siblings for the same animation compete for one search position.
    int previous = 0;
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
    {
        if (g_xAnimInfo[i].animIndex != previous)
        {
            previous = g_xAnimInfo[i].animIndex;
            unsigned int found = XAnimGetSubtreeInfoIndex(animIndex, i);
            if (found)
                return found;
        }
    }
    return 0;
}

// 142400190
unsigned int XAnimGetInfoIndex(const XAnimTree *tree, int animIndex)
{
    return tree->children ? XAnimGetSubtreeInfoIndex(animIndex, tree->children) : 0;
}

// 1424002D0
float XAnimGetTime(const XAnimTree *tree, int animIndex)
{
    unsigned int index = XAnimGetInfoIndex(tree, animIndex);
    return index ? g_xAnimInfo[index].state.currentAnimTime : 0.0f;
}

// 142400300
float XAnimGetWeight(const XAnimTree *tree, int animIndex)
{
    unsigned int index = XAnimGetInfoIndex(tree, animIndex);
    return index ? g_xAnimInfo[index].state.weight : 0.0f;
}

// 142400330
int XAnimGetCurrentDeathAnim(const XAnimTree *tree, unsigned int infoIndex)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.animIndex)
    {
        if (info.animToModel && !XAnimIsClientNode(tree->anims, info.animIndex) && info.state.goalWeight >= 1.0f)
            return info.animIndex;
        for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
        {
            int index = XAnimGetCurrentDeathAnim(tree, i);
            if (index < tree->anims->size && index != -1)
                return index;
        }
    }
    return -1;
}

// 142401440
void XAnimClearEmptyBlendNodes_Internal(XAnimTree *tree, unsigned int infoIndex)
{
    XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.next)
        XAnimClearEmptyBlendNodes_Internal(tree, info.next);
    if (tree->anims->entries[info.animIndex].numAnims)
    {
        if (info.children)
            XAnimClearEmptyBlendNodes_Internal(tree, info.children);
        unsigned int current = XAnimGetInfoIndex(tree, info.animIndex);
        if (!current || !g_xAnimInfo[current].children)
            XAnimClearGoalWeightInternal(tree, infoIndex, 0.0f, 1);
    }
}

// 1424014E0
void XAnimClearGoalWeightInternal(XAnimTree *tree, unsigned int infoIndex, float blendTime, int forceBlendTime)
{
    XAnimInfo &info = g_xAnimInfo[infoIndex];
    XAnimState &state = info.state;
    if (state.goalWeight != 0.0f || forceBlendTime || blendTime - state.goalTime < 0.0f)
        state.goalTime = blendTime;
    state.goalWeight = 0.0f;
    if (blendTime == 0.0f)
    {
        state.currentAnimTime = state.oldTime = 0.0f;
        state.cycleCount = state.oldCycleCount = 0;
        state.weight = 0.0f;
        state.instantWeightChange = true;
    }
    XAnimClearServerNotify(&info);
}

static unsigned short BlendFlags(const XAnimInfo &info)
{
    return info.animToModel ? g_xAnimInfo[info.parent].flags : info.flags;
}

// 142401540
void XAnimClearTreeGoalWeightsInternal(XAnimTree *tree, unsigned int infoIndex, float blendTime, int forceBlendTime)
{
    XAnimClearGoalWeightInternal(tree, infoIndex, blendTime, forceBlendTime);
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    unsigned short flags = BlendFlags(info);
    int previous = 0;
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
    {
        const XAnimInfo &child = g_xAnimInfo[i];
        if ((BlendFlags(child) & 0x40) == (flags & 0x40))
            XAnimClearTreeGoalWeightsInternal(tree, i, blendTime, forceBlendTime && previous != child.animIndex);
        previous = child.animIndex;
    }
}

// 142401680
void XAnimClearTreeGoalWeightsStrict(XAnimTree *tree, int animIndex, float blendTime)
{
    if (!tree)
        return;
    const XAnimEntry &entry = tree->anims->entries[animIndex];
    for (int j = 0; j < entry.numAnims; ++j)
    {
        unsigned int i = XAnimGetInfoIndex(tree, entry.blend.children + j);
        if (i)
            XAnimClearTreeGoalWeightsInternal(tree, i, blendTime, 1);
    }
}

// 142401720
void XAnimClearGoalWeightKnobInternal(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, bool ignoreAdditive)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    unsigned int first = info.parent ? g_xAnimInfo[info.parent].children : tree->children;
    float maxDelta = 0.0f;
    for (unsigned int i = first; i; i = g_xAnimInfo[i].next)
    {
        float weight = g_xAnimInfo[i].state.weight;
        if (i == infoIndex)
            weight = fabsf(goalWeight - weight);
        if (maxDelta - weight < 0.0f)
            maxDelta = weight;
    }

    float blendTime = maxDelta * goalTime;
    unsigned short flags = BlendFlags(info);
    for (unsigned int i = first; i; i = g_xAnimInfo[i].next)
    {
        if (i == infoIndex)
            continue;
        unsigned short other = BlendFlags(g_xAnimInfo[i]);
        if ((other & 0x40) == (flags & 0x40) && (!(other & 0x10) || !ignoreAdditive))
            XAnimClearGoalWeightInternal(tree, i, blendTime, 0);
    }
}

// 142401E20
unsigned int XAnimGetDescendantWithGreatestWeight(const XAnimTree *tree, unsigned int infoIndex)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.animToModel)
        return info.animIndex;

    unsigned int result = 0;
    float bestWeight = 0.0f;
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
    {
        float weight = g_xAnimInfo[i].state.goalWeight;
        if (weight > bestWeight)
        {
            unsigned int test = XAnimGetDescendantWithGreatestWeight(tree, i);
            if (test)
            {
                bestWeight = weight;
                result = test;
            }
        }
    }
    return result;
}

// 142402260
bool XAnimHasTime(const XAnim *anims, int animIndex)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    return !entry.numAnims || (entry.flags & 3);
}

// 142402280
void XAnimSetSyncParentTime(unsigned int infoIndex, float time)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (!info.animToModel || !info.parts->bLoopSync)
        return;

    for (unsigned int i = info.parent; i && g_xAnimInfo[i].animIndex; i = g_xAnimInfo[i].parent)
    {
        XAnimInfo &parent = g_xAnimInfo[i];
        if (parent.flags & 4)
        {
            parent.state.currentAnimTime = parent.state.oldTime = time;
            parent.state.cycleCount = parent.state.oldCycleCount = 0;
            return;
        }
    }
}

// 1424022E0
void XAnimSetTime(XAnimTree *tree, int animIndex, float time)
{
    unsigned int index = XAnimGetInfoIndex(tree, animIndex);
    if (index)
    {
        XAnimInfo &info = g_xAnimInfo[index];
        info.state.cycleCount = info.state.oldCycleCount = 0;
        info.notifyIndex = -1;
        info.state.currentAnimTime = info.state.oldTime = time;
        XAnimSetSyncParentTime(index, time);
    }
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
