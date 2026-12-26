#include "sound/snd_bank.h"
#include "sound/snd_globals.h"
#include "sound/snd_quit.h"
#include "sound/snd_utils.h"
#include "qcommon/common.h"
#include "qcommon/qcommon.h"

#include <stdlib.h>
#include <string.h>

// 142654910
unsigned int SND_AssetBankGetFrameRate(const SndAssetBankEntry *entry)
{
	switch (entry->frameRate)
	{
	case 0: return 8000;
	case 1: return 12000;
	case 2: return 16000;
	case 3: return 24000;
	case 4: return 32000;
	case 5: return 44100;
	case 7: return 96000;
	case 8: return 192000;
	case 6:
	default: return 48000;
	}
}

// 142655E70
// The longest of the first 64 aliases, with half a second to spare for streamed
// assets and a quarter second for those already in memory.
int SND_GetPlaybackTime(const char *name)
{
	const unsigned int id = SND_HashName(name);
	if (!id)
		return -1;
	const SndAliasList *list = SND_BankAliasLookup(id);
	if (!list)
		return -1;

	int longest = -1;
	const unsigned int count = list->count < 64 ? list->count : 64;
	for (unsigned int i = 0; i < count; ++i)
	{
		if (!i && !list->head)
			continue;
		const SndAlias &alias = list->head[i];
		if (!alias.assetId)
			return 0;

		const SndAssetBankEntry *entry = nullptr;
		const void *data = nullptr;
		int file;
		int extra;
		if (SND_AssetBankFindEntry(alias.assetId, &entry, &file))
			extra = 500;
		else if (SND_AssetBankFindLoaded(alias.assetId, &entry, &data))
			extra = 250;
		else
			continue;

		const int duration = (int)(entry->frameCount * 1000ull / SND_AssetBankGetFrameRate(entry)) + extra;
		if (duration > longest)
			longest = duration;
	}
	return longest;
}

// 142655E10
const SndAliasList *SND_FindAlias(const char *name)
{
	if (!g_snd.init || !name || !*name)
		return nullptr;
	const unsigned int id = SND_HashName(name);
	if (!g_snd.init || !id)
		return nullptr;
	const SndAliasList *list = SND_BankAliasLookup(id);
	return list && list->count ? list : nullptr;
}

// 1426575F0
bool SND_HasLoadingBanks()
{
	return g_snd.init && !g_snd.bankUpdateStatus;
}

// 142655D70
const SndAliasList *SND_BankAliasLookupCache(unsigned int id)
{
	if (!id)
		return nullptr;

	const unsigned int key = id & 0xFFF;
	SndAliasCacheEntry &entry = g_sb.aliasCache[key];
	if (entry.id == id)
	{
		++g_sb.hit;
		return entry.list;
	}
	if (entry.id)
		++g_sb.collision;
	++g_sb.miss;
	if (g_sb.missingAliasCache[key] == id)
		return nullptr;

	const SndAliasList *list = SND_BankAliasLookup(id);
	if (list)
	{
		entry.list = list;
		entry.id = id;
	}
	else
		g_sb.missingAliasCache[key] = id;
	return list;
}

static const SndAssetBankEntry *FindEntry(unsigned int id, const SndAssetBankEntry *entries, unsigned int count)
{
	int low = 0;
	int high = (int)(count - 1);
	while (low <= high)
	{
		const int middle = (int)((unsigned int)low + high) / 2;
		if (entries[middle].id == id)
			return &entries[middle];
		if (entries[middle].id < id)
			low = middle + 1;
		else
			high = middle - 1;
	}
	return nullptr;
}

// 142655310
bool SND_AssetInUse(unsigned int assetId, const SndBankLoad *load)
{
	if (!assetId)
		return false;
	return FindEntry(assetId, load->streamAssetBank.entries, load->streamAssetBank.entryCount)
	    || FindEntry(assetId, load->loadAssetBank.entries, load->loadAssetBank.entryCount);
}

// 142654BE0
bool SND_AssetBankFindEntry(unsigned int id, const SndAssetBankEntry **entry, int *file)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_SOUND_BANK, SCOPED_CRITSECT_NORMAL);
	bool found = false;
	for (const SndBankLoad &load : g_sb.loads)
	{
		const SndAssetBankLoad &bank = load.streamAssetBank;
		if (!load.bank || !bank.indicesLoaded)
			continue;
		const SndAssetBankEntry *match = FindEntry(id, bank.entries, bank.entryCount);
		if (match)
		{
			*entry = match;
			if (file)
				*file = bank.file;
			found = true;
			break;
		}
	}
	ScopedCriticalSection_Destruct(&lock);
	return found;
}

