// The renderer's operating-system side for its own tests on Linux (enhanced/gfx_vk/vk_platform.h): the system's
// Vulkan loader, and a headless surface (VK_EXT_headless_surface) where a test wants a swap chain without a window.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "vk_platform.h"

bool g_noVulkan;  // as on a computer without a driver for it

void *GfxVkPlatform_OpenLoader()
{
	return g_noVulkan ? nullptr : dlopen("libvulkan.so.1", RTLD_NOW);
}

void *GfxVkPlatform_Symbol(void *library, const char *name)
{
	return dlsym(library, name);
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
