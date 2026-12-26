// xanim/xanim.cpp (reconstructed)
#include <math.h>
#include <string.h>
#include "qcommon/qcommon.h"
#include "script/scr_memtree.h"
#include "universal/q_shared.h"
#include "xanim/dobj.h"
#include "xanim/xanim.h"
#include "xanim/xanim_calc.h"

struct fileData_t
{
    void *data;
    fileData_t *next;
    unsigned char type;
};

extern char *s_hunkData;
extern int s_hunkTotal;
extern fileData_t *com_hunkData;
extern char *gScrMemTreeGlob;

void *DB_FindXAssetHeader(int type, const char *name, bool errorIfMissing, int waitTime);
bool DB_IsXAssetDefault(int type, const char *name);
const char *va(const char *format, ...);
unsigned int SL_GetLowercaseString(const char *name, unsigned int user, int len, int type);
unsigned int SL_GetStringOfSize(const char *str, unsigned int user, unsigned int len, int type);
struct RefString;
void SL_FreeString(unsigned int id, RefString *refStr, unsigned int len);
unsigned int MT_AllocIndex(int size);
void MT_FreeIndex(unsigned int index, int size);

static unsigned int AnimName(const char *name)
{
    int len = 0;
    while (name[len])
        ++len;
    return SL_GetLowercaseString(name, 0, len + 1, 13);
}

// 1423FD7B0
void XAnimInit()
{
    for (unsigned int i = 0; i < 6000; ++i)
    {
        g_xAnimInfo[i].prev = (i + 5999) % 6000;
        g_xAnimInfo[i].next = (i + 1) % 6000;
    }
    memset(&g_xAnimInfo[0].state, 0, sizeof(XAnimState));
}

// 1423FD840
void XAnimCreate(XAnim *anims, int animIndex, const char *name)
{
    XAnimParts *parts = (XAnimParts *)DB_FindXAssetHeader(3, name, true, -1);
    XAnimEntry &entry = anims->entries[animIndex];
    entry.type = 1;
    entry.numAnims = 0;
    entry.parts = parts;
    if (anims->debugAnimNames)
        anims->debugAnimNames[animIndex] = AnimName(name);
}

// 1423FD8D0
void XAnimBlend(XAnim *anims, int animIndex, const char *name, unsigned int children, unsigned int num, unsigned int flags)
{
    XAnimEntry &entry = anims->entries[animIndex];
    entry.numAnims = num;
    entry.blend.flags = flags;
    entry.blend.children = children;
    for (unsigned int i = 0; i < num; ++i)
        anims->entries[entry.blend.children + i].parent = animIndex;

    if (entry.numAnims && (entry.blend.flags & 0x10))
    {
        for (unsigned int i = entry.parent; i; i = anims->entries[i].parent)
            if (anims->entries[i].numAnims && (anims->entries[i].flags & 0x10))
                Com_Error_("", 0, ERR_SERVERDISCONNECT, "\x15" "Do not nest additives");
    }
    if (anims->debugAnimNames)
        anims->debugAnimNames[animIndex] = AnimName(name);
}

// 1423FD9E0
XAnim *XAnimCreateAnimsWithValues(const char *name, int size, int paramCount, bool makeSearchable, XAnimAlloc alloc)
{
    int bytes = 0x28 + size * 0x18 + paramCount * 0x14;
    if (makeSearchable)
        bytes += size * 12;
    XAnim *anims = (XAnim *)alloc(bytes);
    memset(anims, 0, bytes);
    anims->size = size;
    anims->paramSize = paramCount;
    XAnimParam *params = (XAnimParam *)(anims->entries + size);
    if (paramCount)
        anims->params = params;
    if (makeSearchable)
    {
        anims->name = AnimName(name);
        anims->debugAnimNames = (unsigned int *)(params + paramCount);
        anims->sortedSearchList = (XAnimSearchEntry *)(anims->debugAnimNames + size);
    }

    if ((char *)anims >= s_hunkData && (char *)anims < s_hunkData + s_hunkTotal)
    {
        fileData_t *file = (fileData_t *)alloc(0x11);
        file->data = anims;
        file->type = 1;
        file->next = com_hunkData;
        com_hunkData = file;
    }
    return anims;
}

