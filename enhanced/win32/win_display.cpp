// P0102: a monitor's native size, as black-ops-2-decomp's enhanced/win32/win_display.cpp (its P0031). The largest mode a monitor
// lists is not it: drivers add larger ones that they scale down (DSR, VSR), and televisions list 4096 x 2160.
//
// The functions are looked up in user32: the exe doesn't import them.
#include "win_display.h"

#include <string.h>
#include <winuser.h>

namespace
{
#pragma pack(push, 4)
struct Header
{
	int type;
	unsigned int size;
	unsigned int adapterId[2];
	unsigned int id;
};
struct SourceName
{
	Header header;
	unsigned short name[32];  // "\\.\DISPLAY1"
};
struct PreferredMode
{
	Header header;
	unsigned int width;
	unsigned int height;
	unsigned int unknown1C;
	unsigned int targetMode[12];
};
struct Path
{
	unsigned int sourceAdapterId[2];
	unsigned int sourceId;
	unsigned int sourceMode;
	unsigned int sourceStatus;
	unsigned int targetAdapterId[2];
	unsigned int targetId;
	unsigned int target[9];
	unsigned int flags;
};
#pragma pack(pop)
static_assert(sizeof(SourceName) == 84 && sizeof(PreferredMode) == 80 && sizeof(Path) == 72, "DISPLAYCONFIG");
struct Mode
{
	unsigned long long unknown[8];
};
enum { ONLY_ACTIVE_PATHS = 2, GET_SOURCE_NAME = 1, GET_TARGET_PREFERRED_MODE = 3, DEFAULT_TO_PRIMARY = 1, PATHS = 32, MODES = 64 };

typedef HMONITOR (*MonitorFromWindow_t)(HWND window, DWORD flags);
typedef long (*QueryDisplayConfig_t)(unsigned int flags, unsigned int *pathCount, Path *paths, unsigned int *modeCount, Mode *modes, void *topology);
typedef long (*DisplayConfigGetDeviceInfo_t)(Header *request);

bool SameName(const unsigned short *wide, const char *name)
{
	for (int i = 0; i < 32; i++)
	{
		if (wide[i] != (unsigned char)name[i])
			return false;
		if (!name[i])
			return true;
	}
	return false;
}
}

bool Sys_NativeSize(int *width, int *height)
{
	const HMODULE user32 = GetModuleHandleA("user32.dll");
	if (!user32)
		return false;
	const MonitorFromWindow_t monitorFromWindow = (MonitorFromWindow_t)GetProcAddress(user32, "MonitorFromWindow");
	const QueryDisplayConfig_t queryDisplayConfig = (QueryDisplayConfig_t)GetProcAddress(user32, "QueryDisplayConfig");
	const DisplayConfigGetDeviceInfo_t getDeviceInfo =
		(DisplayConfigGetDeviceInfo_t)GetProcAddress(user32, "DisplayConfigGetDeviceInfo");
	if (!monitorFromWindow || !queryDisplayConfig || !getDeviceInfo)
		return false;
	MONITORINFOEXA info;
	memset(&info, 0, sizeof(info));
	info.info.cbSize = sizeof(info);
	if (!GetMonitorInfoA(monitorFromWindow(nullptr, DEFAULT_TO_PRIMARY), &info.info))
		return false;
	Path paths[PATHS];
	Mode modes[MODES];
	unsigned int pathCount = PATHS, modeCount = MODES;
	if (queryDisplayConfig(ONLY_ACTIVE_PATHS, &pathCount, paths, &modeCount, modes, nullptr) != 0)
		return false;
	for (unsigned int i = 0; i < pathCount && i < PATHS; i++)
	{
		SourceName source;
		memset(&source, 0, sizeof(source));
		source.header = {GET_SOURCE_NAME, sizeof(source), {paths[i].sourceAdapterId[0], paths[i].sourceAdapterId[1]}, paths[i].sourceId};
		if (getDeviceInfo(&source.header) != 0 || !SameName(source.name, info.szDevice))
			continue;
		PreferredMode preferred;
		memset(&preferred, 0, sizeof(preferred));
		preferred.header = {GET_TARGET_PREFERRED_MODE, sizeof(preferred), {paths[i].targetAdapterId[0], paths[i].targetAdapterId[1]}, paths[i].targetId};
		if (getDeviceInfo(&preferred.header) != 0 || !preferred.width || !preferred.height)
			continue;
		*width = (int)preferred.width;
		*height = (int)preferred.height;
		return true;
	}
	return false;
}
