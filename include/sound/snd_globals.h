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

struct SndVoice;
struct SndDuck;
struct SndAlias;

struct SndDuckActive
{
	const SndDuck *duck;
	SndVoice *voice;
	char pad10[0x18];
	int endTime;
	char pad2C[0x0C];
	float effect;
	char pad3C[4];
};
static_assert(sizeof(SndDuckActive) == 0x40, "active duck");

struct SndVoice
{
	char pad00[0x68];
	int frameRate;                        // +0x68
	char pad6C[0x1C];
	int unknown88;
	char pad8C[0x14];
	SndPlayback *playback;                // +0xA0
	int playbackId;
	char padAC[4];
	int secondaryId;                      // +0xB0
	char padB4[0x3C];
	int unknownF0;
	char padF4[4];
	const SndAlias *alias;                // +0xF8
	char pad100[0x94];
	struct
	{
		float value;
		float goal;
		float rate;
	} fade;                               // +0x194
	char pad1A0[0xD0];
	long long played;                     // +0x270
	char pad278[0x10];
	const SndDuck *duck;                  // +0x288
	SndDuckActive *activeDuck;
	bool paused;                          // +0x298
	char pad299[4];
	bool aliasFadeOut;                    // +0x29D
	char pad29E;
	bool softStop;
	char pad2A0[8];
};
static_assert(sizeof(SndVoice) == 0x2A8, "voice");

struct SndGlobals
{
	unsigned int magic;                   // +0x00
	int init;                             // +0x04
	char pad08[0x0C];
	int time;                             // +0x14
	char pad18[8];
	unsigned int frame;                   // +0x20
	char pad24[4];
	SndDriverGlobals *global_constants;   // +0x28
	char pad30[0x10];
	unsigned int playbackIdCounter;       // +0x40
	unsigned int defaultHash;             // +0x44
	char pad48[0x0C];
	int activeListenerCount;              // +0x54
	char pad58[0x380 - 0x58];
	SndVoice voice[96];                   // +0x380
	unsigned int voiceAliasHash[96];      // +0x10280
	float voiceOrigin[96][3];             // +0x10400
	SndEntState entState[0x701];           // +0x10880
	char padAA9E0[0xB3A00 - 0xAA9E0];
	SndDuckActive activeDucks[128];       // +0xB3A00
	int duckCategoryIndex[14];            // +0xB5A00
	char padB5A38[0xB6458 - 0xB5A38];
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