// 1423FDB30
XAnimTree *XAnimCreateTree(XAnim *anims, int server)
{
    char *pool = gScrMemTreeGlob;
    XAnimTree *tree = (XAnimTree *)(pool + (unsigned long long)MT_AllocIndex(16) * 28);
    tree->children = 0;
    tree->server = server;
    tree->anims = anims;
    return tree;
}

// 1423FDB80
void XAnimFreeTree(XAnimTree *tree, int dobjHandle)
{
    if (tree->children)
        XAnimFreeInfo(tree, tree->children, dobjHandle < 0 ? dobjHandle : dobjHandle + 1);
    MT_FreeIndex(((char *)tree - gScrMemTreeGlob) / 28, 16);
}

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

struct XAnimToXModel
{
    unsigned int partBits[12];
    unsigned short boneCount;
    unsigned short indices[1152];
};

// 1423FDE90
unsigned int XAnimGetAnimMap(const XAnimParts *parts, const XModelNameMap *modelMap)
{
    XAnimToXModel map;
    memset(map.partBits, 0, sizeof(map.partBits));
    map.boneCount = parts->totalBoneCount;
    for (int i = 0; i < map.boneCount; ++i)
    {
        unsigned int name = parts->names[i];
        unsigned int slot = name & 0x7FF;
        while (modelMap[slot].name && modelMap[slot].name != name)
            slot = (slot + 1) & 0x7FF;

        if (!modelMap[slot].name)
            map.indices[i] = 0x17F;
        else
        {
            unsigned short index = modelMap[slot].index;
            map.indices[i] = index;
            if (!(index & 0x8000))
                map.partBits[index >> 5] |= 0x80000000u >> (index & 31);
        }
    }

    // Store includes two bytes beyond the last initialized index in the interned string.
    return SL_GetStringOfSize((const char *)&map, 0, 0x34 + 2 * map.boneCount, 0x13);
}

// 1423FDFB0
void XAnimCalcRelDeltaParts(const XAnimParts *parts, float scale, float time1, float time2, XAnimRotPos *result, int quatIndex)
{
    if (!parts->bDelta)
        return;

    float rot[2][2], start[4], end[4];
    XAnim_CalcDeltaForTime(parts, time1, rot[0], start);
    XAnim_CalcDeltaForTime(parts, time2, rot[1], end);
    if (parts->bLoop && time2 < time1)
    {
        const XAnimPartTrans *track = parts->deltaPart->trans;
        if (track && track->size)
        {
            int last = 3 * track->size;
            for (int i = 0; i < 3; ++i)
            {
                int distance;
                if (track->smallTrans)
                {
                    const unsigned char *frame = (const unsigned char *)track->frames;
                    distance = frame[last + i] - frame[i];
                }
                else
                {
                    const unsigned short *frame = (const unsigned short *)track->frames;
                    distance = frame[last + i] - frame[i];
                }
                end[i] += distance * track->step[i];
            }
        }
    }

    result->rot[2] += (rot[1][0] * rot[0][1] - rot[1][1] * rot[0][0]) * scale;
    result->rot[3] += (rot[0][0] * rot[1][0] + rot[1][1] * rot[0][1]) * scale;

    float dx = (end[0] - start[0]) * scale;
    float dy = (end[1] - start[1]) * scale;
    const float z = rot[quatIndex][0], w = rot[quatIndex][1];
    float lengthSq = w * w + z * z;
    if (lengthSq != 0.0f)
    {
        float factor = 2.0f / lengthSq;
        float zz = z * z * factor;
        float wz = w * z * factor;
        float x = (1.0f - zz) * dx + wz * dy;
        dy -= dx * wz + zz * dy;
        dx = x;
    }
    result->weight += scale;
    result->trans[0] += dx;
    result->trans[1] += dy;
    result->trans[2] += (end[2] - start[2]) * scale;
}

