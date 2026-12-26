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

struct SndAlias
{
	char pad00[0x38];
	unsigned int assetId;
	char pad3C[0x9C];
};
static_assert(sizeof(SndAlias) == 0xD8, "sound alias");

struct SndAliasList
{
	char pad00[0x10];
	const SndAlias *head;
	unsigned int count;
	char pad1C[0x0C];
};
static_assert(sizeof(SndAliasList) == 0x28, "sound alias list");

const SndAliasList *SND_BankAliasLookup(unsigned int id);
bool SND_AssetBankFindEntry(unsigned int id, const SndAssetBankEntry **entry, int *file);
bool SND_AssetBankFindLoaded(unsigned int id, const SndAssetBankEntry **entry, const void **data);
int SND_GetPlaybackTime(const char *name);
const SndAliasList *SND_FindAlias(const char *name);
bool SND_HasLoadingBanks();

struct SndAliasCacheEntry
{
	unsigned int id;
	const SndAliasList *list;
};

struct SndBankGlobals
{
	unsigned int magic;
	char pad04[0x4C];
	unsigned int hit;
	unsigned int miss;
	unsigned int collision;
	char pad5C[4];
	SndAliasCacheEntry aliasCache[4096];   // +0x60
	unsigned int missingAliasCache[4096];  // +0x10060
};
static_assert(__builtin_offsetof(SndBankGlobals, missingAliasCache) == 0x10060, "missing alias cache");
extern SndBankGlobals g_sb;

const SndAliasList *SND_BankAliasLookupCache(unsigned int id);
