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
    char padA[6];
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

struct DObj
{
    char pad0[0x18];
    const XModel **models;
    unsigned int hidePartBits[12];
    char pad50[0xB8];
    unsigned int ignoreCollision;
    float radius;
    char pad110[0x10];
    short numBones;
    unsigned char numModels;
};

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
