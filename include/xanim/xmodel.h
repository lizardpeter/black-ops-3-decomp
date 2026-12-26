// xanim/xmodel.h (reconstructed). Partial Store structures.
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

struct XModelSubmodel
{
    const struct XModel *model;
    char pad8[0x20];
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
    char pad138[8];
    int numSubmodels;
    XModelSubmodel *submodels;
};

struct DObjAnimMat
{
    float quat[4];
    float trans[3];
    float transWeight;
};

static_assert(sizeof(DObjAnimMat) == 0x20);
static_assert(sizeof(Collmap) == 0x10);
static_assert(sizeof(XModelCollSurf) == 0x30);
static_assert(sizeof(XBoneInfo) == 0x2C);
static_assert(__builtin_offsetof(XModel, collSurfs) == 0xD8);
static_assert(__builtin_offsetof(XModel, boneInfo) == 0xE8);
static_assert(__builtin_offsetof(XModel, collmaps) == 0x130);
static_assert(sizeof(XModelSubmodel) == 0x28);
static_assert(__builtin_offsetof(XModel, submodels) == 0x148);

void ConvertQuatToInverseMat(const DObjAnimMat *mat, float axis[4][3]);
int XModelGetStaticBounds(const XModel *model, const float axis[3][3], float *mins, float *maxs);
int XModelGetNextDObjBoneIndex(const XModel *model, unsigned int name, short *index);
int XModelGetAllChildBones(const XModel *model, short parentBone, short *children, int maxChildren, int offset);
