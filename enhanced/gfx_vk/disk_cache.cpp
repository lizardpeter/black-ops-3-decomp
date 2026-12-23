// The renderer's files on disk (disk_cache.h).
//
// Shaders: a file that only grows. After a header comes one record per shader: a head with its key, sizes and two checksums,
// then the packed shader (spirv_pack.h). Being cut off in the middle of a write leaves an unfinished record at the end, which
// the next start cuts away. Which shaders are there is read from the heads once, at the start; a shader itself when asked for.
//
// Pipelines: one block of the driver's, written under another name and then renamed over the old file.
//
// Everything read is checked before use: sizes against the file's and against limits, heads and contents against their
// checksums. A shader's is over the words handed to the driver, so it also covers the unpacking.
//
// Threads: whoever loads shaders (the fastfile loader) only looks up, reads and hands over. A thread of this file's own packs
// and writes, and saves the pipelines.
#include <stddef.h>
#include <string.h>

#include "disk_cache.h"
#include "spirv_pack.h"
#include "vk_platform.h"

static const char SHADER_FILE[] = "vulkan_shaders.bin";
static const char PIPELINE_FILE[] = "vulkan_pipelines.bin";
static const char PIPELINE_FILE_NEW[] = "vulkan_pipelines.new";

enum : u32
{
	SHADER_FORMAT = 1,             // of the file: raise it when the records or the packing change
	PIPELINE_FORMAT = 1,
	RECORD_MARK = 0x44525653,
	SCAN_BYTES = 256 << 10,        // read at once while looking through the heads
	MAX_RECORDS = 1 << 18,
	MAX_WAITING = 256 << 20,       // bytes of new shaders waiting to be written; more are not kept this time
	MANY_WAITING = 8 << 20,        // it wakes the thread, which looks by itself every WAKE_MS
	WAKE_MS = 2000,
	SAVE_MS = 60 * 1000,           // between two saves of the pipelines, when none is being made
	SAVE_BUSY_MS = 5 * SAVE_MS,    // and when they keep coming
	SAVE_TRIES = 3,
};
static const u64 MAX_SHADER_FILE = 1ull << 30;     // when it is full, no more are added
static const u64 MAX_PIPELINE_BYTES = 512ull << 20;

struct ShaderFileHeader
{
	char magic[8];
	u32 format, converter;
	u64 checksum;
};

struct ShaderRecord
{
	u32 mark;
	u32 storedSize;                // of what follows: two bytes per binding, then the packed words
	u8 hash[16];
	u64 bytecodeChecksum;
	u32 bytecodeLength;
	u32 stage, wordCount, bindingCount;
	u32 inputs, integerInputs, outputs, integerOutputs;
	u64 contentChecksum;           // of the above, the bindings and the words
	u64 checksum;                  // of all the above
};
static_assert(sizeof(ShaderRecord) == 80, "no padding: it is written as it is");

struct PipelineFileHeader
{
	char magic[8];
	u32 format, driverVersion;
	u64 size;
	u64 contentChecksum;
	u64 checksum;                  // of all the above
};

struct KnownShader
{
	ShaderRecord record;
	u64 at;                        // of its contents in the file; 0 when they turned out to be damaged
};

struct WaitingShader
{
	WaitingShader *next;
	GfxVkShaderKey key;
	DxbcShader shader;
};

struct DiskCache
{
	volatile char lock;            // over what follows, up to the blank line; never held while a file is used
	bool open;
	u32 reading;                   // threads using `file`
	KnownShader *known;
	u32 knownCount, knownCapacity;
	u32 *slots;                    // index + 1 into `known`, by the bytecode's checksum
	u32 slotCount;                 // a power of two
	WaitingShader *firstWaiting, **lastWaiting;
	u64 waitingBytes;
	bool writable;
	GfxVkDiskCacheCounts counts;

	GfxVkFile *file;               // for reading
	GfxVkThread *thread;
	GfxVkSignal *wake;
	volatile bool stop;

	// the thread's own once it runs
	GfxVkFile *out;                // null when another copy of the game has it, or the folder can't be written
	u64 end;                       // of the good records
	u8 *work;
	u64 workSize;
	u64 savedChecksum;             // of the pipelines on disk
	u32 savedMade, seenMade;       // gfxVk.pipelinesMade when they were saved, and at the last look
	u32 savedAt;
	u32 failedSaves;
};
static DiskCache s_cache;

