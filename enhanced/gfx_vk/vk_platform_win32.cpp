// The renderer's operating-system side in the game: Win32. vulkan-1.dll is the loader the GPU driver installs; it is
// opened by name, nothing is added to or changed in the system.

#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "renderer_choice.h"
#include "vk_device.h"
#include "vk_platform.h"

extern "C"
{
struct GfxVkOverlapped             // OVERLAPPED: where in the file, when it is given with an ordinary one
{
	unsigned long long internal[2];
	unsigned int offset, offsetHigh;
	HANDLE event;
};
HANDLE CreateFileW(const wchar_t *name, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE like);
BOOL ReadFile(HANDLE file, void *data, DWORD size, DWORD *done, GfxVkOverlapped *at);
BOOL WriteFile(HANDLE file, const void *data, DWORD size, DWORD *done, GfxVkOverlapped *at);
BOOL FlushFileBuffers(HANDLE file);
BOOL SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER *now, DWORD from);
DWORD GetFileSize(HANDLE file, DWORD *high);
BOOL DeleteFileW(const wchar_t *name);
BOOL CloseHandle(HANDLE handle);
HANDLE CreateThread(void *security, unsigned long long stack, DWORD (*run)(void *), void *argument, DWORD flags, DWORD *id);
BOOL SetThreadPriority(HANDLE thread, int priority);
DWORD GetTickCount();
}

void *GfxVkPlatform_OpenLoader()
{
	return LoadLibraryA("vulkan-1.dll");
}

void *GfxVkPlatform_Symbol(void *library, const char *name)
{
	return (void *)GetProcAddress((HMODULE)library, name);
}

void GfxVkPlatform_Log(const char *text)
{
	OutputDebugStringA(text);
}

void *GfxVkPlatform_Alloc(unsigned long long size)
{
	void *block = malloc(size);
	if (block)
		memset(block, 0, size);
	return block;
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
	return GetCurrentThreadId();
}

const char *GfxVkPlatform_SurfaceExtension()
{
	return "VK_KHR_win32_surface";
}

// VK_KHR_win32_surface, declared here instead of through vulkan_win32.h (which wants the Windows SDK's types).
struct GfxVkWin32SurfaceCreateInfo
{
	VkStructureType sType;
	const void *pNext;
	VkFlags flags;
	HINSTANCE hinstance;
	HWND hwnd;
};
typedef VkResult (VKAPI_PTR *GfxVkCreateWin32Surface)(VkInstance, const GfxVkWin32SurfaceCreateInfo *,
	const VkAllocationCallbacks *, VkSurfaceKHR *);

VkResult GfxVkPlatform_CreateSurface(VkInstance instance, void *window, VkSurfaceKHR *surface)
{
	GfxVkCreateWin32Surface create = (GfxVkCreateWin32Surface)vk.GetInstanceProcAddr(instance,
		"vkCreateWin32SurfaceKHR");
	if (!create)
		return VK_ERROR_EXTENSION_NOT_PRESENT;
	GfxVkWin32SurfaceCreateInfo info;
	info.sType = (VkStructureType)1000009000;  // VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR
	info.pNext = nullptr;
	info.flags = 0;
	info.hinstance = (HINSTANCE)GetModuleHandleA(nullptr);
	info.hwnd = (HWND)window;
	return create(instance, &info, nullptr, surface);
}

// ---- files -----------------------------------------------------------------------------------------------------
// They are in <game folder>\cache, the folder of the exe: the game keeps everything it writes under its own (P0022), and here
// they are apart from players\ and save\, which people copy and keep.

// What the exe doesn't import, from the library it has loaded anyway.
template <typename Function>
static Function Kernel(const char *name)
{
	return (Function)GetProcAddress(GetModuleHandleA("kernel32.dll"), name);
}

// <game folder>\folder\name, or the folder's own path when `name` is null.
static bool GamePath(const char *folder, const char *name, wchar_t (&path)[1024])
{
	unsigned int length = GetModuleFileNameW(nullptr, path, 1024);
	if (!length || length >= 1024)
		return false;
	while (length && path[length - 1] != L'\\' && path[length - 1] != L'/')
		length--;
	const char *parts[] = {folder, name ? "\\" : "", name ? name : ""};
	for (const char *part : parts)
	{
		for (; *part; part++)
		{
			if (length + 1 >= 1024)
				return false;
			path[length++] = (unsigned char)*part;
		}
	}
	path[length] = 0;
	return true;
}

static bool CachePath(const char *name, wchar_t (&path)[1024])
{
	return GamePath("cache", name, path);
}

// In the save folder that T7EnhancedPrepareSaveFolder gives the game (enhanced/win32/win_gdk.cpp)
unsigned int GfxVkPlatform_ReadSettings(char *text, unsigned int size)
{
	enum : unsigned int { READ = 0x80000000, SHARE_READ = 1, OPEN_EXISTING_ONE = 3 };
	wchar_t path[1024];
	if (!GamePath("save\\players", "config.ini", path))
		return 0;
	const HANDLE file = CreateFileW(path, READ, SHARE_READ, nullptr, OPEN_EXISTING_ONE, 0, nullptr);
	if (file == (HANDLE)-1ll)
		return 0;
	DWORD done = 0;
	if (!ReadFile(file, text, size, &done, nullptr))
		done = 0;
	CloseHandle(file);
	return done;
}

