// Fetching the Vulkan functions (vk_api.h).

#include "vk_api.h"
#include "vk_platform.h"

VkApi vk;

static void *s_loader;

const char *GfxVk_LoadGlobalFunctions()
{
	if (!s_loader)
		s_loader = GfxVkPlatform_OpenLoader();
	if (!s_loader)
		return "the Vulkan loader";
	vk.GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)GfxVkPlatform_Symbol(s_loader, "vkGetInstanceProcAddr");
	if (!vk.GetInstanceProcAddr)
		return "vkGetInstanceProcAddr";
#define X(name) \
	vk.name = (PFN_vk##name)vk.GetInstanceProcAddr(VK_NULL_HANDLE, "vk" #name); \
	if (!vk.name) \
		return "vk" #name;
	GFXVK_GLOBAL_FUNCTIONS(X)
#undef X
	return nullptr;
}

const char *GfxVk_LoadInstanceFunctions(VkInstance instance, bool withSurface)
{
#define X(name) \
	vk.name = (PFN_vk##name)vk.GetInstanceProcAddr(instance, "vk" #name); \
	if (!vk.name) \
		return "vk" #name;
	GFXVK_INSTANCE_FUNCTIONS(X)
	if (withSurface)
	{
		GFXVK_SURFACE_FUNCTIONS(X)
	}
#undef X
#define X(name) vk.name = (PFN_vk##name)vk.GetInstanceProcAddr(instance, "vk" #name);
	GFXVK_OPTIONAL_INSTANCE_FUNCTIONS(X)
#undef X
	return nullptr;
}

const char *GfxVk_LoadDeviceFunctions(VkDevice device, bool withSwapChain)
{
#define X(name) \
	vk.name = (PFN_vk##name)vk.GetDeviceProcAddr(device, "vk" #name); \
	if (!vk.name) \
		return "vk" #name;
	GFXVK_DEVICE_FUNCTIONS(X)
	if (withSwapChain)
	{
		GFXVK_SWAPCHAIN_FUNCTIONS(X)
	}
#undef X
#define X(name) vk.name = (PFN_vk##name)vk.GetDeviceProcAddr(device, "vk" #name);
	GFXVK_OPTIONAL_DEVICE_FUNCTIONS(X)
#undef X
	return nullptr;
}
