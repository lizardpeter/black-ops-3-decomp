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
    char pad8[0x1C];
    unsigned char bLoop;
    char pad25[0x9B];
    XAnimNotifyInfo *notify;
    unsigned char notifyCount;
};

struct XAnimEntry
{
    unsigned short type;
    unsigned short numAnims;
    char pad4[4];
    unsigned short parent;
    char padA[6];
    union
    {
        XAnimParts *parts;
        unsigned short flags;
    };
};

struct XAnimSearchEntry
{
    unsigned int name;
    unsigned short animIndex;
};

struct XAnim
{
    char pad0[4];
    int size;
    char pad8[0x10];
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
bool XAnimHasTime(const XAnim *anims, int animIndex);
bool XAnimIsLooped(const XAnim *anims, int animIndex);
bool XAnimIsClientNode(const XAnim *anims, int animIndex);
float XAnimGetNotetrackTimeFromPartsCharString(const XAnimParts *parts, const char *name);
bool XAnimDoesNoteTrackExistAtPosAfterTime(const XAnim *anims, int animIndex, unsigned int name, float startTime, float checkTime);