// 1423FE200
void XAnimCalcAbsDeltaParts(const XAnimParts *parts, float scale, float time, XAnimRotPos *result)
{
    float rot[4], pos[4];
    if (parts->bDelta)
        XAnim_CalcDeltaForTime(parts, time, rot + 2, pos);
    else if (parts->bDelta3D)
    {
        XAnim_CalcDelta3DForTime(parts, time, rot, pos);
        result->rot[0] += rot[0] * scale;
        result->rot[1] += rot[1] * scale;
    }
    else
        return;

    result->rot[2] += rot[2] * scale;
    result->rot[3] += rot[3] * scale;
    result->weight += scale;
    for (int i = 0; i < 3; ++i)
        result->trans[i] += pos[i] * scale;
}

// 1423FE6B0
void XAnimCheckFreeInfo(XAnimTree *tree, unsigned int infoIndex, int hasWeight, int dobjNum)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (info.state.weight == 0.0f)
        hasWeight = 0;
    for (unsigned int i = info.children; i;)
    {
        unsigned int next = g_xAnimInfo[i].next;
        XAnimCheckFreeInfo(tree, i, hasWeight, dobjNum);
        i = next;
    }
    if (!info.children && !hasWeight && info.state.goalWeight == 0.0f)
        XAnimFreeInfo(tree, infoIndex, dobjNum);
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

static void AddAnimReference(unsigned int id)
{
    if (id)
    {
        unsigned int *refs = (unsigned int *)(gScrMemTreePub.mt_buffer + id * 0x1Cu);
        __atomic_fetch_add(refs, 1u, __ATOMIC_SEQ_CST);
    }
}

static unsigned int CloneInfo(XAnimTree *tree, const XAnimInfo &from, unsigned int parentIndex, int after, bool client)
{
    AddAnimReference(from.animToModel);
    unsigned int index = XAnimAllocInfoWithParent(tree, from.animToModel, from.animIndex, parentIndex, after, nullptr);
    XAnimInfo &to = g_xAnimInfo[index];
    to.state = from.state;
    to.notifyChild = client ? 0 : from.notifyChild;
    to.notifyIndex = client ? -1 : from.notifyIndex;
    to.notifyName = client ? 0 : from.notifyName;
    to.notifyType = from.notifyType;
    AddAnimReference(to.notifyName);
    return index;
}

// 1423FF180
unsigned int XAnimCloneInitTime(XAnimTree *tree, unsigned int infoIndex, unsigned int parentIndex)
{
    const XAnimInfo &from = g_xAnimInfo[infoIndex];
    unsigned int index = CloneInfo(tree, from, parentIndex, 0, false);
    XAnimInfo &to = g_xAnimInfo[index];
    to.state.currentAnimTime = to.state.oldTime = 0.0f;
    to.notifyIndex = -1;
    to.state.cycleCount = to.state.oldCycleCount = 0;
    to.state.weight = 0.0f;
    to.state.instantWeightChange = true;
    for (unsigned int i = from.children; i; i = g_xAnimInfo[i].next)
        XAnimCloneInitTime(tree, i, index);
    return index;
}

// 1423FF290
unsigned int XAnimRestartNode(XAnimTree *tree, unsigned int infoIndex, float goalTime)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    const XAnimState &state = info.state;
    if ((state.currentAnimTime != 0.0f || state.cycleCount) && state.cycleCount == state.oldCycleCount)
    {
        if (goalTime != 0.0f && state.weight != 0.0f)
        {
            unsigned int result = XAnimCloneInitTime(tree, infoIndex, info.parent);
            XAnimClearTreeGoalWeightsInternal(tree, infoIndex, goalTime, 1);
            return result;
        }
        XAnimResetTime(infoIndex);
    }
    return infoIndex;
}

static float DeltaWeight(unsigned int index, bool useGoalWeight)
{
    const XAnimState &state = g_xAnimInfo[index].state;
    return useGoalWeight ? state.goalWeight : state.weight;
}

static float RotationLengthSq(const float *q)
{
    return q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
}