GfxVkFile *GfxVkPlatform_OpenFile(const char *name, GfxVkFileUse use)
{
	enum : unsigned int { READ = 0x80000000, WRITE = 0x40000000, SHARE_READ = 1, SHARE_WRITE = 2, SHARE_DELETE = 4,
		CREATE_ALWAYS_NEW = 2, OPEN_EXISTING_ONE = 3, OPEN_OR_CREATE = 4 };
	wchar_t path[1024];
	if (use != GFXVK_FILE_READ)
	{
		if (!CachePath(nullptr, path))
			return nullptr;
		CreateDirectoryW(path, nullptr);  // fails when it is there; opening the file says whether it can be used
	}
	if (!CachePath(name, path))
		return nullptr;
	// a writer lets others read but not write, so a second one is refused
	const HANDLE file = use == GFXVK_FILE_READ
		? CreateFileW(path, READ, SHARE_READ | SHARE_WRITE | SHARE_DELETE, nullptr, OPEN_EXISTING_ONE, 0, nullptr)
		: CreateFileW(path, WRITE, SHARE_READ, nullptr, use == GFXVK_FILE_REPLACE ? CREATE_ALWAYS_NEW : OPEN_OR_CREATE, 0, nullptr);
	return file == (HANDLE)-1ll ? nullptr : (GfxVkFile *)file;
}

void GfxVkPlatform_CloseFile(GfxVkFile *file)
{
	CloseHandle((HANDLE)file);
}

bool GfxVkPlatform_FileSize(GfxVkFile *file, unsigned long long *size)
{
	DWORD high = 0;
	const DWORD low = GetFileSize((HANDLE)file, &high);
	if (low == 0xFFFFFFFF)             // also the size of no file of ours
		return false;
	*size = (unsigned long long)high << 32 | low;
	return true;
}

bool GfxVkPlatform_ReadFile(GfxVkFile *file, unsigned long long at, void *data, unsigned int size)
{
	GfxVkOverlapped where = {{}, (unsigned int)at, (unsigned int)(at >> 32), nullptr};
	DWORD done = 0;
	return ReadFile((HANDLE)file, data, size, &done, &where) && done == size;
}

bool GfxVkPlatform_WriteFile(GfxVkFile *file, unsigned long long at, const void *data, unsigned int size)
{
	GfxVkOverlapped where = {{}, (unsigned int)at, (unsigned int)(at >> 32), nullptr};
	DWORD done = 0;
	return WriteFile((HANDLE)file, data, size, &done, &where) && done == size;
}

bool GfxVkPlatform_CutFile(GfxVkFile *file, unsigned long long size)
{
	static BOOL (*setEnd)(HANDLE);
	if (!setEnd)
		setEnd = Kernel<BOOL (*)(HANDLE)>("SetEndOfFile");
	LARGE_INTEGER to;
	to.QuadPart = (long long)size;
	return setEnd && SetFilePointerEx((HANDLE)file, to, nullptr, 0) && setEnd((HANDLE)file);
}

bool GfxVkPlatform_FlushFile(GfxVkFile *file)
{
	return FlushFileBuffers((HANDLE)file) != 0;
}

bool GfxVkPlatform_RenameFile(const char *from, const char *to)
{
	enum { REPLACE_EXISTING = 1, WRITE_THROUGH = 8 };
	typedef BOOL (*Move)(const wchar_t *, const wchar_t *, DWORD);
	const Move move = Kernel<Move>("MoveFileExW");
	wchar_t fromPath[1024], toPath[1024];
	return move && CachePath(from, fromPath) && CachePath(to, toPath) && move(fromPath, toPath, REPLACE_EXISTING | WRITE_THROUGH);
}

void GfxVkPlatform_DeleteFile(const char *name)
{
	wchar_t path[1024];
	if (CachePath(name, path))
		DeleteFileW(path);
}

// ---- the renderer's own thread -----------------------------------------------------------------------------------
static DWORD RunThread(void *run)
{
	((void (*)())run)();
	return 0;
}

GfxVkThread *GfxVkPlatform_StartThread(void (*run)(), bool urgent)
{
	const HANDLE thread = CreateThread(nullptr, 0, RunThread, (void *)run, 0, nullptr);
	if (thread)
		SetThreadPriority(thread, urgent ? 2 : -1);  // highest, or below normal
	return (GfxVkThread *)thread;
}

void GfxVkPlatform_JoinThread(GfxVkThread *thread)
{
	WaitForSingleObject((HANDLE)thread, 0xFFFFFFFF);
	CloseHandle((HANDLE)thread);
}

GfxVkSignal *GfxVkPlatform_CreateSignal()
{
	return (GfxVkSignal *)CreateEventA(nullptr, false, false, nullptr);
}

void GfxVkPlatform_DestroySignal(GfxVkSignal *signal)
{
	CloseHandle((HANDLE)signal);
}

void GfxVkPlatform_Signal(GfxVkSignal *signal)
{
	SetEvent((HANDLE)signal);
}

void GfxVkPlatform_Wait(GfxVkSignal *signal, unsigned int milliseconds)
{
	WaitForSingleObject((HANDLE)signal, milliseconds);
}

unsigned int GfxVkPlatform_Milliseconds()
{
	return GetTickCount();
}

// ---- the loader's question ---------------------------------------------------------------------------------------
// Called once by the game-folder loader (runtime/loader), from the exe's WinMain and before it writes any redirect.
extern "C" __declspec(dllexport) int T7EnhancedChooseRenderer(int vulkanAsked, const char **why)
{
	const GfxRendererChoice choice = GfxVk_ChooseRenderer(vulkanAsked != 0);
	*why = gfxVk.error;
	return choice;
}
