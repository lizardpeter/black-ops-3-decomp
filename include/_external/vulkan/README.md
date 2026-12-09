# Vulkan headers

`vulkan/vulkan_core.h`, `vulkan/vk_platform.h` and `vulkan/vk_video/` are the Khronos Group's Vulkan headers, version
1.3.275, unmodified (Copyright The Khronos Group Inc., SPDX `Apache-2.0`; the `vk_video` headers `Apache-2.0`). They
are build environment for the enhanced build's native renderer (enhanced/gfx_vk), not game source: the build has no
Vulkan SDK, and the renderer loads `vulkan-1.dll` itself and calls it through its own function table
(enhanced/gfx_vk/vk_api.h), so nothing here is linked.