static void Lock()
{
	while (__atomic_test_and_set(&s_cache.lock, __ATOMIC_ACQUIRE))
		;
}

static void Unlock()
{
	__atomic_clear(&s_cache.lock, __ATOMIC_RELEASE);
}

template <typename T>
static u64 HeadChecksum(const T *head, u32 version)
{
	return Spirv_Checksum(head, sizeof(T) - sizeof(u64), version);
}

// Records carry the versions in their checksums, so what an older version left behind the end is never taken for ours.
static const u32 SHADER_VERSION = SHADER_FORMAT << 16 | DXBC_CONVERTER_VERSION;

static void Report(const char *what, u64 number, const char *more, u64 second)
{
	char text[160], *out = text;
	auto words = [&out](const char *from) { while (*from) *out++ = *from++; };
	auto digits = [&out](u64 value)
	{
		char reversed[20];
		int count = 0;
		do
			reversed[count++] = (char)('0' + value % 10);
		while (value /= 10);
		while (count)
			*out++ = reversed[--count];
	};
	words("gfx_vk cache: ");
	words(what);
	digits(number);
	words(more);
	digits(second);
	*out = 0;
	GfxVkPlatform_Log(text);
}

// ---- which shaders are there -----------------------------------------------------------------------------------
GfxVkShaderKey GfxVkDiskCache_Key(const void *bytecode, u32 length)
{
	GfxVkShaderKey key = {};
	if (length >= 20)
		memcpy(key.hash, (const u8 *)bytecode + 4, sizeof(key.hash));
	key.checksum = Spirv_Checksum(bytecode, length, 0);
	key.length = length;
	return key;
}

static bool Matches(const ShaderRecord *record, const GfxVkShaderKey *key)
{
	return record->bytecodeChecksum == key->checksum && record->bytecodeLength == key->length
		&& !memcmp(record->hash, key->hash, sizeof(key->hash));
}

// The slot of a shader, or the empty one where it would go.
static u32 *FindSlot(const GfxVkShaderKey *key)
{
	u32 slot = (u32)(key->checksum >> 32) & (s_cache.slotCount - 1);
	while (s_cache.slots[slot] && !Matches(&s_cache.known[s_cache.slots[slot] - 1].record, key))
		slot = (slot + 1) & (s_cache.slotCount - 1);
	return &s_cache.slots[slot];
}

static GfxVkShaderKey KeyOf(const ShaderRecord *record)
{
	GfxVkShaderKey key;
	memcpy(key.hash, record->hash, sizeof(key.hash));
	key.checksum = record->bytecodeChecksum;
	key.length = record->bytecodeLength;
	return key;
}

static bool AddKnown(const ShaderRecord *record, u64 at)
{
	if (s_cache.knownCount == s_cache.knownCapacity)
	{
		const u32 capacity = s_cache.knownCapacity ? s_cache.knownCapacity * 2 : 2048;
		KnownShader *known = (KnownShader *)GfxVkPlatform_Realloc(s_cache.known, (u64)capacity * sizeof(KnownShader));
		if (!known)
			return false;
		s_cache.known = known;
		u32 *slots = (u32 *)GfxVkPlatform_Alloc((u64)capacity * 2 * sizeof(u32));
		if (!slots)
			return false;
		GfxVkPlatform_Free(s_cache.slots);
		s_cache.slots = slots;
		s_cache.slotCount = capacity * 2;
		s_cache.knownCapacity = capacity;
		for (u32 i = 0; i < s_cache.knownCount; i++)
		{
			const GfxVkShaderKey key = KeyOf(&known[i].record);
			*FindSlot(&key) = i + 1;
		}
	}
	const GfxVkShaderKey key = KeyOf(record);
	u32 *slot = FindSlot(&key);
	if (!*slot)
		*slot = ++s_cache.knownCount;
	s_cache.known[*slot - 1] = {*record, at};  // a later one was written because the earlier one was damaged
	return true;
}