// 142654DC0
bool SND_AssetBankFindLoaded(unsigned int id, const SndAssetBankEntry **entry, const void **data)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_SOUND_BANK, SCOPED_CRITSECT_NORMAL);
	bool found = false;
	for (const SndBankLoad &load : g_sb.loads)
	{
		if (!load.bank || load.state != SND_BANK_LOADED)
			continue;
		const SndAssetBankEntry *match = FindEntry(id, load.loadedEntries, load.loadedEntryCount);
		if (match)
		{
			*entry = match;
			if (data)
				*data = load.loadedData + match->offset;
			found = true;
			break;
		}
	}
	ScopedCriticalSection_Destruct(&lock);
	return found;
}

// 142655BB0
const SndAliasList *SND_BankAliasLookup(unsigned int id)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_SOUND_BANK, SCOPED_CRITSECT_NORMAL);
	const SndAliasList *result = nullptr;
	for (const SndBankLoad &load : g_sb.loads)
	{
		const SndBank *bank = load.bank;
		if (!bank || load.inactive || !bank->aliasCount)
			continue;
		unsigned int slot = id % bank->aliasCount;
		while (slot != 0xFFFF)
		{
			const SndAliasIndex &index = bank->aliasIndex[slot];
			const SndAliasList *list = &bank->aliases[index.value];
			if (list->id == id)
			{
				// Only streamed aliases are usable before the bank has finished loading.
				if (load.state == SND_BANK_LOADED || (list->head->flags & 0x3000) == 0x2000)
					result = list;
				break;
			}
			slot = index.next;
		}
		if (result)
			break;
	}
	ScopedCriticalSection_Destruct(&lock);
	return result;
}

// 142655FB0
SndReverb *SND_GetReverb(unsigned int id)
{
	return FindBankRow(id, &SndBank::reverbs, &SndBank::reverbCount, true);
}

// 142656140
SndDuck *SND_GetDuckById(unsigned int id)
{
	return FindBankRow(id, &SndBank::ducks, &SndBank::duckCount, true);
}

static void SND_BankGlobalsTest()
{
	if (g_sb.magic != 0x12233445)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "SOUND: sound bank globals overwritten\n");
}

// 142656C20
bool SND_HeaderCheck(SndBank *bank, const SndAssetBankLoad *assetBank)
{
	SND_BankGlobalsTest();
	if (!assetBank->filename[0])
		return true;
	const long long size = (unsigned int)assetBank->file < 128 ? unk_148E4C8B0[assetBank->file].size : 0;
	if (assetBank->magic != 0x23585532 || assetBank->version != 15 || assetBank->entrySize != sizeof(SndAssetBankEntry)
	    || (size && (assetBank->fileSize != size || assetBank->checksumOffset > size
	        || (assetBank->headerEntryCount && (!assetBank->entriesOffset || assetBank->entriesOffset > size)))))
	{
		Com_PrintWarning(8, 28, "SOUND ERROR: invalid header %s\n", assetBank->filename);
		return false;
	}
	SND_BankGlobalsTest();
	return true;
}

// 142656F70
bool SND_TocCheck(SndBank *bank, SndAssetBankLoad *assetBank)
{
	if (!assetBank->filename[0])
		return true;
	for (unsigned int i = 0; i < assetBank->entryCount; ++i)
	{
		const SndAssetBankEntry &entry = assetBank->entries[i];
		if (entry.size >= assetBank->fileSize || (long long)entry.offset >= assetBank->fileSize)
		{
			Com_PrintWarning(8, 28, "SOUND ERROR: invalid entry in sound bank %s\n", assetBank->filename);
			return false;
		}
	}
	qsort(assetBank->entries, assetBank->entryCount, sizeof(SndAssetBankEntry), SND_EntryCompare);
	assetBank->indicesLoaded = 1;
	SND_BankGlobalsTest();
	return true;
}

// 142656730
void SND_BankReadCallback(int request, int status, long long bytesRead, void *context)
{
	SndBankLoad *load = (SndBankLoad *)context;
	switch (status)
	{
	case 7:
	case 8:
		--load->pendingReads;
		break;
	case 1:
	case 2:
	case 3:
	case 4:
	case 6:
		Com_PrintWarning(8, 28, "ERROR: sound read failed\n");
		load->ioError = 1;
		break;
	}
	if (load && !load->pendingReads)
		load->pendingIo = 0;
	SND_BankGlobalsTest();
}

