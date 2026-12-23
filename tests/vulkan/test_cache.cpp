// The renderer's files on disk (enhanced/gfx_vk/disk_cache.cpp, spirv_pack.cpp) against everything that can happen to a file,
// with a driver played by the test: only its pipeline cache functions are called. Run by test_cache.py.
//
//   test_cache <mode> <folder> [shaders.dxbc ...]
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>
#include <vector>

#include "disk_cache.cpp"          // with its insides, to make files that are wrong in a chosen way

extern const char *g_cacheFolder;
extern long long g_diskSpace;
extern int g_openFiles;
extern void (*g_onWrite)();
extern unsigned int g_clockAhead, g_longestWait;
GfxVkContext gfxVk;
typedef std::vector<u8> Bytes;

#define CHECK(what) \
	do { if (!(what)) { fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #what); exit(1); } } while (0)

static u32 s_random = 1;
static u32 Random(u32 below)
{
	s_random ^= s_random << 13, s_random ^= s_random >> 17, s_random ^= s_random << 5;
	return s_random % below;
}

// ---- files --------------------------------------------------------------------------------------------------------
static std::string s_folder;
static std::string At(const char *name)
{
	return s_folder + "/" + name;
}

static bool Exists(const char *name)
{
	struct stat about;
	return !stat(At(name).c_str(), &about);
}

static Bytes Read(const std::string &path)
{
	Bytes bytes;
	FILE *file = fopen(path.c_str(), "rb");
	CHECK(file);
	u8 part[65536];
	while (size_t count = fread(part, 1, sizeof(part), file))
		bytes.insert(bytes.end(), part, part + count);
	fclose(file);
	return bytes;
}

static void Write(const char *name, const Bytes &bytes)
{
	mkdir(s_folder.c_str(), 0755);
	FILE *file = fopen(At(name).c_str(), "wb");
	CHECK(file && (bytes.empty() || fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size()));
	fclose(file);
}

static void Clear()
{
	for (const char *name : {SHADER_FILE, PIPELINE_FILE, PIPELINE_FILE_NEW})
		unlink(At(name).c_str());
}

// ---- shaders ------------------------------------------------------------------------------------------------------
struct Shader
{
	Bytes bytecode;
	DxbcShader converted;          // its words belong to `words`
	std::vector<u32> words;
	GfxVkShaderKey key;
};

// A program that looks like one: instructions with identifiers made in order, and some that are nothing of the kind.
static std::vector<u32> MakeWords(u32 instructions)
{
	std::vector<u32> words = {0x07230203, 0x10600, 0, 5000, 0};
	static const u16 operations[] = {61, 65, 62, 79, 80, 81, 124, 129, 133, 12, 43, 248, 249, 17, 400, 59, 0xFFFF};
	u32 id = 100;
	for (u32 i = 0; i < instructions; i++)
	{
		const u32 length = Random(200) ? 1 + Random(8) : 1 + Random(3000);
		words.push_back(length << 16 | operations[Random(sizeof(operations) / 2)]);
		for (u32 at = 1; at < length; at++)
			words.push_back(at == 1 ? Random(20) : at == 2 ? id++ : Random(8) ? id - Random(90) : Random(4) ? Random(90) : s_random);
	}
	return words;
}

static Shader MakeShader(u32 number, u32 instructions)
{
	Shader made;
	for (u32 i = 0; i < 64 + number % 7; i++)
		made.bytecode.push_back((u8)Random(256));
	memcpy(&made.bytecode[30], &number, 4);
	made.key = GfxVkDiskCache_Key(made.bytecode.data(), (u32)made.bytecode.size());
	made.words = MakeWords(instructions);
	DxbcShader *shader = &made.converted;
	memset(shader, 0, sizeof(*shader));
	shader->stage = (GfxVkStage)Random(GFXVK_STAGES);
	shader->wordCount = (u32)made.words.size();
	shader->bindingCount = Random(8) ? Random(20) : GFXVK_BINDINGS;
	for (u32 i = 0; i < shader->bindingCount; i++)
		shader->bindings[i] = {Random(GFXVK_BINDINGS), (VkDescriptorType)Random(11)};
	shader->inputs = Random(~0u), shader->integerInputs = Random(~0u);
	shader->outputs = Random(~0u), shader->integerOutputs = Random(~0u);
	return made;
}

static void Keep(const Shader &shader)
{
	DxbcShader given = shader.converted;
	given.spirv = (u32 *)GfxVkPlatform_Alloc(shader.words.size() * 4);
	memcpy(given.spirv, shader.words.data(), shader.words.size() * 4);
	GfxVkDiskCache_KeepShader(&shader.key, &given);
	CHECK(!given.spirv);
}

// Whether the cache has the shader. One that differs in anything ends the test.
static bool Load(const Shader &shader)
{
	DxbcShader found;
	memset(&found, 0xAA, sizeof(found));
	if (!GfxVkDiskCache_LoadShader(&shader.key, &found))
		return false;
	CHECK(found.wordCount == shader.words.size() && !memcmp(found.spirv, shader.words.data(), found.wordCount * 4ull));
	GfxVkPlatform_Free(found.spirv);
	const DxbcShader *want = &shader.converted;
	CHECK(found.stage == want->stage && found.bindingCount == want->bindingCount && !found.error);
	CHECK(found.inputs == want->inputs && found.integerInputs == want->integerInputs && found.outputs == want->outputs
		&& found.integerOutputs == want->integerOutputs);
	for (u32 i = 0; i < found.bindingCount; i++)
		CHECK(found.bindings[i].binding == want->bindings[i].binding && found.bindings[i].type == want->bindings[i].type);
	return true;
}

static std::vector<Shader> MakeShaders(u32 count, u32 instructions)
{
	std::vector<Shader> shaders;
	for (u32 i = 0; i < count; i++)
		shaders.push_back(MakeShader(i, instructions));
	return shaders;
}

// A start of the game: loads what is there, "converts" and keeps the rest. How many it loaded.
static u32 Start(const std::vector<Shader> &shaders)
{
	GfxVkDiskCache_Open();
	u32 loaded = 0;
	for (const Shader &shader : shaders)
	{
		if (Load(shader))
			loaded++;
		else
			Keep(shader);
	}
	const int others = g_openFiles - (s_cache.out != nullptr) - (s_cache.file != nullptr);
	GfxVkDiskCache_Close();
	CHECK(g_openFiles == others);
	return loaded;
}

// Whatever was in the files: no start fails on it, and the next one has everything.
static u32 Recovers(const std::vector<Shader> &shaders)
{
	const u32 loaded = Start(shaders);
	CHECK(Start(shaders) == shaders.size());
	CHECK(!GfxVkDiskCache_Counts().shadersDamaged || loaded < shaders.size());
	return loaded;
}

// ---- a driver ------------------------------------------------------------------------------------------------------
static struct
{
	Bytes data;                    // what it would give
	Bytes given;                   // to the last cache made
	u32 created, destroyed, failCreates, asked;
	bool grows;                    // between asking for the size and for the data
	bool takesNone;
} s_driver;

static VkResult VKAPI_PTR CreateCache(VkDevice, const VkPipelineCacheCreateInfo *info, const VkAllocationCallbacks *, VkPipelineCache *cache)
{
	const u8 *data = (const u8 *)info->pInitialData;
	s_driver.given.assign(data, data + info->initialDataSize);
	s_driver.created++;
	if (s_driver.failCreates && s_driver.failCreates--)
		return VK_ERROR_INITIALIZATION_FAILED;
	*cache = (VkPipelineCache)1;
	return VK_SUCCESS;
}

static void VKAPI_PTR DestroyCache(VkDevice, VkPipelineCache cache, const VkAllocationCallbacks *)
{
	CHECK(cache == (VkPipelineCache)1);
	s_driver.destroyed++;
}

static VkResult VKAPI_PTR GetCacheData(VkDevice, VkPipelineCache cache, size_t *size, void *data)
{
	CHECK(cache == (VkPipelineCache)1);
	__atomic_add_fetch(&s_driver.asked, 1, __ATOMIC_RELAXED);
	if (!data)
	{
		*size = s_driver.data.size();
		if (s_driver.grows)
			s_driver.data.push_back(77), s_driver.grows = false;
		return VK_SUCCESS;
	}
	const bool all = *size >= s_driver.data.size();
	if (all)
		*size = s_driver.data.size();
	memcpy(data, s_driver.data.data(), *size);
	return all ? VK_SUCCESS : VK_INCOMPLETE;
}

static Bytes DriverData(u32 size)
{
	VkPipelineCacheHeaderVersionOne header = {sizeof(header), VK_PIPELINE_CACHE_HEADER_VERSION_ONE, gfxVk.properties.vendorID,
		gfxVk.properties.deviceID, {}};
	memcpy(header.pipelineCacheUUID, gfxVk.properties.pipelineCacheUUID, VK_UUID_SIZE);
	Bytes bytes((u8 *)&header, (u8 *)(&header + 1));
	while (bytes.size() < size)
		bytes.push_back((u8)Random(256));
	return bytes;
}

static void SetGpu()
{
	gfxVk.properties.vendorID = 0x10DE;
	gfxVk.properties.deviceID = 0x2684;
	gfxVk.properties.driverVersion = 0x23456789;
	for (u32 i = 0; i < VK_UUID_SIZE; i++)
		gfxVk.properties.pipelineCacheUUID[i] = (u8)(i * 7 + 1);
	vk.CreatePipelineCache = CreateCache;
	vk.DestroyPipelineCache = DestroyCache;
	vk.GetPipelineCacheData = GetCacheData;
}

// ---- packing ------------------------------------------------------------------------------------------------------
static bool SameWhenUnpacked(const Bytes &packed, const std::vector<u32> &words)
{
	// buffers of exactly the size, so that the address sanitizer sees every byte too far
	u8 *from = (u8 *)malloc(packed.size() ? packed.size() : 1);
	if (!packed.empty())
		memcpy(from, packed.data(), packed.size());
	u32 *to = (u32 *)malloc(words.size() * 4);
	const bool ok = Spirv_Unpack(from, (u32)packed.size(), to, (u32)words.size()) && !memcmp(to, words.data(), words.size() * 4);
	free(from);
	free(to);
	return ok;
}

static Bytes Pack(const std::vector<u32> &words)
{
	Bytes packed(Spirv_PackBound((u32)words.size()));
	packed.resize(Spirv_Pack(words.data(), (u32)words.size(), packed.data()));
	return packed;
}

static void TestPack(int count, char **files)
{
	std::vector<std::vector<u32>> programs = {{1, 2, 3, 4, 5}, {~0u, ~0u, ~0u, ~0u, ~0u, 1 << 16}};
	for (u32 i = 0; i < 300; i++)
		programs.push_back(MakeWords(Random(400)));
	for (u32 pattern : {0u, ~0u, 0x80808080u})   // the longest instruction, and the least and most that words can take
	{
		std::vector<u32> words(5 + 65535, pattern);
		words[5] = 0xFFFF0000 | 61;
		programs.push_back(words);
	}
	for (u32 period = 1; period < 40; period++)  // repeats at every short distance
	{
		std::vector<u32> words(5 + 500);
		for (u32 i = 0; i < words.size(); i++)
			words[i] = i % period * 5 % 64;
		words[5] = 500 << 16 | 5000;
		programs.push_back(words);
	}
	std::vector<u32> random(5 + 65535), firsts(5 + 3 * 700);
	for (u32 &word : random)
		word = Random(~0u) * 2654435761u;
	random[5] = 0xFFFF0000 | 5000;
	programs.push_back(random);
	for (u32 i = 0; i < 2100; i++)               // more kinds of first words than the list holds, with the worst operands
		firsts[5 + i] = i % 3 ? 0xFFFFFF00 - i * 1000003 : 3 << 16 | (i + 3000);
	programs.push_back(firsts);
	u64 converted = 0, packedBytes = 0;
	for (int i = 0; i < count; i++)
	{
		const Bytes bytecode = Read(files[i]);
		DxbcShader shader;
		CHECK(Dxbc_Convert(bytecode.data(), (u32)bytecode.size(), &shader));
		programs.push_back(std::vector<u32>(shader.spirv, shader.spirv + shader.wordCount));
		packedBytes += Pack(programs.back()).size();
		converted += shader.wordCount * 4ull;
		GfxVkPlatform_Free(shader.spirv);
	}
	for (const std::vector<u32> &words : programs)
	{
		Bytes packed = Pack(words);
		CHECK(packed.size() && packed.size() <= Spirv_PackBound((u32)words.size()));
		CHECK(SameWhenUnpacked(packed, words));
		std::vector<u32> longer = words;
		longer.push_back(0);
		CHECK(!SameWhenUnpacked(packed, longer));
		longer.back() = 1 << 16 | 17;
		const Bytes withOneMore = Pack(longer);
		CHECK(SameWhenUnpacked(withOneMore, longer) && !SameWhenUnpacked(withOneMore, words));
		packed.push_back(0);
		CHECK(!SameWhenUnpacked(packed, words));
	}
	CHECK(!Pack({1, 2, 3, 4, 5, 3 << 16, 0}).size() && !Pack({1, 2, 3, 4, 5, 0}).size() && !Pack({1, 2, 3}).size());
	// what is wrong in it may come out as something else (the checksum is there for that), but touches nothing else
	const std::vector<u32> words = MakeWords(120);
	const Bytes packed = Pack(words);
	for (u32 size = 0; size < packed.size(); size++)
		CHECK(!SameWhenUnpacked(Bytes(packed.begin(), packed.begin() + size), words));
	for (u32 i = 0; i < 60000; i++)
	{
		Bytes damaged = packed;
		for (u32 n = 1 + Random(4); n; n--)
			damaged[Random((u32)damaged.size())] = (u8)Random(256);
		SameWhenUnpacked(damaged, words);
		if (i % 4)
			continue;
		Bytes noise(8 + Random(300));
		for (u8 &byte : noise)
			byte = (u8)(Random(3) ? Random(256) : 255);
		SameWhenUnpacked(noise, words);
	}
	printf("%zu programs; %d converted ones, %llu bytes to %llu\n", programs.size(), count, converted, packedBytes);
}

// ---- damage -------------------------------------------------------------------------------------------------------
static void TestFile()
{
	const std::vector<Shader> many = MakeShaders(3000, 30);  // more than the lists' first size
	CHECK(Start(many) == 0 && GfxVkDiskCache_Counts().shadersWritten == many.size());
	const Bytes before = Read(At(SHADER_FILE));
	CHECK(Start(many) == many.size());
	const GfxVkDiskCacheCounts counts = GfxVkDiskCache_Counts();
	CHECK(counts.shadersKnown == many.size() && !counts.shadersWritten && !counts.shadersDropped && !counts.shadersDamaged);
	CHECK(Read(At(SHADER_FILE)) == before);

	// bytecode that says it has the same hash and is another program
	GfxVkDiskCache_Open();
	Shader other = many[5];
	other.bytecode[40] ^= 1;
	other.key = GfxVkDiskCache_Key(other.bytecode.data(), (u32)other.bytecode.size());
	CHECK(!Load(other) && Load(many[5]));
	for (u32 i = 0; i < 100000; i++)
	{
		GfxVkShaderKey key = many[i % many.size()].key;
		key.checksum = (u64)i * 0x9E3779B97F4A7C15ull;
		DxbcShader found;
		CHECK(!GfxVkDiskCache_LoadShader(&key, &found));
	}
	GfxVkDiskCache_Close();
	CHECK(!Load(many[5]));             // closed: nothing is found, and what is handed over is let go of
	Keep(many[5]);

	const std::vector<Shader> few = MakeShaders(3, 6);
	Clear();
	Start(few);
	const Bytes good = Read(At(SHADER_FILE));
	u32 some = 0;
	for (u32 size = 0; size < good.size(); size++)
	{
		Write(SHADER_FILE, Bytes(good.begin(), good.begin() + size));
		const u32 loaded = Recovers(few);
		CHECK(loaded < few.size());
		some += loaded;
		CHECK(Read(At(SHADER_FILE)) == good);  // the unfinished one is gone, and the same ones follow
	}
	CHECK(some > good.size() / 2);
	for (u32 at = 0; at < good.size(); at++)
	{
		Bytes damaged = good;
		damaged[at] ^= 1 << Random(8);
		Write(SHADER_FILE, damaged);
		CHECK(Recovers(few) < few.size());
	}
	for (u32 i = 0; i < 3000; i++)
	{
		Bytes damaged = good;
		const u32 at = Random((u32)good.size()), count = 1 + Random(200);
		if (i % 3 == 0)
			damaged.insert(damaged.begin() + at, count, (u8)Random(256));
		else if (i % 3 == 1)
			damaged.erase(damaged.begin() + at, damaged.begin() + at + Random((u32)good.size() - at));
		else
			for (u32 n = 0; n < count; n++)
				damaged[Random((u32)good.size())] = (u8)Random(256);
		Write(SHADER_FILE, damaged);
		Recovers(few);
	}
	// heads that are wrong with a right checksum: nothing writes them, but sizes must be looked at all the same
	for (u32 i = 0; i < 4000; i++)
	{
		Bytes forged = good;
		ShaderRecord record;
		memcpy(&record, &forged[sizeof(ShaderFileHeader)], sizeof(record));
		u32 *const fields[] = {&record.storedSize, &record.stage, &record.wordCount, &record.bindingCount};
		const u32 values[] = {0, 1, 5, 113, 225, 1u << 24, (1u << 24) + 1, 0x7FFFFFFF, ~0u, Random(4000), Random((u32)good.size())};
		*fields[i % 4] = values[Random(11)];
		if (i % 3 == 0)
			*fields[Random(4)] = values[Random(11)];
		record.checksum = HeadChecksum(&record, SHADER_VERSION);
		memcpy(&forged[sizeof(ShaderFileHeader)], &record, sizeof(record));
		Write(SHADER_FILE, forged);
		Recovers(few);
	}
	// one with more bindings than there are, and right in all else
	{
		Bytes forged = good;
		ShaderRecord record;
		memcpy(&record, &forged[sizeof(ShaderFileHeader)], sizeof(record));
		const Bytes packed(forged.begin() + sizeof(ShaderFileHeader) + sizeof(record) + record.bindingCount * 2,
			forged.begin() + sizeof(ShaderFileHeader) + sizeof(record) + record.storedSize);
		Bytes bindings(2 * 5000, 1);
		record.bindingCount = 5000;
		record.storedSize = (u32)(bindings.size() + packed.size());
		record.contentChecksum = ContentChecksum(&record, bindings.data(), few[0].words.data());
		record.checksum = HeadChecksum(&record, SHADER_VERSION);
		forged.resize(sizeof(ShaderFileHeader) + sizeof(record));
		memcpy(&forged[sizeof(ShaderFileHeader)], &record, sizeof(record));
		forged.insert(forged.end(), bindings.begin(), bindings.end());
		forged.insert(forged.end(), packed.begin(), packed.end());
		Write(SHADER_FILE, forged);
		CHECK(Recovers(few) == 0);
	}
	// what is behind the good ones goes, however little is written in its place
	{
		Bytes damaged = good;
		damaged[sizeof(ShaderFileHeader)] ^= 1;
		Write(SHADER_FILE, damaged);
		Start({few[0]});
		CHECK(Read(At(SHADER_FILE)).size() == s_cache.end && s_cache.end < good.size() && Start(few) == 1);
	}
	// one shader's contents damaged: only that one is made again, behind the others
	Bytes damaged = good;
	damaged[sizeof(ShaderFileHeader) + sizeof(ShaderRecord) + 20] ^= 4;
	Write(SHADER_FILE, damaged);
	CHECK(Start(few) == 2 && GfxVkDiskCache_Counts().shadersDamaged == 1 && GfxVkDiskCache_Counts().shadersWritten == 1);
	CHECK(Start(few) == 3 && !GfxVkDiskCache_Counts().shadersDamaged && GfxVkDiskCache_Counts().shadersKnown == 3);
	Write(SHADER_FILE, damaged);
	GfxVkDiskCache_Open();
	CHECK(!Load(few[0]) && !Load(few[0]) && GfxVkDiskCache_Counts().shadersDamaged == 1);  // the disk is asked once
	GfxVkDiskCache_Close();
}

static void TestPlaces()
{
	const std::vector<Shader> shaders = MakeShaders(8, 10);
	// no folder; and one whose name is a file's
	g_cacheFolder = nullptr;
	CHECK(Start(shaders) == 0 && Start(shaders) == 0 && GfxVkDiskCache_Counts().shadersDropped == 8);
	const std::string file = s_folder + ".file";
	fclose(fopen(file.c_str(), "wb"));
	g_cacheFolder = file.c_str();
	CHECK(Start(shaders) == 0 && Start(shaders) == 0);
	g_cacheFolder = s_folder.c_str();
	unlink(file.c_str());

	// another copy of the game has the file: what is there is used, nothing is written
	Start({shaders.begin(), shaders.begin() + 5});
	const Bytes before = Read(At(SHADER_FILE));
	GfxVkFile *others = GfxVkPlatform_OpenFile(SHADER_FILE, GFXVK_FILE_CHANGE);
	CHECK(others && Start(shaders) == 5 && GfxVkDiskCache_Counts().shadersDropped == 3);
	CHECK(Read(At(SHADER_FILE)) == before);
	// that copy is in the middle of adding one
	CHECK(GfxVkPlatform_WriteFile(others, before.size(), before.data() + sizeof(ShaderFileHeader), 100));
	CHECK(Start(shaders) == 5);
	GfxVkPlatform_CloseFile(others);
	CHECK(Recovers(shaders) == 5);

	// a disk that is full after so many bytes
	const u32 whole = (u32)Read(At(SHADER_FILE)).size();
	for (u32 space = 0; space <= whole; space += 1 + Random(9))
	{
		Clear();
		g_diskSpace = space;
		Start(shaders);
		const GfxVkDiskCacheCounts counts = GfxVkDiskCache_Counts();
		CHECK(counts.shadersWritten + counts.shadersDropped == shaders.size());
		CHECK((counts.shadersWritten == shaders.size()) == (space >= whole));
		if (space >= sizeof(ShaderFileHeader))
			CHECK(Read(At(SHADER_FILE)).size() == s_cache.end);  // no part of the one that didn't fit
		g_diskSpace = -1;
		CHECK(Recovers(shaders) == counts.shadersWritten);
	}
}

static void WaitUntil(bool (*done)(), const char *what)
{
	for (u32 i = 0; i < 2000; i++)
	{
		if (done())
			return;
		usleep(5000);
	}
	fprintf(stderr, "FAILED: waited for %s\n", what);
	exit(1);
}

// ---- several threads ----------------------------------------------------------------------------------------------
static std::vector<Shader> s_shared;
static void *LoadAndKeep(void *seed)
{
	u32 random = (u32)(size_t)seed * 7919 + 1;
	for (u32 i = 0; i < 400; i++)
	{
		random = random * 1103515245 + 12345;
		const Shader &shader = s_shared[(random >> 8) % s_shared.size()];
		if (!Load(shader))
			Keep(shader);
		__atomic_add_fetch(&gfxVk.pipelinesMade, 1, __ATOMIC_RELAXED);
	}
	return nullptr;
}

static void TestThreads()
{
	s_driver.data = DriverData(5000);
	s_shared = MakeShaders(200, 40);
	Start({s_shared.begin(), s_shared.begin() + 100});
	Bytes damaged = Read(At(SHADER_FILE));
	damaged[damaged.size() / 2] ^= 1;
	Write(SHADER_FILE, damaged);
	for (u32 round = 0; round < 6; round++)
	{
		GfxVkDiskCache_Open();
		pthread_t threads[8];
		for (size_t i = 0; i < 8; i++)
			pthread_create(&threads[i], nullptr, LoadAndKeep, (void *)(i + round * 8));
		if (round % 2)
			GfxVkDiskCache_Close();    // under their hands
		for (pthread_t thread : threads)
			pthread_join(thread, nullptr);
		if (!(round % 2))
			GfxVkDiskCache_Close();
		CHECK(!GfxVkDiskCache_Counts().shadersDamaged || !round);
	}
	CHECK(Recovers(s_shared) == s_shared.size());
	CHECK(Read(At(PIPELINE_FILE)).size() == 5000 + sizeof(PipelineFileHeader));
	// handed over just before the end, while the thread is writing another
	Clear();
	GfxVkDiskCache_Open();
	g_onWrite = []
	{
		Keep(s_shared[1]);
		__atomic_store_n(&s_cache.stop, true, __ATOMIC_RELEASE);
	};
	Keep(s_shared[0]);
	GfxVkPlatform_Signal(s_cache.wake);
	WaitUntil([] { return __atomic_load_n(&s_cache.stop, __ATOMIC_ACQUIRE); }, "the thread to write");
	GfxVkDiskCache_Close();
	CHECK(GfxVkDiskCache_Counts().shadersWritten == 2);
}

// ---- killed -------------------------------------------------------------------------------------------------------
static void TestKilled()
{
	const std::vector<Shader> shaders = MakeShaders(400, 60);
	const Bytes data[2] = {DriverData(200000), DriverData(300000)};
	u32 partly = 0, most = 0;
	for (u32 round = 0; round < 80; round++)
	{
		if (round % 8 == 0)
			Clear();
		const pid_t child = fork();
		if (!child)
		{
			for (u32 i = 0;; i++)
			{
				s_driver.data = data[i & 1];
				__atomic_add_fetch(&gfxVk.pipelinesMade, 1, __ATOMIC_RELAXED);
				Start(shaders);
				if (i % 4 == 3)
					Clear();
			}
		}
		usleep(Random(60000));
		kill(child, SIGKILL);
		int status;
		CHECK(waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
		GfxVkDiskCache_Open();
		u32 loaded = 0;
		for (const Shader &shader : shaders)
			loaded += Load(shader);
		// whole ones only; the last may have its head and not all of the rest, when the system was stopped and not just the game
		CHECK(loaded == GfxVkDiskCache_Counts().shadersKnown && !GfxVkDiskCache_Counts().shadersDamaged);
		CHECK(s_driver.given.empty() || s_driver.given == data[0] || s_driver.given == data[1]);
		GfxVkDiskCache_Close();
		partly += loaded && loaded < shaders.size();
		most = loaded > most ? loaded : most;
	}
	CHECK(partly > 5);
	CHECK(Start(shaders) <= shaders.size() && Start(shaders) == shaders.size());
	printf("killed 80 times, %u times with part of the shaders written\n", partly);
}

// ---- pipelines ----------------------------------------------------------------------------------------------------
static void Session(u32 pipelines)
{
	gfxVk.pipelinesMade = 0;
	s_driver.created = s_driver.destroyed = 0;
	GfxVkDiskCache_Open();
	gfxVk.pipelinesMade += pipelines;
	GfxVkDiskCache_Close();
	CHECK(s_driver.destroyed == 1 && !gfxVk.pipelineCache);
}

static void TestPipelines()
{
	const VkPhysicalDeviceProperties gpu = gfxVk.properties;
	const Bytes data = DriverData(900);
	s_driver.data = data;
	Session(0);
	CHECK(s_driver.given.empty() && !Exists(PIPELINE_FILE));     // none made, nothing to keep
	s_driver.grows = true;
	Session(3);
	CHECK(s_driver.data.size() == 901 && !Exists(PIPELINE_FILE_NEW));
	Session(2);
	CHECK(s_driver.given == s_driver.data && GfxVkDiskCache_Counts().pipelineBytesLoaded == 901);
	CHECK(!GfxVkDiskCache_Counts().pipelineSaves);              // the driver had them all: not written again
	const Bytes good = Read(At(PIPELINE_FILE));

	// another GPU or driver, by each thing that tells
	for (u32 i = 0; i < 4 + VK_UUID_SIZE; i++)
	{
		if (i == 0)
			gfxVk.properties.vendorID++;
		else if (i == 1)
			gfxVk.properties.deviceID++;
		else if (i == 2)
			gfxVk.properties.driverVersion++;
		else if (i > 3)
			gfxVk.properties.pipelineCacheUUID[i - 4]++;
		Session(0);
		CHECK(s_driver.given.empty() == (i != 3));
		gfxVk.properties = gpu;
	}
	for (u32 size = 0; size < good.size(); size++)
	{
		Write(PIPELINE_FILE, Bytes(good.begin(), good.begin() + size));
		Session(0);
		CHECK(s_driver.given.empty());
	}
	for (u32 at = 0; at < good.size(); at++)
	{
		Bytes damaged = good;
		damaged[at] ^= 1 << Random(8);
		Write(PIPELINE_FILE, damaged);
		Session(0);
		CHECK(s_driver.given.empty());
	}
	Bytes longer = good;
	longer.push_back(0);
	Write(PIPELINE_FILE, longer);
	Session(0);
	CHECK(s_driver.given.empty());

	// a driver that refuses what it wrote: it is made without, and what is there now is saved
	Write(PIPELINE_FILE, good);
	s_driver.failCreates = 1;
	Session(1);
	CHECK(s_driver.created == 2 && s_driver.given.empty());
	// and one that makes none at all
	s_driver.failCreates = 2;
	s_driver.created = s_driver.destroyed = 0;
	GfxVkDiskCache_Open();
	CHECK(!gfxVk.pipelineCache && s_driver.created == 2);
	gfxVk.pipelinesMade++;
	GfxVkDiskCache_Close();
	CHECK(!s_driver.destroyed && Read(At(PIPELINE_FILE)) == good);

	// a header alone (Mesa's software driver), and another GPU's data
	Clear();
	s_driver.data = DriverData(0);
	Session(1);
	CHECK(!Exists(PIPELINE_FILE));
	s_driver.data = data;
	s_driver.data[8]++;
	Session(1);
	CHECK(!Exists(PIPELINE_FILE));

	// a full disk leaves the old ones
	s_driver.data = data;
	Session(1);
	const Bytes old = Read(At(PIPELINE_FILE));
	s_driver.data = DriverData(2000);
	for (long long space : {0, 10, (int)sizeof(PipelineFileHeader), 1000, 1999 + (int)sizeof(PipelineFileHeader)})
	{
		g_diskSpace = space + (int)sizeof(ShaderFileHeader);      // the shaders' file takes its header first
		unlink(At(SHADER_FILE).c_str());
		Session(1);
		CHECK(Read(At(PIPELINE_FILE)) == old && !Exists(PIPELINE_FILE_NEW));
	}
	g_diskSpace = -1;
	// left by a game that was killed, and held by one that runs
	Write(PIPELINE_FILE_NEW, Bytes(5000, 1));
	GfxVkFile *others = GfxVkPlatform_OpenFile(PIPELINE_FILE_NEW, GFXVK_FILE_CHANGE);
	Session(1);
	CHECK(Read(At(PIPELINE_FILE)) == old && Exists(PIPELINE_FILE_NEW));
	GfxVkPlatform_CloseFile(others);
	Session(1);
	CHECK(Read(At(PIPELINE_FILE)).size() == 2000 + sizeof(PipelineFileHeader) && !Exists(PIPELINE_FILE_NEW));

	// while the game runs: after a minute, when no more are being made; not again while nothing is new
	g_longestWait = 5;
	Clear();
	gfxVk.pipelinesMade = 0;
	s_driver.asked = 0;
	GfxVkDiskCache_Open();
	__atomic_add_fetch(&gfxVk.pipelinesMade, 1, __ATOMIC_RELAXED);
	usleep(100000);
	CHECK(!__atomic_load_n(&s_driver.asked, __ATOMIC_RELAXED));
	__atomic_add_fetch(&g_clockAhead, SAVE_MS, __ATOMIC_RELAXED);
	WaitUntil([] { return GfxVkDiskCache_Counts().pipelineSaves == 1; }, "a save");
	const u32 asked = __atomic_load_n(&s_driver.asked, __ATOMIC_RELAXED);
	__atomic_add_fetch(&g_clockAhead, 10 * SAVE_MS, __ATOMIC_RELAXED);
	usleep(100000);
	CHECK(__atomic_load_n(&s_driver.asked, __ATOMIC_RELAXED) == asked && Exists(PIPELINE_FILE));
	GfxVkDiskCache_Close();
	// they keep coming: only after five
	SavePipelinesWhenDue(false);
	gfxVk.pipelineCache = (VkPipelineCache)1;
	const u32 before = s_driver.asked;
	s_cache.savedAt = GfxVkPlatform_Milliseconds() - 2 * SAVE_MS;
	gfxVk.pipelinesMade++;
	SavePipelinesWhenDue(false);
	CHECK(s_driver.asked == before);
	s_cache.savedAt = GfxVkPlatform_Milliseconds() - SAVE_BUSY_MS;
	gfxVk.pipelinesMade++;
	SavePipelinesWhenDue(false);
	CHECK(s_driver.asked > before);
	// a folder that takes nothing is not tried for ever
	g_cacheFolder = nullptr;
	for (u32 i = 0; i < 6; i++)
	{
		s_driver.data.push_back(1);
		s_cache.savedAt = GfxVkPlatform_Milliseconds() - SAVE_BUSY_MS;
		gfxVk.pipelinesMade++;
		SavePipelinesWhenDue(false);
	}
	CHECK(s_cache.failedSaves == SAVE_TRIES);
	g_cacheFolder = s_folder.c_str();
	gfxVk.pipelineCache = VK_NULL_HANDLE;
}

// ---- versions: this program is built twice, the second time with another DXBC_CONVERTER_VERSION ----------------------
static void TestVersion(const char *step)
{
	const std::vector<Shader> shaders = MakeShaders(5, 10);
	const u32 loaded = Start(shaders);
	if (!strcmp(step, "same"))
		CHECK(loaded == 5);
	else if (!strcmp(step, "new"))
		CHECK(!loaded && !GfxVkDiskCache_Counts().shadersKnown && Start(shaders) == 5);
	ShaderFileHeader header;
	memcpy(&header, Read(At(SHADER_FILE)).data(), sizeof(header));
	CHECK(header.converter == DXBC_CONVERTER_VERSION);
}

static void TestTail(const char *old)      // the new version's header was written, and the old one's records are behind it
{
	const std::vector<Shader> shaders = MakeShaders(5, 10);
	Start({});
	Bytes file = Read(At(SHADER_FILE)), before = Read(old);
	CHECK(file.size() == sizeof(ShaderFileHeader));
	file.insert(file.end(), before.begin() + sizeof(ShaderFileHeader), before.end());
	Write(SHADER_FILE, file);
	CHECK(Start(shaders) == 0 && !GfxVkDiskCache_Counts().shadersKnown && Start(shaders) == 5);
}

int main(int argc, char **argv)
{
	if (argc < 3)
		return 2;
	s_folder = argv[2];
	g_cacheFolder = s_folder.c_str();
	SetGpu();
	const std::string mode = argv[1];
	if (mode == "pack")
		TestPack(argc - 3, argv + 3);
	else if (mode == "file")
		TestFile();
	else if (mode == "places")
		TestPlaces();
	else if (mode == "threads")
		TestThreads();
	else if (mode == "killed")
		TestKilled();
	else if (mode == "pipelines")
		TestPipelines();
	else if (mode == "version")
		TestVersion(argv[3]);
	else if (mode == "tail")
		TestTail(argv[3]);
	else
		return 2;
	return 0;
}
