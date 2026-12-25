// The renderer's operating-system side for its own tests on Linux (enhanced/gfx_vk/vk_platform.h): the system's
// Vulkan loader, and a headless surface (VK_EXT_headless_surface) where a test wants a swap chain without a window.
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "vk_platform.h"

bool g_noVulkan;  // as on a computer without a driver for it

void *GfxVkPlatform_OpenLoader()
{
	return g_noVulkan ? nullptr : dlopen("libvulkan.so.1", RTLD_NOW);
}

void *(*g_onSymbol)(const char *name, void *found);  // what a test puts in a function's place

void *GfxVkPlatform_Symbol(void *library, const char *name)
{
	void *found = dlsym(library, name);
	return g_onSymbol ? g_onSymbol(name, found) : found;
}

void GfxVkPlatform_Log(const char *text)
{
	fprintf(stderr, "gfx_vk: %s\n", text);
}

void *GfxVkPlatform_Alloc(unsigned long long size)
{
	return calloc(1, size);
}

void *GfxVkPlatform_Realloc(void *block, unsigned long long size)
{
	return realloc(block, size);
}

void GfxVkPlatform_Free(void *block)
{
	free(block);
}

unsigned int GfxVkPlatform_ThreadId()
{
	return (unsigned int)gettid();
}

const char *GfxVkPlatform_SurfaceExtension()
{
	return "VK_EXT_headless_surface";
}

