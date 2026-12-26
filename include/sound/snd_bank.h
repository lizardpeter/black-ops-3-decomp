// sound/snd_bank.h: bank and asset lookups in the Store build.
#pragma once

#include "universal/sys_critsect.h"

#pragma pack(push, 4)
struct SndAssetBankEntry
{
	unsigned int id;
	unsigned int size;
	unsigned int frameCount;
	char pad0C[4];
	unsigned long long offset;
	unsigned char frameRate;  // +0x18  encoded rate
	unsigned char channelCount;
	unsigned char looping;
	unsigned char format;
	unsigned char pad1C[8];
};
#pragma pack(pop)
static_assert(sizeof(SndAssetBankEntry) == 0x24, "sound bank entry");

unsigned int SND_AssetBankGetFrameRate(const SndAssetBankEntry *entry);

struct SndAlias
{
	char pad00[0x38];
	unsigned int assetId;
	char pad3C[0x0C];
	unsigned int assetIdSustain; // +0x48
	char pad4C[0x1C];
	unsigned int flags;          // +0x68
	unsigned int flags2;         // +0x6C
	char pad70[0x58];
	short fadeOut;               // +0xC8 in milliseconds
	char padCA[0x0E];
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

struct SndReverb
{
	char name[64];
	unsigned int id;
	char pad44[0x5C];
};

struct SndDuck
{
	char name[64];
	unsigned int id;
	char pad44[0x10];
	float length;                // +0x54
	char pad58[0x30];
};

struct SndBank
{
	const char *name;
	const char *zone;
	const char *gameLanguage;
	const char *soundLanguage;
	unsigned int aliasCount;
	SndAliasList *aliases;
	SndAliasIndex *aliasIndex;
	unsigned int reverbCount;  // +0x38
	SndReverb *reverbs;
	unsigned int duckCount;    // +0x48
	SndDuck *ducks;
};

struct SndAssetBankLoad
{
	unsigned int magic;
	unsigned int version;
	unsigned int entrySize;
	char pad0C[8];
	unsigned int headerEntryCount;       // +0x014
	char pad18[8];
	long long fileSize;                  // +0x020
	long long entriesOffset;
	long long checksumOffset;
	char pad38[0x800 - 0x38];
	char filename[256];                  // +0x800
	SndAssetBankEntry *entries;          // +0x900
	unsigned int entryCount;
	int file;
	int indicesLoaded;
	int indicesAllocated;
};

struct SndBankLoad
{
	SndBank *bank;
	SndAssetBankLoad streamAssetBank;        // +0x008
	SndAssetBankLoad loadAssetBank;          // +0x920
	SndAssetBankEntry *loadedEntries;    // +0x1238
	char *loadedData;
	unsigned int loadedAssetCount;
	unsigned int queuedAssetCount;
	unsigned int loadedEntryCount;
	unsigned int loadedDataSize;
	char pad1258[4];
	int inactive;                        // +0x125C
	char pad1260[4];
	int streamRequestId;
	int pendingIo;
	int ioError;
	int state;                           // +0x1270
	unsigned int pendingReads;
};
static_assert(sizeof(SndBankLoad) == 0x1278, "sound bank load");
static_assert(__builtin_offsetof(SndBankLoad, loadedEntries) == 0x1238, "loaded assets");

enum { CRITSECT_SOUND_BANK = 16 };

// Names describe the next step in SND_BankLoadUpdateState.
enum SndBankLoadState
{
	SND_BANK_NEW = 0,
	SND_BANK_STREAM_HEADER = 1,
	SND_BANK_STREAM_TOC = 2,
	SND_BANK_LOAD_HEADER = 3,
	SND_BANK_LOAD_TOC = 4,
	SND_BANK_ENQUEUE = 5,
	SND_BANK_WAIT = 6,
	SND_BANK_LOADED = 7,
	SND_BANK_ERROR = 8,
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
	SndBankLoad loads[32];                 // +0x14060
	int loadGate;
	char pad38F64[0xC];
	SndBankLoad *sequentialReadInProgress; // +0x38F70
	char header[0x800];
};
static_assert(__builtin_offsetof(SndBankGlobals, missingAliasCache) == 0x10060, "missing alias cache");
extern SndBankGlobals g_sb;

const SndAliasList *SND_BankAliasLookupCache(unsigned int id);
bool SND_AssetInUse(unsigned int assetId, const SndBankLoad *load);
SndReverb *SND_GetReverb(unsigned int id);
SndDuck *SND_GetDuckById(unsigned int id);

// Sound patches search all banks. The runtime getters skip inactive banks.
template <typename Row>
static Row *FindBankRow(unsigned int id, Row *SndBank::*rows, unsigned int SndBank::*count, bool activeOnly)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_SOUND_BANK, SCOPED_CRITSECT_NORMAL);
	Row *result = nullptr;
	for (const SndBankLoad &load : g_sb.loads)
	{
		const SndBank *bank = load.bank;
		if (!bank || (activeOnly && load.inactive))
			continue;
		for (unsigned int i = 0; i < bank->*count; ++i)
		{
			Row *row = &(bank->*rows)[i];
			if (row->id == id)
			{
				result = row;
				break;
			}
		}
		if (result)
			break;
	}
	ScopedCriticalSection_Destruct(&lock);
	return result;
}

int SND_EntryCompare(const void *a, const void *b);

// The file size field of each record in the file id table.
struct SndFileSize
{
	long long size;
	char pad08[0x150];
};
extern SndFileSize unk_148E4C8B0[128];

bool SND_HeaderCheck(SndBank *bank, const SndAssetBankLoad *assetBank);
bool SND_TocCheck(SndBank *bank, SndAssetBankLoad *assetBank);

void SND_BankReadCallback(int request, int status, long long bytesRead, void *context);
void SND_StreamRead(SndBankLoad *load, int file, long long offset, long long size, void *data);
void SND_BankLoadError(SndBankLoad *load);
bool SND_StartTocRead(SndBankLoad *load, SndAssetBankLoad *assetBank);
void SND_EnqueueLoadedAssets(SndBankLoad *load);
bool SND_StartHeaderRead(bool streamed, SndAssetBankLoad *assetBank, SndBankLoad *load);
void SND_BankLoadUpdateState(SndBankLoad *load);
