// P0092: Direct3D or Vulkan, chosen in the graphics options (docs/menus.md).
//
// The renderers are two sets of redirects and only one can be written, once. So the choice is made before either is, and
// "can Vulkan start?" is answered by starting it: the device made here is the one the renderer then uses
// (layer_startup.cpp). When it can't, the loader writes the Direct3D set and the game runs as if nothing had been asked.
//
// A driver can also take the process down, or the window can fail much later. Then the setting could not be turned off
// again: the menu that does it would never show. So a start that comes from the setting leaves a file until the game has
// been on the screen for a while. When the file is still there at the next start, that one uses Direct3D.
#include "renderer_choice.h"

#include "vk_device.h"
#include "vk_platform.h"

static const char kStarting[] = "vulkan_starting";
enum { GOOD_FRAMES = 100, SETTINGS_SIZE = 0x8000 };  // the game reads no more of config.ini either

static bool s_marked;
static int s_framesShown;

// ---- config.ini ------------------------------------------------------------------------------------------------
static bool IsBlank(char c)
{
	return c == ' ' || c == '\t' || c == '\r';
}

static bool IsKey(const char *at, const char *end)
{
	for (const char *key = "vulkan"; *key; key++, at++)
		if (at == end || (*at | 0x20) != *key)
			return false;
	return at == end || IsBlank(*at) || *at == '=';
}

// One `Vulkan = "1"` line; false for any other
static bool ReadLine(const char *at, const char *end, bool *on)
{
	while (at < end && IsBlank(*at))
		at++;
	if (!IsKey(at, end))
		return false;
	at += sizeof("vulkan") - 1;
	while (at < end && IsBlank(*at))
		at++;
	if (at == end || *at++ != '=')
		return false;
	while (at < end && (IsBlank(*at) || *at == '"'))
		at++;
	bool set = false;
	for (; at < end && *at >= '0' && *at <= '9'; at++)
		set |= *at != '0';
	*on = set;
	return true;
}

bool GfxVk_SettingIsOn(const char *text, unsigned int size)
{
	bool on = false, comment = false;
	const char *const end = text + size;
	for (const char *line = text; line < end;)
	{
		const char *stop = line;
		while (stop < end && *stop != '\n')
			stop++;
		const bool inside = comment;
		for (const char *at = line; at + 1 < stop; at++)
		{
			if (!comment && at[0] == '/' && at[1] == '/')
				break;
			if (at[0] == (comment ? '*' : '/') && at[1] == (comment ? '/' : '*'))
			{
				comment = !comment;
				at++;
			}
		}
		if (!inside)
			ReadLine(line, stop, &on);  // the last one counts, as for the game
		line = stop + 1;
	}
	return on;
}

// ---- the file that says a start is under way ----------------------------------------------------------------------
static bool LastStartFailed()
{
	GfxVkFile *file = GfxVkPlatform_OpenFile(kStarting, GFXVK_FILE_READ);
	if (!file)
		return false;
	GfxVkPlatform_CloseFile(file);
	GfxVkPlatform_DeleteFile(kStarting);
	return true;
}

static void Mark()
{
	GfxVkFile *file = GfxVkPlatform_OpenFile(kStarting, GFXVK_FILE_REPLACE);
	s_marked = file != nullptr;
	if (file)
		GfxVkPlatform_CloseFile(file);
}

static void Unmark()
{
	if (s_marked)
		GfxVkPlatform_DeleteFile(kStarting);
	s_marked = false;
}

void GfxVk_StartIsGood()
{
	if (s_marked && ++s_framesShown >= GOOD_FRAMES)
		Unmark();
}

// ---- the choice ------------------------------------------------------------------------------------------------
GfxRendererChoice GfxVk_ChooseRenderer(bool asked)
{
	s_marked = false;
	s_framesShown = 0;
	if (!asked)
	{
		char *text = (char *)GfxVkPlatform_Alloc(SETTINGS_SIZE);
		const bool on = text && GfxVk_SettingIsOn(text, GfxVkPlatform_ReadSettings(text, SETTINGS_SIZE - 1));
		GfxVkPlatform_Free(text);
		if (!on)
			return GFX_RENDERER_DIRECT3D;
		if (LastStartFailed())
			return GFX_RENDERER_VULKAN_CRASHED;
		Mark();
	}
	const GfxVkInitParms parms = {true, false};
	if (GfxVk_Init(&parms))
		return GFX_RENDERER_VULKAN;
	GfxVk_Shutdown();
	Unmark();
	return GFX_RENDERER_VULKAN_FAILED;
}