static u64 ContentChecksum(const ShaderRecord *record, const u8 *bindings, const u32 *words)
{
	const u64 head = Spirv_Checksum(record, offsetof(ShaderRecord, contentChecksum), 0);
	return Spirv_Checksum(words, (u64)record->wordCount * 4, Spirv_Checksum(bindings, record->bindingCount * 2, head));
}

static bool GoodRecord(const ShaderRecord *record)
{
	return record->mark == RECORD_MARK && record->checksum == HeadChecksum(record, SHADER_VERSION)
		&& record->stage < GFXVK_STAGES && record->bindingCount <= GFXVK_BINDINGS && record->wordCount
		&& record->wordCount <= SPIRV_PACK_WORDS && record->storedSize > record->bindingCount * 2
		&& record->storedSize <= record->bindingCount * 2 + Spirv_PackBound(record->wordCount);
}

// Reads the heads and sets `end` to where the good records end. False when the file isn't one of this version.
static bool ReadHeads()
{
	u64 size;
	ShaderFileHeader header;
	if (!GfxVkPlatform_FileSize(s_cache.file, &size) || size < sizeof(header)
		|| !GfxVkPlatform_ReadFile(s_cache.file, 0, &header, sizeof(header)) || memcmp(header.magic, "T7SPIRV", 8)
		|| header.format != SHADER_FORMAT || header.converter != DXBC_CONVERTER_VERSION
		|| header.checksum != HeadChecksum(&header, SHADER_VERSION))
		return false;
	s_cache.end = sizeof(header);
	u8 *part = (u8 *)GfxVkPlatform_Alloc(SCAN_BYTES);
	if (!part)
		return true;
	// Heads are close together, so the file is read in large pieces and not in thousands of small ones.
	u64 partAt = 0;
	u32 partSize = 0;
	while (s_cache.knownCount < MAX_RECORDS && size - s_cache.end >= sizeof(ShaderRecord))
	{
		if (s_cache.end < partAt || s_cache.end + sizeof(ShaderRecord) > partAt + partSize)
		{
			partAt = s_cache.end;
			partSize = size - partAt < SCAN_BYTES ? (u32)(size - partAt) : (u32)SCAN_BYTES;
			if (!GfxVkPlatform_ReadFile(s_cache.file, partAt, part, partSize))
				break;
		}
		ShaderRecord record;
		memcpy(&record, part + (s_cache.end - partAt), sizeof(record));
		const u64 contents = s_cache.end + sizeof(record);
		if (!GoodRecord(&record) || record.storedSize > size - contents || !AddKnown(&record, contents))
			break;
		s_cache.end = contents + record.storedSize;
	}
	GfxVkPlatform_Free(part);
	return true;
}

static void OpenShaders()
{
	// First the right to write, so that nobody else changes the file between looking through it and adding to it.
	s_cache.out = GfxVkPlatform_OpenFile(SHADER_FILE, GFXVK_FILE_CHANGE);
	s_cache.file = GfxVkPlatform_OpenFile(SHADER_FILE, GFXVK_FILE_READ);
	const bool good = s_cache.file && ReadHeads();
	if (s_cache.out)
	{
		bool ready = true;
		if (!good)
		{
			ShaderFileHeader header = {{'T', '7', 'S', 'P', 'I', 'R', 'V', 0}, SHADER_FORMAT, DXBC_CONVERTER_VERSION, 0};
			header.checksum = HeadChecksum(&header, SHADER_VERSION);
			ready = GfxVkPlatform_WriteFile(s_cache.out, 0, &header, sizeof(header));
			s_cache.end = sizeof(header);
		}
		if (!ready || !GfxVkPlatform_CutFile(s_cache.out, s_cache.end))
		{
			GfxVkPlatform_CloseFile(s_cache.out);
			s_cache.out = nullptr;
		}
	}
	s_cache.counts.shadersKnown = s_cache.knownCount;
}

