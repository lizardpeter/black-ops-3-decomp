// xanim/dobj.h (reconstructed). Only the fields used in Store are exposed.
#pragma once

#include "xanim/xmodel.h"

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
    struct XAnimTree *tree;
    char pad8[8];
    GfxSiegeAnimState **siegeAnimations;
    const XModel **models;
    unsigned int hidePartBits[12];
    char pad50[8];
    DObjAnimMat *mat;
    DObjAnimMat *altMat;
    char pad68[0x98];
    volatile int locked;
    unsigned int duplicatePartsRef;
    unsigned int ignoreCollision;
    float radius;
    char pad110[0xA];
    unsigned short numCosmeticBones;
    unsigned short numSiegeAnimations;
    char pad11E[2];
    short numBones;
    unsigned char numModels;
    char pad123;
    unsigned short flags;
};

static_assert(__builtin_offsetof(GfxSiegeAnimState, animNow) == 0x80);
static_assert(__builtin_offsetof(DObj, flags) == 0x124);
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
void DObjLock(DObj *obj);
void DObjAddHierarchyBits(DObj *obj, short boneIndex, unsigned int *partBits);
void DObjGetBasePoseMatrix(DObj *obj, short boneIndex, DObjAnimMat *outMat);
void DObjCalcBaseSkel(DObj *obj, DObjAnimMat *skel, unsigned int *partBits);