// 1423FFA60
void XAnimResetAnimMap_r(XModelNameMap *modelMap, unsigned int infoIndex)
{
    XAnimInfo &info = g_xAnimInfo[infoIndex];
    unsigned int oldMap = info.animToModel;
    if (oldMap)
    {
        unsigned int offset = oldMap * 0x1Cu;
        const char *oldRecord = gScrMemTreePub.mt_buffer + offset;
        info.animToModel = XAnimGetAnimMap(info.parts, modelMap);
        unsigned int *refs = (unsigned int *)(gScrMemTreePub.mt_buffer + offset);
        unsigned short count = *(const unsigned short *)(oldRecord + 0x34);
        if ((unsigned short)__atomic_sub_fetch(refs, 1u, __ATOMIC_SEQ_CST) == 0)
            SL_FreeString(oldMap, (RefString *)refs, 0x34 + count * 2);
        return;
    }

    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
        XAnimResetAnimMap_r(modelMap, i);
}

// 1423FFB20
void XAnimResetAnimMap(DObj *obj, unsigned int infoIndex)
{
    XModelNameMap modelMap[2048];
    XAnimInitModelMap(obj->models, obj->numModels, modelMap);
    XAnimResetAnimMap_r(modelMap, infoIndex);
}

// 1423FFB80
void XAnimCalcDeltaTree(const DObj *obj, unsigned int infoIndex, float weightScale, XAnimDeltaInfo deltaInfo, XAnimRotPos *result)
{
    const XAnimInfo &info = g_xAnimInfo[infoIndex];
    if (deltaInfo.clear)
        memset(result, 0, sizeof(*result));

    if (info.animToModel)
    {
        if (deltaInfo.absolute)
            XAnimCalcAbsDeltaParts(info.parts, weightScale, info.state.currentAnimTime, result);
        else
            XAnimCalcRelDeltaParts(info.parts, weightScale, info.state.oldTime, info.state.currentAnimTime, result, 1);
        return;
    }

    unsigned int first = info.children;
    while (first && DeltaWeight(first, deltaInfo.useGoalWeight) == 0.0f)
        first = g_xAnimInfo[first].next;
    if (!first)
        return;
    unsigned int second = g_xAnimInfo[first].next;
    while (second && DeltaWeight(second, deltaInfo.useGoalWeight) == 0.0f)
        second = g_xAnimInfo[second].next;
    if (!second)
    {
        XAnimCalcDeltaTree(obj, first, weightScale, deltaInfo, result);
        return;
    }

    XAnimRotPos local;
    XAnimRotPos *blend = deltaInfo.clear ? result : &local;
    XAnimDeltaInfo childInfo = { true, true, deltaInfo.absolute, deltaInfo.useGoalWeight };
    XAnimCalcDeltaTree(obj, first, DeltaWeight(first, deltaInfo.useGoalWeight), childInfo, blend);
    childInfo.clear = false;
    for (unsigned int i = second; i; i = g_xAnimInfo[i].next)
    {
        float weight = DeltaWeight(i, deltaInfo.useGoalWeight);
        if (weight != 0.0f)
            XAnimCalcDeltaTree(obj, i, weight, childInfo, blend);
    }

    if (!deltaInfo.normalize)
    {
        if (result->weight != 0.0f)
        {
            float inv = 1.0f / result->weight;
            for (int i = 0; i < 3; ++i)
                result->trans[i] *= inv;
        }
        return;
    }

    float len = RotationLengthSq(blend->rot);
    if (len != 0.0f)
    {
        int estimate = 0x5F3759DF - (__builtin_bit_cast(int, len) >> 1);
        float inv = __builtin_bit_cast(float, estimate);
        float factor = (1.5f - len * 0.5f * inv * inv) * inv * weightScale;
        for (int i = 0; i < 4; ++i)
        {
            if (deltaInfo.clear)
                result->rot[i] *= factor;
            else
                result->rot[i] += blend->rot[i] * factor;
        }
    }
    if (blend->weight != 0.0f)
    {
        float factor = weightScale / blend->weight;
        for (int i = 0; i < 3; ++i)
        {
            if (deltaInfo.clear)
                result->trans[i] *= factor;
            else
                result->trans[i] += blend->trans[i] * factor;
        }
        result->weight = deltaInfo.clear ? weightScale : weightScale + result->weight;
    }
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

// 142400400
const char *XAnimGetAnimDebugName(const XAnim *anims, int animIndex)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    if (anims->debugAnimNames)
    {
        const char *name = ScrStringValue(anims->debugAnimNames[animIndex]);
        if (!entry.numAnims && DB_IsXAssetDefault(3, entry.parts->name))
            return va("^3%s (missing)", name);
        return name;
    }
    return entry.numAnims ? va("%i", animIndex) : entry.parts->name;
}