// ---- one shader ------------------------------------------------------------------------------------------------
static bool ReadShader(const ShaderRecord *record, u64 at, DxbcShader *out)
{
	u8 *stored = (u8 *)GfxVkPlatform_Realloc(nullptr, record->storedSize);
	u32 *words = (u32 *)GfxVkPlatform_Realloc(nullptr, (u64)record->wordCount * 4);  // not cleared first: it is filled
	const u32 bindingBytes = record->bindingCount * 2;
	bool ok = stored && words && GfxVkPlatform_ReadFile(s_cache.file, at, stored, record->storedSize)
		&& Spirv_Unpack(stored + bindingBytes, record->storedSize - bindingBytes, words, record->wordCount)
		&& ContentChecksum(record, stored, words) == record->contentChecksum;
	if (ok)
	{
		memset(out, 0, sizeof(*out));
		out->stage = (GfxVkStage)record->stage;
		out->spirv = words;
		out->wordCount = record->wordCount;
		out->bindingCount = record->bindingCount;
		for (u32 i = 0; i < record->bindingCount; i++)
			out->bindings[i] = {stored[i * 2], (VkDescriptorType)stored[i * 2 + 1]};
		out->inputs = record->inputs;
		out->integerInputs = record->integerInputs;
		out->outputs = record->outputs;
		out->integerOutputs = record->integerOutputs;
	}
	else
		GfxVkPlatform_Free(words);
	GfxVkPlatform_Free(stored);
	return ok;
}

bool GfxVkDiskCache_LoadShader(const GfxVkShaderKey *key, DxbcShader *out)
{
	Lock();
	const u32 index = s_cache.open && s_cache.slotCount ? *FindSlot(key) : 0;
	if (!index || !s_cache.known[index - 1].at)
	{
		Unlock();
		return false;
	}
	const KnownShader known = s_cache.known[index - 1];
	s_cache.reading++;
	Unlock();
	const bool ok = ReadShader(&known.record, known.at, out);
	Lock();
	s_cache.reading--;
	if (ok)
		s_cache.counts.shadersLoaded++;
	else
	{
		s_cache.counts.shadersDamaged++;
		s_cache.known[index - 1].at = 0;  // converted again, and written again behind the others
	}
	Unlock();
	return ok;
}

void GfxVkDiskCache_KeepShader(const GfxVkShaderKey *key, DxbcShader *shader)
{
	const u64 bytes = (u64)shader->wordCount * 4;
	WaitingShader *waiting = (WaitingShader *)GfxVkPlatform_Alloc(sizeof(WaitingShader));
	if (waiting)
	{
		waiting->key = *key;
		waiting->shader = *shader;
	}
	bool taken = false, many = false;
	Lock();
	if (waiting && s_cache.open && s_cache.writable && s_cache.waitingBytes + bytes <= MAX_WAITING)
	{
		*s_cache.lastWaiting = waiting;
		s_cache.lastWaiting = &waiting->next;
		many = s_cache.waitingBytes < MANY_WAITING && s_cache.waitingBytes + bytes >= MANY_WAITING;
		s_cache.waitingBytes += bytes;
		taken = true;
	}
	else
		s_cache.counts.shadersDropped++;
	if (many)
		GfxVkPlatform_Signal(s_cache.wake);
	Unlock();
	if (!taken)
	{
		GfxVkPlatform_Free(waiting);
		GfxVkPlatform_Free(shader->spirv);
	}
	shader->spirv = nullptr;
}

