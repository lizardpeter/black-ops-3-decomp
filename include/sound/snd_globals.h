// sound/snd_globals.h: the part of g_snd used by the sound bank and driver lookups.
#pragma once

struct SndDriverGlobals;

struct SndGlobals
{
	unsigned int magic;                   // +0x00
	int init;                             // +0x04
	char pad08[0x20];
	SndDriverGlobals *global_constants;   // +0x28
	char pad30[0x14];
	unsigned int defaultHash;             // +0x44
	char pad48[0xBF7FC - 0x48];
	bool bankUpdateStatus;                // +0xBF7FC
};
static_assert(__builtin_offsetof(SndGlobals, bankUpdateStatus) == 0xBF7FC, "bank status");
extern SndGlobals g_snd;

const void *SND_FindRowAlias(unsigned int id);
