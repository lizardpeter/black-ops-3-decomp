#pragma once
// Loading assets from the fastfiles: the generated Load_* functions. Source path from the PS4 builds
// (database/db_load.cpp). Only the functions on the Direct3D boundary are rebuilt so far.

// Reads `size` bytes of the stream into `ptr`. atStreamStart: whether the data is at the stream's current position
// (in the block being loaded) rather than at `ptr` already. Returns false when the data is not loaded now.
bool Load_Stream(bool atStreamStart, const void *ptr, int size);  // 1414E19E0, database/db_stream_load.cpp

// A shader program as the fastfile stores it: a header with the bytecode, then the device object it is made into.
struct MaterialShaderProgramLoad
{
	void *unk00;
	const void *bytecode;      // +0x08
	unsigned int length;       // +0x10
	unsigned int pad14;
};

// The loader's globals: what is being loaded now. Names describe use.
extern MaterialShaderProgramLoad *unk_147C79BA0;  // the vertex shader program being loaded
extern MaterialShaderProgramLoad *unk_147C79498;  // pixel
extern MaterialShaderProgramLoad *unk_147C78BD8;  // the tessellation vertex shader
extern MaterialShaderProgramLoad *unk_147C793D0;  // hull
extern MaterialShaderProgramLoad *unk_147C78A70;  // domain
extern MaterialShaderProgramLoad *unk_147C798C0;  // geometry
extern MaterialShaderProgramLoad *unk_147C78CE0;  // compute
extern char *unk_147C79A68;  // the shader whose device object (at +0x10) each loader makes
extern char *unk_147C799A8;
extern char *unk_147C79150;
extern char *unk_147C79080;
extern char *unk_147C78AC8;
extern char *unk_147C79A38;
extern char *unk_147C78D80;  // the compute method being loaded: device object at +0, constants variant at +0x30
extern char *unk_147C790D0;  // the draw method being loaded: constants variant at +0x4A
extern void *unk_147C78B58;  // the stream position of the last header read
extern void *unk_147C78AE8;  // where the last bytecode went
extern char *unk_14F93C388;  // the stream's current position
extern unsigned char unk_1486F0F5C;  // the constants variant the device was made for; 1 means none

void sub_1414A6F20();
void sub_1414A6FF0();
void sub_1414A70C0();
void sub_1414A7190();
void sub_1414A7260();
void sub_1414A7330();
void sub_1414A7400();