static bool WriteShader(const WaitingShader *waiting)
{
	const DxbcShader *shader = &waiting->shader;
	const u64 room = sizeof(ShaderRecord) + shader->bindingCount * 2 + Spirv_PackBound(shader->wordCount);
	if (room > s_cache.workSize)
	{
		GfxVkPlatform_Free(s_cache.work);
		s_cache.work = (u8 *)GfxVkPlatform_Alloc(room);
		s_cache.workSize = s_cache.work ? room : 0;
	}
	if (!s_cache.work)
		return false;
	u8 *stored = s_cache.work + sizeof(ShaderRecord);
	const u32 bindingBytes = shader->bindingCount * 2;
	for (u32 i = 0; i < shader->bindingCount; i++)
	{
		if (shader->bindings[i].binding >= GFXVK_BINDINGS || (u32)shader->bindings[i].type > 255)
			return false;
		stored[i * 2] = (u8)shader->bindings[i].binding;
		stored[i * 2 + 1] = (u8)shader->bindings[i].type;
	}
	const u32 packed = Spirv_Pack(shader->spirv, shader->wordCount, stored + bindingBytes);
	if (!packed)
		return false;
	ShaderRecord record = {};
	record.mark = RECORD_MARK;
	record.storedSize = bindingBytes + packed;
	memcpy(record.hash, waiting->key.hash, sizeof(record.hash));
	record.bytecodeChecksum = waiting->key.checksum;
	record.bytecodeLength = waiting->key.length;
	record.stage = shader->stage;
	record.wordCount = shader->wordCount;
	record.bindingCount = shader->bindingCount;
	record.inputs = shader->inputs;
	record.integerInputs = shader->integerInputs;
	record.outputs = shader->outputs;
	record.integerOutputs = shader->integerOutputs;
	record.contentChecksum = ContentChecksum(&record, stored, shader->spirv);
	record.checksum = HeadChecksum(&record, SHADER_VERSION);
	memcpy(s_cache.work, &record, sizeof(record));
	const u32 size = (u32)sizeof(record) + record.storedSize;
	if (s_cache.end + size > MAX_SHADER_FILE)
		return false;
	if (!GfxVkPlatform_WriteFile(s_cache.out, s_cache.end, s_cache.work, size))
	{
		// a full disk, most likely: give back what was written of it, and leave it at that until the next start
		GfxVkPlatform_CutFile(s_cache.out, s_cache.end);
		GfxVkPlatform_CloseFile(s_cache.out);
		s_cache.out = nullptr;
		Lock();
		s_cache.writable = false;
		Unlock();
		return false;
	}
	s_cache.end += size;
	return true;
}

static void WriteWaiting()
{
	Lock();
	WaitingShader *next = s_cache.firstWaiting;
	s_cache.firstWaiting = nullptr;
	s_cache.lastWaiting = &s_cache.firstWaiting;
	Unlock();
	while (WaitingShader *waiting = next)
	{
		next = waiting->next;
		const bool ok = s_cache.out && WriteShader(waiting);
		Lock();
		s_cache.waitingBytes -= (u64)waiting->shader.wordCount * 4;
		if (ok)
			s_cache.counts.shadersWritten++;
		else
			s_cache.counts.shadersDropped++;
		Unlock();
		GfxVkPlatform_Free(waiting->shader.spirv);
		GfxVkPlatform_Free(waiting);
	}
}

// ---- pipelines -------------------------------------------------------------------------------------------------
// Whether a driver's data is for this driver and GPU. Drivers check it too, but not all of them well.
static bool ForThisGpu(const void *data, u64 size)
{
	VkPipelineCacheHeaderVersionOne header;
	if (size < sizeof(header))
		return false;
	memcpy(&header, data, sizeof(header));
	const VkPhysicalDeviceProperties *gpu = &gfxVk.properties;
	return header.headerSize >= sizeof(header) && header.headerSize <= size
		&& header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE && header.vendorID == gpu->vendorID
		&& header.deviceID == gpu->deviceID && !memcmp(header.pipelineCacheUUID, gpu->pipelineCacheUUID, VK_UUID_SIZE);
}

static void *ReadPipelines(u64 *size)
{
	GfxVkFile *file = GfxVkPlatform_OpenFile(PIPELINE_FILE, GFXVK_FILE_READ);
	if (!file)
		return nullptr;
	PipelineFileHeader header;
	u64 fileSize;
	void *data = nullptr;
	if (GfxVkPlatform_FileSize(file, &fileSize) && fileSize > sizeof(header)
		&& GfxVkPlatform_ReadFile(file, 0, &header, sizeof(header)) && !memcmp(header.magic, "T7PIPES", 8)
		&& header.format == PIPELINE_FORMAT && header.driverVersion == gfxVk.properties.driverVersion
		&& header.checksum == HeadChecksum(&header, PIPELINE_FORMAT) && header.size <= MAX_PIPELINE_BYTES
		&& header.size == fileSize - sizeof(header))
		data = GfxVkPlatform_Alloc(header.size);
	if (data && !(GfxVkPlatform_ReadFile(file, sizeof(header), data, (u32)header.size)
		&& Spirv_Checksum(data, header.size, 0) == header.contentChecksum && ForThisGpu(data, header.size)))
	{
		GfxVkPlatform_Free(data);
		data = nullptr;
	}
	GfxVkPlatform_CloseFile(file);
	if (data)
	{
		*size = header.size;
		s_cache.savedChecksum = header.contentChecksum;
	}
	return data;
}

