// xanim/xanim.h (reconstructed). Partial Store structures.
#pragma once

struct XModel;

struct XAnimNotifyInfo
{
    unsigned int name;
    float time;
    unsigned int param1;
    unsigned int param2;
};

struct XAnimParts
{
    const char *name;
    char pad8[0x18];
    unsigned short numframes;
    unsigned short extraChannelCount;
    unsigned char bLoop;
    unsigned char bLoopSync;
    unsigned char bDelta;
    unsigned char bDelta3D;
    char pad28[2];
    unsigned char bExtraChannel;
    char pad2B[0x17];
    unsigned short totalBoneCount;
    char pad44[0x10];
    float frequency;
    char pad58[0x10];
    const unsigned int *names;
    char pad70[0x30];
    const unsigned char *extra;
    char padA8[0x18];
    XAnimNotifyInfo *notify;
    unsigned char notifyCount;
    char padC9[0x27];
    struct XAnimDeltaPart *deltaPart;
};

struct XAnimEntry
{
    unsigned short type;
    unsigned short numAnims;
    unsigned short firstParamIxPlusOne;
    unsigned short paramCount;
    unsigned short parent;
    char padA[6];
    union
    {
        XAnimParts *parts;
        unsigned short flags;
        struct
        {
            unsigned short flags;
            unsigned short children;
        } blend;
    };
};

struct XAnimSearchEntry
{
    unsigned int name;
    unsigned short animIndex;
};

struct XAnimParam
{
    char strName[16];
    float fValue;
};

struct XAnim
{
    unsigned int name;
    int size;
    int paramSize;
    char padC[4];
    XAnimParam *params;
    unsigned int *debugAnimNames;
    XAnimSearchEntry *sortedSearchList;
    XAnimEntry entries[1];
};

struct XModelNameMap
{
    unsigned int name;
    unsigned short index;
};

static_assert(sizeof(XAnimNotifyInfo) == 0x10);
static_assert(__builtin_offsetof(XAnimParts, notify) == 0xC0);
static_assert(sizeof(XAnimEntry) == 0x18);
static_assert(__builtin_offsetof(XAnim, entries) == 0x28);
static_assert(sizeof(XAnimSearchEntry) == 8);
static_assert(sizeof(XModelNameMap) == 8);

int XAnimGetAnimIndex(const XAnim *anims, unsigned int name);
int XAnimGetAnimIndex(const XAnim *anims, const char *name);
void XAnimInitModelMap(const XModel *const *models, unsigned int numModels, XModelNameMap *modelMap);
const char *XAnimGetAnimDebugName(const XAnim *anims, int animIndex);
void XAnimSetupSyncNodes_r(XAnim *anims, int animIndex, int parFlags);
bool XAnimHasTime(const XAnim *anims, int animIndex);
bool XAnimIsLooped(const XAnim *anims, int animIndex);
bool XAnimIsClientNode(const XAnim *anims, int animIndex);
float XAnimGetNotetrackTimeFromPartsCharString(const XAnimParts *parts, const char *name);
bool XAnimDoesNoteTrackExistAtPosAfterTime(const XAnim *anims, int animIndex, unsigned int name, float startTime, float checkTime);

struct XAnimTree
{
    XAnim *anims;
    unsigned int children;
    int server;
};

struct XAnimState
{
    float currentAnimTime;
    float oldTime;
    float goalTime;
    float goalWeight;
    float weight;
    float rate;
    unsigned short cycleCount;
    unsigned short oldCycleCount;
    bool instantWeightChange;
    char pad1D[3];
};

struct XAnimInfo
{
    char pad0[8];
    union
    {
        XAnimParts *parts;
        unsigned short flags;
    };
    XAnimState state;
    unsigned int animToModel;
    unsigned int notifyName;
    unsigned short notifyChild;
    short notifyIndex;
    unsigned short notifyType;
    char pad3E[2];
    unsigned int prev;
    unsigned int next;
    unsigned int children;
    unsigned int parent;
    int animIndex;
    char pad54[4];
};

static_assert(sizeof(XAnimState) == 0x20);
static_assert(sizeof(XAnimInfo) == 0x58);
static_assert(__builtin_offsetof(XAnimInfo, notifyIndex) == 0x3A);
static_assert(__builtin_offsetof(XAnimInfo, animIndex) == 0x50);
static_assert(__builtin_offsetof(XAnimParts, frequency) == 0x54);

extern XAnimInfo g_xAnimInfo[6000];

float XAnimGetAverageRateFrequency(const XAnimTree *tree, unsigned int infoIndex);
unsigned short XAnimGetNextNotifyIndex(const XAnimParts *parts, float time);
void XAnimResetTime(unsigned int infoIndex);
unsigned int XAnimGetSubtreeInfoIndex(int animIndex, unsigned int infoIndex);
unsigned int XAnimGetInfoIndex(const XAnimTree *tree, int animIndex);
float XAnimGetTime(const XAnimTree *tree, int animIndex);
float XAnimGetWeight(const XAnimTree *tree, int animIndex);
int XAnimGetCurrentDeathAnim(const XAnimTree *tree, unsigned int infoIndex);
unsigned int XAnimGetDescendantWithGreatestWeight(const XAnimTree *tree, unsigned int infoIndex);
void XAnimSetSyncParentTime(unsigned int infoIndex, float time);
void XAnimSetTime(XAnimTree *tree, int animIndex, float time);