// 142400B80
void XAnimCalcDelta(const DObj *obj, int animIndex, float *rot, float *trans, bool useGoalWeight)
{
    unsigned int index = XAnimGetInfoIndex(obj->tree, animIndex);
    XAnimRotPos result = {};
    if (index)
        XAnimCalcDeltaTree(obj, index, 1.0f, { true, false, false, useGoalWeight }, &result);
    if (result.rot[2] != 0.0f && result.rot[3] != 0.0f)
    {
        rot[0] = result.rot[2];
        rot[1] = result.rot[3];
    }
    else
    {
        rot[0] = 0.0f;
        rot[1] = 1.0f;
    }
    for (int i = 0; i < 3; ++i)
        trans[i] = result.trans[i];
}

static void CopyAbsDelta(const XAnimRotPos &result, float *rot, float *trans)
{
    if (RotationLengthSq(result.rot) == 0.0f)
    {
        rot[0] = rot[1] = rot[2] = 0.0f;
        rot[3] = 1.0f;
    }
    else
    {
        for (int i = 0; i < 4; ++i)
            rot[i] = result.rot[i];
    }
    for (int i = 0; i < 3; ++i)
        trans[i] = result.trans[i];
}

// 142400C70
void XAnimCalcAbsDelta(const DObj *obj, int animIndex, float *rot, float *trans)
{
    unsigned int index = XAnimGetInfoIndex(obj->tree, animIndex);
    XAnimRotPos result = {};
    if (index)
        XAnimCalcDeltaTree(obj, index, 1.0f, { true, false, true, true }, &result);
    CopyAbsDelta(result, rot, trans);
}

// 142400D80
void XAnimGetRelDelta(const XAnim *anims, int animIndex, float *rot, float *trans, float time1, float time2)
{
    const XAnimEntry &entry = anims->entries[animIndex];
    XAnimRotPos result = {};
    if (!entry.numAnims)
        XAnimCalcRelDeltaParts(entry.parts, 1.0f, time1, time2, &result, 0);
    if (result.rot[2] == 0.0f && result.rot[3] == 0.0f)
        result.rot[3] = 1.0f;
    rot[0] = result.rot[2];
    rot[1] = result.rot[3];
    for (int i = 0; i < 3; ++i)
        trans[i] = result.trans[i];
}

// 142400E80
void XAnimGetAbsDelta(const XAnimParts *parts, float *rot, float *trans, float time)
{
    XAnimRotPos result = {};
    XAnimCalcAbsDeltaParts(parts, 1.0f, time, &result);
    CopyAbsDelta(result, rot, trans);
}

// 142401230
unsigned int XAnimEnsureGoalWeightParent(DObj *obj, int animIndex)
{
    XAnimTree *tree = obj->tree;
    unsigned int parent = 0;
    if (animIndex)
    {
        parent = XAnimEnsureGoalWeightParent(obj, tree->anims->entries[animIndex].parent);
        for (unsigned int i = g_xAnimInfo[parent].children; i; i = g_xAnimInfo[i].next)
            if (g_xAnimInfo[i].animIndex == animIndex)
                return i;
    }
    else if (tree->children)
        return tree->children;

    unsigned int index = XAnimAllocInfoWithParent(tree, 0, animIndex, parent, 0, obj);
    XAnimInfo &info = g_xAnimInfo[index];
    memset(&info.state, 0, sizeof(info.state));
    info.notifyName = info.notifyChild = info.notifyType = 0;
    info.notifyIndex = -1;
    if (!animIndex)
        info.state.goalWeight = info.state.weight = info.state.rate = 1.0f;
    return index;
}