VkResult GfxVkPlatform_CreateSurface(VkInstance instance, void *, VkSurfaceKHR *surface)
{
	PFN_vkCreateHeadlessSurfaceEXT create =
		(PFN_vkCreateHeadlessSurfaceEXT)vk.GetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT");
	if (!create)
		return VK_ERROR_EXTENSION_NOT_PRESENT;
	VkHeadlessSurfaceCreateInfoEXT info = {VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
	return create(instance, &info, nullptr, surface);
}

// ---- files and the thread of the disk cache --------------------------------------------------------------------
const char *g_cacheFolder;             // where the files are; null as in a folder that can be neither read nor written
long long g_diskSpace = -1;            // bytes that can still be written, or -1; the write that exceeds it is cut short
void (*g_onWrite)();                   // called once, before the next write
unsigned int g_clockAhead;             // milliseconds added to the clock
unsigned int g_longestWait = ~0u;      // of GfxVkPlatform_Wait

static bool Path(const char *name, char (&path)[1024])
{
	return g_cacheFolder && snprintf(path, sizeof(path), "%s/%s", g_cacheFolder, name) < (int)sizeof(path);
}

const char *g_settings;                // config.ini's text; null for no file

unsigned int GfxVkPlatform_ReadSettings(char *text, unsigned int size)
{
	unsigned int length = 0;
	for (; g_settings && length < size && g_settings[length]; length++)
		text[length] = g_settings[length];
	return length;
}

// A file is its descriptor + 1. Using one that was closed ends the test.
int g_openFiles;
static bool s_isOpen[1024];

GfxVkFile *GfxVkPlatform_OpenFile(const char *name, GfxVkFileUse use)
{
	char path[1024];
	if (!Path(name, path))
		return nullptr;
	if (use != GFXVK_FILE_READ)
		mkdir(g_cacheFolder, 0755);
	const int file = open(path, use == GFXVK_FILE_READ ? O_RDONLY : O_WRONLY | O_CREAT, 0644);
	if (file < 0)
		return nullptr;
	if (use != GFXVK_FILE_READ && (flock(file, LOCK_EX | LOCK_NB) || (use == GFXVK_FILE_REPLACE && ftruncate(file, 0))))
	{
		close(file);
		return nullptr;
	}
	__atomic_add_fetch(&g_openFiles, 1, __ATOMIC_RELAXED);
	s_isOpen[file] = true;
	return (GfxVkFile *)(long)(file + 1);
}

static int Descriptor(GfxVkFile *file)
{
	const int descriptor = (int)(long)file - 1;
	if (!s_isOpen[descriptor])
		abort();
	return descriptor;
}

void GfxVkPlatform_CloseFile(GfxVkFile *file)
{
	const int descriptor = Descriptor(file);
	s_isOpen[descriptor] = false;
	__atomic_sub_fetch(&g_openFiles, 1, __ATOMIC_RELAXED);
	close(descriptor);
}

bool GfxVkPlatform_FileSize(GfxVkFile *file, unsigned long long *size)
{
	struct stat about;
	if (fstat(Descriptor(file), &about))
		return false;
	*size = (unsigned long long)about.st_size;
	return true;
}

bool GfxVkPlatform_ReadFile(GfxVkFile *file, unsigned long long at, void *data, unsigned int size)
{
	return pread(Descriptor(file), data, size, (off_t)at) == (ssize_t)size;
}

bool GfxVkPlatform_WriteFile(GfxVkFile *file, unsigned long long at, const void *data, unsigned int size)
{
	if (void (*call)() = g_onWrite)
	{
		g_onWrite = nullptr;
		call();
	}
	unsigned int fits = size;
	if (g_diskSpace >= 0)
	{
		if (fits > g_diskSpace)
			fits = (unsigned int)g_diskSpace;
		g_diskSpace -= fits;
	}
	return pwrite(Descriptor(file), data, fits, (off_t)at) == (ssize_t)size;
}

bool GfxVkPlatform_CutFile(GfxVkFile *file, unsigned long long size)
{
	return !ftruncate(Descriptor(file), (off_t)size);
}

bool GfxVkPlatform_FlushFile(GfxVkFile *file)
{
	return !fsync(Descriptor(file));
}

bool GfxVkPlatform_RenameFile(const char *from, const char *to)
{
	char fromPath[1024], toPath[1024];
	return Path(from, fromPath) && Path(to, toPath) && !rename(fromPath, toPath);
}

void GfxVkPlatform_DeleteFile(const char *name)
{
	char path[1024];
	if (Path(name, path))
		unlink(path);
}

struct GfxVkThread
{
	pthread_t thread;
	void (*run)();
};

GfxVkThread *GfxVkPlatform_StartThread(void (*run)(), bool)
{
	GfxVkThread *thread = new GfxVkThread{{}, run};
	pthread_create(&thread->thread, nullptr, [](void *self) -> void * { ((GfxVkThread *)self)->run(); return nullptr; }, thread);
	return thread;
}

void GfxVkPlatform_JoinThread(GfxVkThread *thread)
{
	pthread_join(thread->thread, nullptr);
	delete thread;
}

struct GfxVkSignal
{
	sem_t given;
};

GfxVkSignal *GfxVkPlatform_CreateSignal()
{
	GfxVkSignal *signal = new GfxVkSignal;
	sem_init(&signal->given, 0, 0);
	return signal;
}

void GfxVkPlatform_DestroySignal(GfxVkSignal *signal)
{
	sem_destroy(&signal->given);
	delete signal;
}

void GfxVkPlatform_Signal(GfxVkSignal *signal)
{
	sem_post(&signal->given);
}

void GfxVkPlatform_Wait(GfxVkSignal *signal, unsigned int milliseconds)
{
	if (milliseconds > g_longestWait)
		milliseconds = g_longestWait;
	timespec until;
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += milliseconds / 1000;
	until.tv_nsec += milliseconds % 1000 * 1000000l;
	if (until.tv_nsec >= 1000000000l)
		until.tv_sec++, until.tv_nsec -= 1000000000l;
	if (!sem_timedwait(&signal->given, &until))
		while (!sem_trywait(&signal->given))  // given several times counts once, as an event does
			;
}

unsigned int GfxVkPlatform_Milliseconds()
{
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)(now.tv_sec * 1000 + now.tv_nsec / 1000000) + __atomic_load_n(&g_clockAhead, __ATOMIC_RELAXED);
}
