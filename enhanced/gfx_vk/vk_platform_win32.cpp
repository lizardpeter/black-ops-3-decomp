// The renderer's operating-system side in the game: Win32. vulkan-1.dll is the loader the GPU driver installs; it is
// opened by name, nothing is added to or changed in the system.

#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "vk_platform.h"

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
