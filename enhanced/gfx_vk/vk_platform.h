// gfx_vk/vk_platform.h: the little the renderer needs from the operating system. One implementation for the game
// (vk_platform_win32.cpp); the renderer's own tests bring theirs (tests/vulkan).
#pragma once

#include "vk_api.h"

void *GfxVkPlatform_OpenLoader();                             // the Vulkan loader, or null
void *GfxVkPlatform_Symbol(void *library, const char *name);
void GfxVkPlatform_Log(const char *text);
void *GfxVkPlatform_Alloc(unsigned long long size);          // zeroed
void *GfxVkPlatform_Realloc(void *block, unsigned long long size);
void GfxVkPlatform_Free(void *block);
unsigned int GfxVkPlatform_ThreadId();
// The instance extension the window's surface needs, and the surface for a window (an HWND in the game).
const char *GfxVkPlatform_SurfaceExtension();
VkResult GfxVkPlatform_CreateSurface(VkInstance instance, void *window, VkSurfaceKHR *surface);

// The start of the game's config.ini, at most `size` bytes: how many there are, 0 when it can't be read.
unsigned int GfxVkPlatform_ReadSettings(char *text, unsigned int size);

// Files in the cache folder (disk_cache.cpp), made when it isn't there. Any call may fail at any time: a folder that can't be
// written, a full disk.
struct GfxVkFile;
enum GfxVkFileUse
{
	GFXVK_FILE_READ,              // while others may write it
	GFXVK_FILE_CHANGE,            // kept as it is, or made; only one at a time, in all the copies of the game that run
	GFXVK_FILE_REPLACE,           // the same, emptied first
};
GfxVkFile *GfxVkPlatform_OpenFile(const char *name, GfxVkFileUse use);
void GfxVkPlatform_CloseFile(GfxVkFile *file);
bool GfxVkPlatform_FileSize(GfxVkFile *file, unsigned long long *size);
// All of it or false. Several threads may use one file at once: each call says where.
bool GfxVkPlatform_ReadFile(GfxVkFile *file, unsigned long long at, void *data, unsigned int size);
bool GfxVkPlatform_WriteFile(GfxVkFile *file, unsigned long long at, const void *data, unsigned int size);
bool GfxVkPlatform_CutFile(GfxVkFile *file, unsigned long long size);
bool GfxVkPlatform_FlushFile(GfxVkFile *file);  // on the disk itself, not only with the system
bool GfxVkPlatform_RenameFile(const char *from, const char *to);  // in one step, over the one there is
void GfxVkPlatform_DeleteFile(const char *name);

// A thread that does not get in the way of the game's own, and what wakes it.
struct GfxVkThread;
struct GfxVkSignal;
GfxVkThread *GfxVkPlatform_StartThread(void (*run)(), bool urgent = false);  // urgent: one that mostly sleeps, and times what wakes it
void GfxVkPlatform_JoinThread(GfxVkThread *thread);  // waits for its end
GfxVkSignal *GfxVkPlatform_CreateSignal();
void GfxVkPlatform_DestroySignal(GfxVkSignal *signal);
void GfxVkPlatform_Signal(GfxVkSignal *signal);
void GfxVkPlatform_Wait(GfxVkSignal *signal, unsigned int milliseconds);  // or until it is given
unsigned int GfxVkPlatform_Milliseconds();                    // goes round