static void OpenPipelines()
{
	u64 size = 0;
	void *data = ReadPipelines(&size);
	VkPipelineCacheCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
	info.initialDataSize = (size_t)size;
	info.pInitialData = data;
	VkResult result = vk.CreatePipelineCache(gfxVk.device, &info, nullptr, &gfxVk.pipelineCache);
	if (result != VK_SUCCESS && data)
	{
		size = 0;
		info.initialDataSize = 0;
		info.pInitialData = nullptr;
		result = vk.CreatePipelineCache(gfxVk.device, &info, nullptr, &gfxVk.pipelineCache);
	}
	if (result != VK_SUCCESS)
		gfxVk.pipelineCache = VK_NULL_HANDLE;  // pipelines are made without one
	GfxVkPlatform_Free(data);
	s_cache.counts.pipelineBytesLoaded = size;
}

static bool WritePipelines(const PipelineFileHeader *header, const void *data)
{
	GfxVkFile *file = GfxVkPlatform_OpenFile(PIPELINE_FILE_NEW, GFXVK_FILE_REPLACE);
	if (!file)
		return false;  // another copy of the game is at it, too
	const bool ok = GfxVkPlatform_WriteFile(file, 0, header, sizeof(*header))
		&& GfxVkPlatform_WriteFile(file, sizeof(*header), data, (u32)header->size) && GfxVkPlatform_FlushFile(file);
	GfxVkPlatform_CloseFile(file);
	if (ok && GfxVkPlatform_RenameFile(PIPELINE_FILE_NEW, PIPELINE_FILE))
		return true;
	GfxVkPlatform_DeleteFile(PIPELINE_FILE_NEW);
	return false;
}

static void SavePipelines()
{
	const u32 made = __atomic_load_n(&gfxVk.pipelinesMade, __ATOMIC_ACQUIRE);
	void *data = nullptr;
	size_t size = 0;
	VkResult result = VK_INCOMPLETE;
	// it may grow between the two questions
	for (u32 attempt = 0; attempt < 4 && result == VK_INCOMPLETE; attempt++)
	{
		GfxVkPlatform_Free(data);
		data = nullptr;
		if (vk.GetPipelineCacheData(gfxVk.device, gfxVk.pipelineCache, &size, nullptr) != VK_SUCCESS || size > MAX_PIPELINE_BYTES)
			break;
		data = GfxVkPlatform_Alloc(size + 1);
		if (!data)
			break;
		result = vk.GetPipelineCacheData(gfxVk.device, gfxVk.pipelineCache, &size, data);
	}
	bool ok = result == VK_SUCCESS;
	// a driver that keeps its pipelines elsewhere (Mesa's software one) gives a header and nothing after it
	if (ok && size > sizeof(VkPipelineCacheHeaderVersionOne) && ForThisGpu(data, size))
	{
		PipelineFileHeader header = {{'T', '7', 'P', 'I', 'P', 'E', 'S', 0}, PIPELINE_FORMAT, gfxVk.properties.driverVersion,
			size, Spirv_Checksum(data, size, 0), 0};
		header.checksum = HeadChecksum(&header, PIPELINE_FORMAT);
		if (header.contentChecksum != s_cache.savedChecksum)
		{
			ok = WritePipelines(&header, data);
			if (ok)
			{
				s_cache.savedChecksum = header.contentChecksum;
				Lock();
				s_cache.counts.pipelineBytesWritten = size;
				s_cache.counts.pipelineSaves++;
				Unlock();
				Report("saved the driver's pipelines, bytes ", size, ", of pipelines made ", made);
			}
		}
	}
	GfxVkPlatform_Free(data);
	s_cache.savedAt = GfxVkPlatform_Milliseconds();
	s_cache.failedSaves = ok ? 0 : s_cache.failedSaves + 1;
	if (ok)
		s_cache.savedMade = made;
}

