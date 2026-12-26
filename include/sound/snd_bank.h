// sound/snd_bank.h: fields used for playback time, in the Store build.
#pragma once

struct SndAssetBankEntry
{
	unsigned int id;
	unsigned int size;
	unsigned int frameCount;
	char pad0C[0x0C];
	unsigned char frameRate;  // +0x18  encoded rate
	char pad19[0x0B];
};
static_assert(sizeof(SndAssetBankEntry) == 0x24, "sound bank entry");

unsigned int SND_AssetBankGetFrameRate(const SndAssetBankEntry *entry);
