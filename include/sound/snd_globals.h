// sound/snd_globals.h: sound runtime state and driver tables.
#pragma once

#include "sound/snd_queue.h"

struct SndDriverGlobals;

struct SndEntState
{
	unsigned int contexts[64];
	unsigned long long handle;            // +0x100
	char pad108[0x14];
	float orientation[9];                 // +0x11C
	float origin[3];                      // +0x140
	float velocity[3];                    // +0x14C
	unsigned int lastUsed;                // +0x158
	int hasPosition;                      // +0x15C
};
static_assert(sizeof(SndEntState) == 0x160, "entity sound state");

struct SndPlayback
{
	unsigned int id;
	float attenuation;
	int timingMs[2];                     // length and time played, order unconfirmed
	unsigned int aliasId;
	int use;
	unsigned long long entHandle;
	SndPlayback *next;
};
static_assert(sizeof(SndPlayback) == 0x28, "sound playback");

struct SndGlobals
{
	unsigned int magic;                   // +0x00
	int init;                             // +0x04
	char pad08[0x18];
	unsigned int frame;                   // +0x20
	char pad24[4];
	SndDriverGlobals *global_constants;   // +0x28
	char pad30[0x10];
	unsigned int playbackIdCounter;       // +0x40
	unsigned int defaultHash;             // +0x44
	char pad48[0x10880 - 0x48];
	SndEntState entState[0x701];           // +0x10880
	char padAA9E0[0xB6458 - 0xAA9E0];
	SndPlayback playbacks[0x300];          // +0xB6458
	SndPlayback *playbackFreeList;        // +0xBDC58
	int playbacksInUse;                   // +0xBDC60
	bool command_process_flag;            // +0xBDC64
	char padBDC65[0xBF7A4 - 0xBDC65];
	int queueTimeUs;                      // +0xBF7A4
	char padBF7A8[0xBF7F0 - 0xBF7A8];
	int banksLoading;                     // +0xBF7F0
	char padBF7F4[8];
	bool bankUpdateStatus;                // +0xBF7FC
	char padBF7FD[0xCCC60 - 0xBF7FD];
	SndQueueBuffers queueBuffers;         // +0xCCC60
	SndCommandQueue CGQ;                  // +0x1CD080
	SndCommandQueue SNDQ;                 // +0x1CD0B8
};
static_assert(__builtin_offsetof(SndGlobals, CGQ) == 0x1CD080, "client queue");
static_assert(__builtin_offsetof(SndGlobals, SNDQ) == 0x1CD0B8, "sound queue");
static_assert(__builtin_offsetof(SndGlobals, bankUpdateStatus) == 0xBF7FC, "bank status");
extern SndGlobals g_snd;

const void *SND_FindRowAlias(unsigned int id);

// Driver rows, with just their names and ids identified so far.
struct SndVolumeGroup
{
	char pad00[0x80];
	unsigned int id;
	char pad84[0x18];
};

struct SndCurve
{
	char name[64];
	unsigned int id;
	char pad44[0x40];
};

struct SndPan
{
	char name[64];
	unsigned int id;
	char pad44[0x1C];
};

struct SndMaster
{
	char name[64];
	unsigned int id;
	char pad44[0x108];
};

struct SndFutz
{
	char name[64];
	unsigned int id;
	char pad44[0x40];
};

struct SndContext
{
	char pad00[0x40];
	unsigned int typeId;
	char pad44[0x498 - 0x44];
};

struct SndDriverGlobals
{
	char pad00[8];
	unsigned int groupCount;  // +0x08
	SndVolumeGroup *groups;
	unsigned int curveCount;  // +0x18
	SndCurve *curves;
	unsigned int panCount;    // +0x28
	SndPan *pans;
	char pad38[0x10];
	unsigned int contextCount; // +0x48
	SndContext *contexts;
	unsigned int masterCount; // +0x58
	SndMaster *masters;
	unsigned int futzCount;   // +0x68
	SndFutz *futzes;
};
static_assert(__builtin_offsetof(SndDriverGlobals, futzes) == 0x70, "sound driver tables");

void *SND_FindRowGroup(unsigned int id);
void *SND_FindRowCurve(unsigned int id);
void *SND_FindRowPan(unsigned int id);
void *SND_FindRowDuckGroup(unsigned int id);
void *SND_FindRowMaster(unsigned int id);
SndMaster *SND_GetMaster(unsigned int id);
SndFutz *SND_GetFutz(unsigned int id);
SndCurve *SND_GetCurveById(unsigned int id);
SndPan *sub_14265C8A0();
void *SND_FindRowDuck(unsigned int id);
void *SND_FindRowReverb(unsigned int id);
void *sub_14265CC30(unsigned int id);
void *sub_14265CC40(unsigned int id);
