// sound/snd_bank.h: fields used for playback time, in the Store build.
#pragma once

#pragma pack(push, 4)
struct SndAssetBankEntry
{
	unsigned int id;
	unsigned int size;
	unsigned int frameCount;
	char pad0C[4];
	unsigned long long offset;
	unsigned char frameRate;  // +0x18  encoded rate
	char pad19[0x0B];
};
#pragma pack(pop)
static_assert(sizeof(SndAssetBankEntry) == 0x24, "sound bank entry");

unsigned int SND_AssetBankGetFrameRate(const SndAssetBankEntry *entry);

struct SndAlias
{
	char pad00[0x38];
	unsigned int assetId;
	char pad3C[0x2C];
	unsigned int flags;          // +0x68
	char pad6C[0x6C];
};
static_assert(sizeof(SndAlias) == 0xD8, "sound alias");

struct SndAliasList
{
	char pad00[8];
	unsigned int id;
	char pad0C[4];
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

struct SndAliasIndex
{
	unsigned short value;
	unsigned short next;
};

struct SndBank
{
	char pad00[0x20];
	unsigned int aliasCount;
	SndAliasList *aliases;
	SndAliasIndex *aliasIndex;
};

struct SndAssetBank
{
	char pad00[0x900];
	SndAssetBankEntry *entries;          // +0x900
	unsigned int entryCount;
	int file;
	int valid;
};

struct SndBankLoad
{
	SndBank *bank;
	SndAssetBank streamAssetBank;        // +0x008
	SndAssetBank loadAssetBank;          // +0x920
	SndAssetBankEntry *loadedEntries;    // +0x1238
	const char *loadedData;
	char pad1248[8];
	unsigned int loadedCount;
	char pad1254[8];
	int inactive;                        // +0x125C
	char pad1260[0x10];
	int state;                           // +0x1270
};
static_assert(sizeof(SndBankLoad) == 0x1278, "sound bank load");
static_assert(__builtin_offsetof(SndBankLoad, loadedEntries) == 0x1238, "loaded assets");

enum { CRITSECT_SOUND_BANK = 16, SND_BANK_LOADED = 7 };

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
	SndBankLoad loads[32];                 // +0x14060
};
static_assert(__builtin_offsetof(SndBankGlobals, missingAliasCache) == 0x10060, "missing alias cache");
extern SndBankGlobals g_sb;

const SndAliasList *SND_BankAliasLookupCache(unsigned int id);
bool SND_AssetInUse(unsigned int assetId, const SndBankLoad *load);