static void SavePipelinesWhenDue(bool last)
{
	const u32 made = __atomic_load_n(&gfxVk.pipelinesMade, __ATOMIC_ACQUIRE);
	const bool quiet = made == s_cache.seenMade;
	s_cache.seenMade = made;
	if (!gfxVk.pipelineCache || made == s_cache.savedMade)
		return;
	// Asking the driver for its data may hold up a pipeline being made at that moment, so it waits until none is.
	const u32 passed = GfxVkPlatform_Milliseconds() - s_cache.savedAt;
	if (last || (s_cache.failedSaves < SAVE_TRIES && passed >= (quiet ? SAVE_MS : SAVE_BUSY_MS)))
		SavePipelines();
}

// ---- the thread, start and end ---------------------------------------------------------------------------------
static void Run()
{
	u32 reported = 0, reportedAt = GfxVkPlatform_Milliseconds();
	for (;;)
	{
		const bool stop = __atomic_load_n(&s_cache.stop, __ATOMIC_ACQUIRE);  // first: what came before it is written below
		WriteWaiting();
		SavePipelinesWhenDue(stop);
		const GfxVkDiskCacheCounts counts = GfxVkDiskCache_Counts();
		const u32 done = counts.shadersLoaded + counts.shadersWritten, now = GfxVkPlatform_Milliseconds();
		if (done != reported && (stop || now - reportedAt >= WAKE_MS))
		{
			Report("shaders loaded ", counts.shadersLoaded, ", written ", counts.shadersWritten);
			reported = done;
			reportedAt = now;
		}
		if (stop)
			return;
		GfxVkPlatform_Wait(s_cache.wake, WAKE_MS);
	}
}

GfxVkDiskCacheCounts GfxVkDiskCache_Counts()
{
	Lock();
	const GfxVkDiskCacheCounts counts = s_cache.counts;
	Unlock();
	return counts;
}

void GfxVkDiskCache_Open()
{
	memset(&s_cache, 0, sizeof(s_cache));
	s_cache.lastWaiting = &s_cache.firstWaiting;
	OpenShaders();
	OpenPipelines();
	Report("shaders ", s_cache.counts.shadersKnown, ", bytes of the driver's pipelines ", s_cache.counts.pipelineBytesLoaded);
	s_cache.savedAt = GfxVkPlatform_Milliseconds();
	s_cache.wake = GfxVkPlatform_CreateSignal();
	s_cache.thread = s_cache.wake ? GfxVkPlatform_StartThread(Run) : nullptr;
	Lock();
	s_cache.writable = s_cache.thread && s_cache.out;
	s_cache.open = true;
	Unlock();
}

void GfxVkDiskCache_Close()
{
	Lock();
	const bool open = s_cache.open;
	s_cache.open = false;  // nothing new is taken from here on
	Unlock();
	if (!open)
		return;
	if (s_cache.thread)
	{
		__atomic_store_n(&s_cache.stop, true, __ATOMIC_RELEASE);
		GfxVkPlatform_Signal(s_cache.wake);
		GfxVkPlatform_JoinThread(s_cache.thread);
	}
	for (;;)
	{
		Lock();
		const bool reading = s_cache.reading != 0;
		Unlock();
		if (!reading)
			break;
	}
	if (s_cache.wake)
		GfxVkPlatform_DestroySignal(s_cache.wake);
	if (s_cache.out)
		GfxVkPlatform_CloseFile(s_cache.out);
	if (s_cache.file)
		GfxVkPlatform_CloseFile(s_cache.file);
	if (gfxVk.pipelineCache)
		vk.DestroyPipelineCache(gfxVk.device, gfxVk.pipelineCache, nullptr);
	gfxVk.pipelineCache = VK_NULL_HANDLE;
	GfxVkPlatform_Free(s_cache.known);
	GfxVkPlatform_Free(s_cache.slots);
	GfxVkPlatform_Free(s_cache.work);
	s_cache.known = nullptr;
	s_cache.slots = nullptr;
	s_cache.work = nullptr;
	s_cache.slotCount = 0;
	const GfxVkDiskCacheCounts counts = GfxVkDiskCache_Counts();
	Report("closed, shaders written ", counts.shadersWritten, ", not written ", counts.shadersDropped);
}