bool Stream_AddRequest(int file, long long offset, unsigned long long size, void *data, int ms, int priority,
                       void (*callback)(int, int, long long, void *), void *context, int *request);

// 1426567F0
void SND_StreamRead(SndBankLoad *load, int file, long long offset, long long size, void *data)
{
	load->pendingIo = 1;
	load->ioError = 0;
	const long long chunk = 64 * 1024 * 1024;
	for (long long done = 0; done < size; done += chunk)
	{
		const long long bytes = size - done < chunk ? size - done : chunk;
		++load->pendingReads;
		Stream_AddRequest(file, offset + done, bytes, (char *)data + done, 1000, 1, SND_BankReadCallback, load, &load->streamRequestId);
	}
	SND_BankGlobalsTest();
}

extern SndCommandQueue unk_14358CE00;
void Stream_CloseFile(int file);

// 142656D10
void SND_BankLoadError(SndBankLoad *load)
{
	SND_BankGlobalsTest();
	load->state = SND_BANK_ERROR;
	if (g_sb.sequentialReadInProgress == load)
		g_sb.sequentialReadInProgress = nullptr;
	if (load->streamAssetBank.file != -1)
		Stream_CloseFile(load->streamAssetBank.file);
	if (load->loadAssetBank.file != -1)
		Stream_CloseFile(load->loadAssetBank.file);
	load->loadAssetBank.file = load->streamAssetBank.file = -1;
	load->streamAssetBank.indicesLoaded = load->loadAssetBank.indicesLoaded = 0;
	SND_QueueAdd(&unk_14358CE00, 0x3A, 0, nullptr);
	const SndBank *bank = load->bank;
	Com_Error_("", 0, ERR_SERVERDISCONNECT,
	           "ERROR: sound bank - name: %s, zone: %s, game lang: %s, sound lang: %s failed to load\n",
	           bank->name, bank->zone, bank->gameLanguage, bank->soundLanguage);
}

const char *va(const char *format, ...);
void *SD_Alloc(const char *name, unsigned int size, unsigned int alignment);

// 142656E10
bool SND_StartTocRead(SndBankLoad *load, SndAssetBankLoad *assetBank)
{
	SND_BankGlobalsTest();
	assetBank->entries = nullptr;
	assetBank->entryCount = 0;
	if (!assetBank->filename[0] || !assetBank->headerEntryCount)
		return false;

	const unsigned int bytes = assetBank->headerEntryCount * assetBank->entrySize;
	const unsigned int aligned = (bytes + 0x7FF) & ~0x7FFu;
	assetBank->entries = (SndAssetBankEntry *)SD_Alloc(va("entries %s", assetBank->filename), aligned, 0x800);
	assetBank->entryCount = assetBank->headerEntryCount;
	if (!assetBank->entries)
	{
		SND_BankLoadError(load);
		Com_PrintWarning(8, 28, "SOUND ERROR: unable to allocate sound bank entries for %s\n", assetBank->filename);
		return false;
	}

	Com_PrintWarning(9, 28, "SOUND entry alloc %s %d\n", assetBank->filename, assetBank->entryCount);
	assetBank->indicesAllocated = 1;
	SND_StreamRead(load, assetBank->file, assetBank->entriesOffset, aligned, assetBank->entries);
	SND_BankGlobalsTest();
	return true;
}

