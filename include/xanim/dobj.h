// xanim/dobj.h (reconstructed). Only the fields used in Store are exposed.
#pragma once

struct PhysGeomList
{
    char pad0[0x10];
    unsigned int contents;
};

struct Collmap
{
    PhysGeomList *geomList;
    char pad8[8];
};

struct XModelCollSurf
{
    char pad0[0xC];
    float mins[3];
    float maxs[3];
    short boneIndex;
    char pad26[0xA];
};

struct XBoneInfo
{
    char pad0[0x24];
    float radiusSquared;
    char pad28[4];
};

struct XModel
{
    const char *name;
    unsigned char numBones;
    unsigned char numRootBones;
    unsigned short numCosmeticBones;
    char padC[4];
    const unsigned int *boneNames;
    const unsigned char *parentList;
    char pad20[0xB8];
    XModelCollSurf *collSurfs;
    int numCollSurfs;
    unsigned int contents;
    XBoneInfo *boneInfo;
    char padF0[0x28];
    unsigned char numCollmaps;
    char pad119[0x17];
    Collmap *collmaps;
};

struct DObjAnimMat
{
    float quat[4];
    float trans[3];
    float transWeight;
};

struct GfxSiegeAnim
{
    char pad0[0x28];
    XBoneInfo bonesBounds;
};

struct GfxSiegeAnimState
{
    struct
    {
        GfxSiegeAnim *anim;
        char pad8[0x18];
    } anims[4];
    int animNow;
};

struct DObj
{
    char pad0[0x10];
    GfxSiegeAnimState **siegeAnimations;
    const XModel **models;
    unsigned int hidePartBits[12];
    char pad50[8];
    DObjAnimMat *mat;
    DObjAnimMat *altMat;
    char pad68[0xA0];
    unsigned int ignoreCollision;
    float radius;
    char pad110[0xC];
    unsigned short numSiegeAnimations;
    char pad11E[2];
    short numBones;
    unsigned char numModels;
    char pad123;
    unsigned short flags;
};

static_assert(sizeof(DObjAnimMat) == 0x20);
static_assert(__builtin_offsetof(GfxSiegeAnimState, animNow) == 0x80);
static_assert(__builtin_offsetof(DObj, flags) == 0x124);
static_assert(sizeof(Collmap) == 0x10);
static_assert(sizeof(XModelCollSurf) == 0x30);
static_assert(sizeof(XBoneInfo) == 0x2C);
static_assert(__builtin_offsetof(XModel, collSurfs) == 0xD8);
static_assert(__builtin_offsetof(XModel, boneInfo) == 0xE8);
static_assert(__builtin_offsetof(XModel, collmaps) == 0x130);
static_assert(__builtin_offsetof(DObj, radius) == 0x10C);
static_assert(__builtin_offsetof(DObj, numModels) == 0x122);

void DObjGetBounds(const DObj *obj, float *mins, float *maxs);
unsigned int DObjGetBoneNameId(const DObj *obj, short boneIndex);
int DObjHasContents(const DObj *obj, unsigned int contentmask);
unsigned int DObjGetContents(const DObj *obj);
PhysGeomList *DObjGetCollmap(const DObj *obj);
int DObjGetBoneBounds(const DObj *obj, int modelIndex, short boneIndex, float *mins, float *maxs);
int DObjGetModelBoneIndex(const DObj *obj, const char *modelName, unsigned int name, short *index);
int DObjGetModelBoneIndex(const DObj *obj, int modelIndex, unsigned int name, short *index);
int DObjGetBoneIndex(const DObj *obj, unsigned int name, short *index, unsigned int modelMask);
int DObjGetModelIndexFromBoneIndex(const DObj *obj, short boneIndex, int *outModelIndex);
short DObjGetParentBone(const DObj *obj, short childBoneIndex);
int DObjGetChildBones(const DObj *obj, short parentBone, short *children, int maxChildren, const char *modelName, int offset);
int DObjGetAllChildBones(const DObj *obj, short parentBone, short *children, int maxChildren, const char *modelName, int offset);

void DObjGetBoneInfo(const DObj *obj, XBoneInfo **boneInfo);
void DObjSetLocalTagInternal(DObj *obj, const float *trans, const float *angles, short boneIndex);
void DObjSetAngles(DObjAnimMat *rotTrans, const float *angles);
