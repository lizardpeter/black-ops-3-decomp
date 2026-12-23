// gfx_vk/gfx_format.h: texel formats. The engine's data (images, vertex types, render targets) names them by DXGI number.
#pragma once

#include "vk_device.h"

struct GfxVkFormatBlock
{
	u32 bytes, width, height;      // of a texel, or of a compressed format's 4x4 block; 0 bytes: not known
};
GfxVkFormatBlock GfxVkFormat_Block(VkFormat format);
VkExtent3D GfxVkImage_LevelExtent(const GfxVkImage *image, u32 level);
VkDeviceSize GfxVkImage_LevelSize(const GfxVkImage *image, u32 level, const GfxVkFormatBlock *block);

// The Vulkan format with the same bits and meaning, VK_FORMAT_UNDEFINED when there is none. A typeless format gives what
// its texture is made as (views name their own format), a depth format's readable twin the depth format: Vulkan reads
// depth through the depth format itself.
VkFormat GfxVkFormat_FromDxgi(u32 dxgi);
bool GfxVkFormat_IsTypeless(u32 dxgi);
bool GfxVkFormat_IsInteger(VkFormat format);
// What a view in a DXGI format reads: which of a depth image's two parts, and where its channels come from.
VkImageAspectFlags GfxVkFormat_ReadAspect(const GfxVkImage *image, u32 dxgi);
VkComponentMapping GfxVkFormat_Components(u32 dxgi);
