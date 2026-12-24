// Which renderer this run of the game uses (docs/menus.md): asked once by the loader, before it redirects anything.
#pragma once

enum GfxRendererChoice
{
	GFX_RENDERER_DIRECT3D,          // nothing asked for Vulkan
	GFX_RENDERER_VULKAN,            // Vulkan has started: gfxVk is ready
	GFX_RENDERER_VULKAN_FAILED,     // Direct3D: Vulkan can't start here, gfxVk.error says why
	GFX_RENDERER_VULKAN_CRASHED,    // Direct3D, this once: the last start on Vulkan ended before it had shown the game
};

// `asked` is the command line's +vulkan; without it the setting in the game's config.ini decides.
GfxRendererChoice GfxVk_ChooseRenderer(bool asked);
// The value of the "Vulkan" setting in config.ini's text
bool GfxVk_SettingIsOn(const char *text, unsigned int size);
// A frame has been given to the display. After enough of them the start counts as a good one.
void GfxVk_StartIsGood();