// 142401370
unsigned int XAnimAllocInfoIndex(DObj *obj, int animIndex, int after)
{
    XAnimTree *tree = obj->tree;
    unsigned int parent = 0;
    unsigned int animToModel = 0;
    if (animIndex)
    {
        const XAnimEntry &entry = tree->anims->entries[animIndex];
        parent = XAnimEnsureGoalWeightParent(obj, entry.parent);
        if (!entry.numAnims)
        {
            XModelNameMap modelMap[2048];
            XAnimInitModelMap(obj->models, obj->numModels, modelMap);
            animToModel = XAnimGetAnimMap(entry.parts, modelMap);
        }
    }
    return XAnimAllocInfoWithParent(tree, animToModel, animIndex, parent, after, obj);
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

// 1424018B0
int XAnimSetCompleteGoalWeightNode(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, float rate,
                                   unsigned int notifyName, unsigned int notifyType)
{
    int status = XAnimSetGoalWeightNode(tree, infoIndex, goalWeight, goalTime, rate, notifyName, notifyType);
    for (unsigned int i = g_xAnimInfo[infoIndex].parent; i; i = g_xAnimInfo[i].parent)
    {
        float weight = g_xAnimInfo[i].state.goalWeight;
        if (weight == 1.0f || weight == 0.0f)
            XAnimSetGoalWeightNode(tree, i, 1.0f, goalTime, 1.0f, 0, 0);
    }
    return status;
}

static unsigned int PrepareGoalWeight(DObj *obj, int animIndex, float &goalWeight, float goalTime, int restart, bool skipZero)
{
    if (goalWeight < 0.001f)
        goalWeight = 0.0f;

    XAnimTree *tree = obj->tree;
    unsigned int index = XAnimGetInfoIndex(tree, animIndex);
    if (index)
        return restart ? XAnimRestart(tree, index, goalTime) : index;
    if (skipZero && goalWeight == 0.0f)
        return 0;

    index = XAnimAllocInfoIndex(obj, animIndex, 0);
    XAnimInfo &info = g_xAnimInfo[index];
    memset(&info.state, 0, sizeof(info.state));
    info.notifyName = info.notifyChild = info.notifyType = 0;
    info.notifyIndex = -1;
    return index;
}

// 1424019B0
int XAnimSetCompleteGoalWeightKnob(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                                   unsigned int notifyName, unsigned int notifyType, int restart)
{
    XAnimTree *tree = obj->tree;
    unsigned int index = PrepareGoalWeight(obj, animIndex, goalWeight, goalTime, restart, false);
    XAnimClearGoalWeightKnobInternal(tree, index, goalWeight, goalTime, false);
    return XAnimSetCompleteGoalWeightNode(tree, index, goalWeight, goalTime, rate, notifyName, notifyType);
}

static int SetKnobAncestors(XAnimTree *tree, int animIndex, int rootIndex, float goalTime, float rate,
                            int restart, bool complete, int status)
{
    unsigned int index = XAnimGetInfoIndex(tree, animIndex);
    for (unsigned int i = g_xAnimInfo[index].parent; i; i = g_xAnimInfo[i].parent)
    {
        if (g_xAnimInfo[i].animIndex == rootIndex)
            return status;
        if (restart)
            i = XAnimRestart(tree, i, goalTime);
        XAnimClearGoalWeightKnobInternal(tree, i, 1.0f, goalTime, false);
        if (complete)
            XAnimSetCompleteGoalWeightNode(tree, i, 1.0f, goalTime, rate, 0, 0);
        else
            XAnimSetGoalWeightNode(tree, i, 1.0f, goalTime, 1.0f, 0, 0);
    }
    return 1;
}

// 142401AA0
int XAnimSetGoalWeightKnobAll(DObj *obj, int animIndex, int rootIndex, float goalWeight, float goalTime, float rate,
                              unsigned int notifyName, unsigned int notifyType, int restart)
{
    int status = XAnimSetGoalWeightKnob(obj, animIndex, goalWeight, goalTime, rate, notifyName, notifyType, restart);
    return SetKnobAncestors(obj->tree, animIndex, rootIndex, goalTime, rate, restart, false, status);
}

// 142401BE0
int XAnimSetCompleteGoalWeightKnobAll(DObj *obj, int animIndex, int rootIndex, float goalWeight, float goalTime, float rate,
                                      unsigned int notifyName, unsigned int notifyType, int restart)
{
    int status = XAnimSetGoalWeightKnob(obj, animIndex, goalWeight, goalTime, rate, notifyName, notifyType, restart);
    return SetKnobAncestors(obj->tree, animIndex, rootIndex, goalTime, rate, restart, true, status);
}

// 142401D30
int XAnimSetGoalWeightKnob(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                           unsigned int notifyName, unsigned int notifyType, int restart)
{
    XAnimTree *tree = obj->tree;
    unsigned int index = PrepareGoalWeight(obj, animIndex, goalWeight, goalTime, restart, false);
    XAnimClearGoalWeightKnobInternal(tree, index, goalWeight, goalTime, false);
    return XAnimSetGoalWeightNode(tree, index, goalWeight, goalTime, rate, notifyName, notifyType);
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

// 142401EC0
int XAnimSetGoalWeightNode(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, float rate,
                           unsigned int notifyName, unsigned int notifyType)
{
    XAnimInfo &info = g_xAnimInfo[infoIndex];
    XAnimClearServerNotify(&info);
    if (!info.animIndex)
    {
        goalWeight = 1.0f;
        goalTime = 0.0f;
        rate = 1.0f;
    }
    XAnimState &state = info.state;
    if (goalTime == 0.0f)
    {
        state.weight = goalWeight;
        state.goalTime = 0.0f;
        state.instantWeightChange = true;
    }
    else
    {
        if (state.weight == 0.0f)
            state.weight = goalWeight * 0.001f;
        float delta = state.weight - goalWeight;
        if (delta == 0.0f || (state.goalWeight - goalWeight) * delta > 0.0f || goalTime - state.goalTime < 0.0f)
            state.goalTime = goalTime;

        if (goalWeight != 0.0f)
        {
            float fraction = goalWeight < state.weight ? delta / state.weight : (goalWeight - state.weight) / goalWeight;
            float minTime = fraction * goalTime;
            if (state.goalTime - minTime < 0.0f)
                state.goalTime = minTime;
        }
    }
    state.goalWeight = goalWeight;
    state.rate = rate;
    info.notifyName = notifyName;
    AddAnimReference(notifyName);
    info.notifyType = (unsigned short)notifyType;
    if (notifyName && !info.animToModel && (info.flags & 3))
    {
        info.notifyChild = (unsigned short)XAnimGetDescendantWithGreatestWeight(tree, infoIndex);
        return info.notifyChild ? 0 : 2;
    }
    info.notifyChild = 0;
    return 0;
}

// Function-local static iFoo in the PS4 build.
extern unsigned int XAnimSetupSyncNodes_iFoo;

// 142402060
void XAnimSetupSyncNodes_r(XAnim *anims, int animIndex, int parFlags)
{
    XAnimEntry *entry = &anims->entries[animIndex];
    if (parFlags & 3)
    {
        if (!entry->numAnims)
        {
            bool loop = (parFlags & 1) != 0;
            if (entry->parts->bLoop == loop || DB_IsXAssetDefault(3, entry->parts->name))
                return;
            const char *treeName = ScrStringValue(anims->name);
            const char *animName = XAnimGetAnimDebugName(anims, animIndex);
            Com_Error_("", 0, ERR_SERVERDISCONNECT,
                       loop ? "\x15" "animation '%s' in '%s' cannot be sync looping and nonlooping"
                            : "\x15" "animation '%s' in '%s' cannot be sync nonlooping and looping",
                       animName, treeName);
            return;
        }
        if (entry->flags & 3)
        {
            int depth = 0;
            do
            {
                ++depth;
                entry = &anims->entries[entry->blend.children];
            } while (entry->numAnims);
            const char *name = XAnimGetAnimDebugName(anims, animIndex);
            Com_Error_("", 0, ERR_SERVERDISCONNECT,
                       "\x15" "duplicate specification of animation sync in '%s', %d nodes above '%s'",
                       ScrStringValue(anims->name), depth, name);
        }
    }

    int count = entry->numAnims;
    if (!count)
        return;
    int childFlags = (entry->flags & 0x63) | parFlags;
    if (childFlags & 0x20)
        ++XAnimSetupSyncNodes_iFoo;
    if (entry->flags & 3)
    {
        if ((entry->flags & 3) == 3)
            Com_Error_("", 0, ERR_SERVERDISCONNECT, "\x15" "animation cannot be sync looping and sync nonlooping");
        entry->flags |= 4;
    }
    entry->flags |= parFlags;
    for (int i = 0; i < count; ++i)
        XAnimSetupSyncNodes_r(anims, entry->blend.children + i, childFlags);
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

// 142402330
unsigned int XAnimRestart(XAnimTree *tree, unsigned int infoIndex, float goalTime)
{
    for (unsigned int i = infoIndex; i; i = g_xAnimInfo[i].parent)
    {
        const XAnimEntry &entry = tree->anims->entries[g_xAnimInfo[i].animIndex];
        if (entry.numAnims && (entry.flags & 4))
        {
            XAnimRestartNode(tree, i, goalTime);
            return XAnimGetInfoIndex(tree, g_xAnimInfo[infoIndex].animIndex);
        }
    }
    if (g_xAnimInfo[infoIndex].animToModel)
        return XAnimRestartNode(tree, infoIndex, goalTime);
    return infoIndex;
}

// 142404120
int XAnimSetGoalWeight(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                       unsigned int notifyName, unsigned int notifyType, int restart)
{
    XAnimTree *tree = obj->tree;
    unsigned int index = PrepareGoalWeight(obj, animIndex, goalWeight, goalTime, restart, true);
    if (!index)
        return 0;
    return XAnimSetGoalWeightNode(tree, index, goalWeight, goalTime, rate, notifyName, notifyType);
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

// 142404900
int XAnimSetCompleteGoalWeight(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                               unsigned int notifyName, unsigned int notifyType, int restart)
{
    XAnimTree *tree = obj->tree;
    unsigned int index = PrepareGoalWeight(obj, animIndex, goalWeight, goalTime, restart, false);
    return XAnimSetCompleteGoalWeightNode(tree, index, goalWeight, goalTime, rate, notifyName, notifyType);
}

// 1424049D0
void XAnimCloneAnimTree_r(const XAnimTree *from, XAnimTree *to, unsigned int fromIndex, unsigned int toParent)
{
    const XAnimInfo &info = g_xAnimInfo[fromIndex];
    unsigned int index = CloneInfo(to, info, toParent, 1, false);
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
        XAnimCloneAnimTree_r(from, to, i, index);
}

// 142404AE0
void XAnimCloneAnimTree(const XAnimTree *from, XAnimTree *to)
{
    if (to->children)
        XAnimFreeInfo(to, to->children, -1);
    to->server = from->server;
    if (from->children)
        XAnimCloneAnimTree_r(from, to, from->children, 0);
}

// 142404B30
void XAnimCloneClientAnimTree_r(const XAnimTree *from, XAnimTree *to, unsigned int fromIndex, unsigned int toParent)
{
    const XAnimInfo &info = g_xAnimInfo[fromIndex];
    unsigned int index = CloneInfo(to, info, toParent, 1, true);
    for (unsigned int i = info.children; i; i = g_xAnimInfo[i].next)
        XAnimCloneClientAnimTree_r(from, to, i, index);
}

// 142404C10
bool XAnimGetParamValue(const XAnim *anims, int animIndex, const char *paramName, float *outValue)
{
    while (animIndex)
    {
        const XAnimEntry &entry = anims->entries[animIndex];
        if (anims->paramSize)
        {
            unsigned short base = entry.firstParamIxPlusOne - 1;
            for (int i = 0; i < entry.paramCount; ++i)
            {
                const XAnimParam &param = anims->params[base + i];
                if (!strncmp(param.strName, paramName, 16))
                {
                    *outValue = param.fValue;
                    return false;  // Store clears AL even when it found the parameter.
                }
            }
        }
        animIndex = entry.parent;
    }
    return false;
}