// 142657040
void SND_EnqueueLoadedAssets(SndBankLoad *load)
{
	SND_BankGlobalsTest();
	load->loadedAssetCount = 0;
	load->loadedEntryCount = load->loadAssetBank.headerEntryCount;
	load->loadedDataSize = 0;
	unsigned long long end = 0;
	if (!load->loadedEntryCount)
	{
		load->loadedEntries = nullptr;
		load->loadedData = nullptr;
	}
	else
	{
		// The Store code's start offset stays zero: 1426570D3 stores the comparison
		// result, not the lesser offset. The whole prefix is read and offsets stay absolute.
		for (unsigned int i = 0; i < load->loadedEntryCount; ++i)
		{
			const SndAssetBankEntry &entry = load->loadAssetBank.entries[i];
			if (end < entry.offset + entry.size)
				end = entry.offset + entry.size;
		}
		load->loadedDataSize = (unsigned int)end;

		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_SOUND_BANK, SCOPED_CRITSECT_NORMAL);
		const char *name = load->loadAssetBank.filename;
		const unsigned int bytes = load->loadedEntryCount * sizeof(SndAssetBankEntry);
		load->loadedEntries = (SndAssetBankEntry *)SD_Alloc(va("loads   %s", name), bytes, 0x100);
		load->loadedData = (char *)SD_Alloc(va("loaded  %s", name), load->loadedDataSize, 0x1000);
		Com_PrintWarning(9, 28, "SOUND loaded alloc %s %p %p\n", name, load->loadedEntries, load->loadedData);
		ScopedCriticalSection_Destruct(&lock);
	}
	if (load->loadedEntryCount)
		memcpy(load->loadedEntries, load->loadAssetBank.entries, load->loadedEntryCount * sizeof(SndAssetBankEntry));
	load->queuedAssetCount = load->loadedEntryCount;
	if (end)
		SND_StreamRead(load, load->loadAssetBank.file, 0, end, load->loadedData);
	qsort(load->loadedEntries, load->loadedEntryCount, sizeof(SndAssetBankEntry), SND_EntryCompare);
	SND_BankGlobalsTest();
}

// 142657300
// Only one load at a time uses the shared header buffer. After both tables are
// consumed a later bank can start while this one waits for its asset data.
void SND_BankLoadUpdateState(SndBankLoad *load)
{
	if (load->state == SND_BANK_LOADED || load->state == SND_BANK_ERROR)
		return;
	if (load->ioError)
	{
		SND_BankLoadError(load);
		return;
	}

	switch (load->state)
	{
	case SND_BANK_NEW:
		if (g_sb.sequentialReadInProgress)
			break;
		g_sb.sequentialReadInProgress = load;
		load->streamAssetBank.file = load->loadAssetBank.file = -1;
		load->streamAssetBank.indicesLoaded = load->loadAssetBank.indicesLoaded = 0;
		load->streamAssetBank.indicesAllocated = load->loadAssetBank.indicesAllocated = 0;
		SND_StartHeaderRead(true, &load->streamAssetBank, load);
		load->state = SND_BANK_STREAM_HEADER;
		break;
	case SND_BANK_STREAM_HEADER:
	case SND_BANK_LOAD_HEADER:
	{
		if (load->pendingIo)
			break;
		const bool streamed = load->state == SND_BANK_STREAM_HEADER;
		SndAssetBankLoad *asset = streamed ? &load->streamAssetBank : &load->loadAssetBank;
		memcpy(asset, g_sb.header, sizeof(g_sb.header));
		memset(g_sb.header, 0, sizeof(g_sb.header));
		if (!SND_HeaderCheck(load->bank, asset))
		{
			SND_BankLoadError(load);
			if (!streamed)
				g_sb.sequentialReadInProgress = nullptr;
			break;
		}
		SND_StartTocRead(load, asset);
		if (load->state != SND_BANK_ERROR)
			load->state = streamed ? SND_BANK_STREAM_TOC : SND_BANK_LOAD_TOC;
		break;
	}
	case SND_BANK_STREAM_TOC:
		if (load->pendingIo)
			break;
		if (!SND_TocCheck(load->bank, &load->streamAssetBank))
		{
			SND_BankLoadError(load);
			g_sb.sequentialReadInProgress = nullptr;
			break;
		}
		SND_StartHeaderRead(false, &load->loadAssetBank, load);
		load->state = SND_BANK_LOAD_HEADER;
		break;
	case SND_BANK_LOAD_TOC:
		if (load->pendingIo)
			break;
		g_sb.sequentialReadInProgress = nullptr;
		if (SND_TocCheck(load->bank, &load->loadAssetBank))
			load->state = SND_BANK_ENQUEUE;
		else
			SND_BankLoadError(load);
		break;
	case SND_BANK_ENQUEUE:
		if (!g_sb.loadGate)
		{
			SND_EnqueueLoadedAssets(load);
			load->state = SND_BANK_WAIT;
		}
		break;
	case SND_BANK_WAIT:
		if (!load->pendingIo)
		{
			load->state = SND_BANK_LOADED;
			load->loadedAssetCount = load->loadAssetBank.headerEntryCount;
			SND_QueueAdd(&unk_14358CE00, 0x3A, 0, nullptr);
			memset((char *)&g_sb + 0x50, 0, 0x14010);  // both alias caches and their counters
		}
		break;
	}
}