void XAnimClearServerNotify(XAnimInfo *info);
void XAnimClearEmptyBlendNodes_Internal(XAnimTree *tree, unsigned int infoIndex);
void XAnimClearGoalWeightInternal(XAnimTree *tree, unsigned int infoIndex, float blendTime, int forceBlendTime);
void XAnimClearTreeGoalWeightsInternal(XAnimTree *tree, unsigned int infoIndex, float blendTime, int forceBlendTime);
void XAnimClearTreeGoalWeightsStrict(XAnimTree *tree, int animIndex, float blendTime);
void XAnimClearGoalWeightKnobInternal(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, bool ignoreAdditive);

struct DObj;
unsigned int XAnimGetAnimMap(const XAnimParts *parts, const XModelNameMap *modelMap);
void XAnimResetAnimMap_r(XModelNameMap *modelMap, unsigned int infoIndex);
void XAnimResetAnimMap(DObj *obj, unsigned int infoIndex);
unsigned int XAnimAllocInfoWithParent(XAnimTree *tree, unsigned int animToModel, int animIndex, unsigned int parentIndex,
                                      int after, DObj *obj);
void XAnimFreeInfo(XAnimTree *tree, unsigned int infoIndex, int dobjNum);
void XAnimCheckFreeInfo(XAnimTree *tree, unsigned int infoIndex, int hasWeight, int dobjNum);
unsigned int XAnimEnsureGoalWeightParent(DObj *obj, int animIndex);
unsigned int XAnimAllocInfoIndex(DObj *obj, int animIndex, int after);
unsigned int XAnimCloneInitTime(XAnimTree *tree, unsigned int infoIndex, unsigned int parentIndex);
unsigned int XAnimRestartNode(XAnimTree *tree, unsigned int infoIndex, float goalTime);
unsigned int XAnimRestart(XAnimTree *tree, unsigned int infoIndex, float goalTime);
void XAnimCloneAnimTree_r(const XAnimTree *from, XAnimTree *to, unsigned int fromIndex, unsigned int toParent);
void XAnimCloneAnimTree(const XAnimTree *from, XAnimTree *to);
void XAnimCloneClientAnimTree_r(const XAnimTree *from, XAnimTree *to, unsigned int fromIndex, unsigned int toParent);

typedef void *(*XAnimAlloc)(unsigned long long size);
void XAnimInit();
void XAnimCreate(XAnim *anims, int animIndex, const char *name);
void XAnimBlend(XAnim *anims, int animIndex, const char *name, unsigned int children, unsigned int num, unsigned int flags);
XAnim *XAnimCreateAnimsWithValues(const char *name, int size, int paramCount, bool makeSearchable, XAnimAlloc alloc);
XAnimTree *XAnimCreateTree(XAnim *anims, int server);
void XAnimFreeTree(XAnimTree *tree, int dobjHandle);
bool XAnimGetParamValue(const XAnim *anims, int animIndex, const char *paramName, float *outValue);

struct XAnimRotPos
{
    float rot[4];
    float weight;
    float trans[3];
};

void XAnimCalcRelDeltaParts(const XAnimParts *parts, float scale, float time1, float time2, XAnimRotPos *result, int quatIndex);
void XAnimCalcAbsDeltaParts(const XAnimParts *parts, float scale, float time, XAnimRotPos *result);
void XAnimGetRelDelta(const XAnim *anims, int animIndex, float *rot, float *trans, float time1, float time2);
void XAnimGetAbsDelta(const XAnimParts *parts, float *rot, float *trans, float time);

struct XAnimDeltaInfo
{
    bool clear;
    bool normalize;
    bool absolute;
    bool useGoalWeight;
};

void XAnimCalcDeltaTree(const DObj *obj, unsigned int infoIndex, float weightScale, XAnimDeltaInfo deltaInfo, XAnimRotPos *result);
void XAnimCalcDelta(const DObj *obj, int animIndex, float *rot, float *trans, bool useGoalWeight);
void XAnimCalcAbsDelta(const DObj *obj, int animIndex, float *rot, float *trans);

int XAnimSetGoalWeightNode(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, float rate,
                           unsigned int notifyName, unsigned int notifyType);
int XAnimSetCompleteGoalWeightNode(XAnimTree *tree, unsigned int infoIndex, float goalWeight, float goalTime, float rate,
                                   unsigned int notifyName, unsigned int notifyType);
int XAnimSetCompleteGoalWeightKnob(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                                   unsigned int notifyName, unsigned int notifyType, int restart);
int XAnimSetGoalWeightKnobAll(DObj *obj, int animIndex, int rootIndex, float goalWeight, float goalTime, float rate,
                              unsigned int notifyName, unsigned int notifyType, int restart);
int XAnimSetCompleteGoalWeightKnobAll(DObj *obj, int animIndex, int rootIndex, float goalWeight, float goalTime, float rate,
                                      unsigned int notifyName, unsigned int notifyType, int restart);
int XAnimSetGoalWeightKnob(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                           unsigned int notifyName, unsigned int notifyType, int restart);
int XAnimSetGoalWeight(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                       unsigned int notifyName, unsigned int notifyType, int restart);
int XAnimSetCompleteGoalWeight(DObj *obj, int animIndex, float goalWeight, float goalTime, float rate,
                               unsigned int notifyName, unsigned int notifyType, int restart);
