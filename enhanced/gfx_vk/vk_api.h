// gfx_vk/vk_api.h: the Vulkan functions the native renderer calls.
//
// The enhanced build's renderer is Vulkan called directly (docs/vulkan.md): no Direct3D, and no layer that turns
// Direct3D calls into Vulkan ones. The build has no Vulkan SDK and links no import library: the loader
// (vulkan-1.dll, which the GPU driver installs) is opened at start-up and every function is fetched into this
// table, global functions first, then the instance's, then the device's (so device calls go straight to the
// driver, without the loader's dispatch).
#pragma once

#define VK_NO_PROTOTYPES
#include "_external/vulkan/vulkan/vulkan_core.h"

#define GFXVK_GLOBAL_FUNCTIONS(X) \
	X(CreateInstance) X(EnumerateInstanceExtensionProperties) X(EnumerateInstanceLayerProperties)

#define GFXVK_INSTANCE_FUNCTIONS(X) \
	X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) X(GetPhysicalDeviceFeatures2) \
	X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceMemoryProperties) \
	X(GetPhysicalDeviceFormatProperties) X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceProcAddr)

// VK_KHR_surface: only an instance made for a window has these
#define GFXVK_SURFACE_FUNCTIONS(X) \
	X(DestroySurfaceKHR) X(GetPhysicalDeviceSurfaceSupportKHR) X(GetPhysicalDeviceSurfaceCapabilitiesKHR) \
	X(GetPhysicalDeviceSurfaceFormatsKHR) X(GetPhysicalDeviceSurfacePresentModesKHR)

#define GFXVK_DEVICE_FUNCTIONS(X) \
	X(DestroyDevice) X(GetDeviceQueue) X(DeviceWaitIdle) X(QueueSubmit2) \
	X(AllocateMemory) X(FreeMemory) X(MapMemory) \
	X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) \
	X(CreateBufferView) X(DestroyBufferView) \
	X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) X(BindImageMemory) \
	X(CreateImageView) X(DestroyImageView) X(CreateSampler) X(DestroySampler) \
	X(CreateShaderModule) X(DestroyShaderModule) \
	X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreatePipelineLayout) X(DestroyPipelineLayout) \
	X(CreateDescriptorPool) X(DestroyDescriptorPool) X(ResetDescriptorPool) X(AllocateDescriptorSets) \
	X(UpdateDescriptorSets) \
	X(CreateGraphicsPipelines) X(CreateComputePipelines) X(DestroyPipeline) \
	X(CreateCommandPool) X(DestroyCommandPool) X(ResetCommandPool) X(AllocateCommandBuffers) \
	X(BeginCommandBuffer) X(EndCommandBuffer) X(CmdExecuteCommands) \
	X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(GetFenceStatus) \
	X(CreateSemaphore) X(DestroySemaphore) \
	X(CmdPipelineBarrier2) X(CmdBeginRendering) X(CmdEndRendering) \
	X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdBindVertexBuffers2) X(CmdBindIndexBuffer) \
	X(CmdSetViewport) X(CmdSetScissor) X(CmdSetStencilReference) X(CmdSetPrimitiveTopology) \
	X(CmdDraw) X(CmdDrawIndexed) X(CmdDrawIndirect) X(CmdDrawIndexedIndirect) \
	X(CmdDispatch) X(CmdDispatchIndirect) \
	X(CmdCopyBuffer) X(CmdCopyImage) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdBlitImage) \
	X(CmdResolveImage) X(CmdClearColorImage) X(CmdClearDepthStencilImage) X(CmdClearAttachments) \
	X(CmdFillBuffer) \
	X(CreateQueryPool) X(DestroyQueryPool) X(CmdBeginQuery) X(CmdEndQuery) X(CmdResetQueryPool) \
	X(GetQueryPoolResults)

// VK_KHR_swapchain: only a device made for a window has these
#define GFXVK_SWAPCHAIN_FUNCTIONS(X) \
	X(CreateSwapchainKHR) X(DestroySwapchainKHR) X(GetSwapchainImagesKHR) X(AcquireNextImageKHR) X(QueuePresentKHR)

struct VkApi
{
	PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
#define X(name) PFN_vk##name name;
	GFXVK_GLOBAL_FUNCTIONS(X)
	GFXVK_INSTANCE_FUNCTIONS(X)
	GFXVK_SURFACE_FUNCTIONS(X)
	GFXVK_DEVICE_FUNCTIONS(X)
	GFXVK_SWAPCHAIN_FUNCTIONS(X)
#undef X
};

extern VkApi vk;

// Each returns the name of the first function the loader, instance or device does not have, or null.
const char *GfxVk_LoadGlobalFunctions();
const char *GfxVk_LoadInstanceFunctions(VkInstance instance, bool withSurface);
const char *GfxVk_LoadDeviceFunctions(VkDevice device, bool withSwapChain);
