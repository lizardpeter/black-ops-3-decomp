// The game's window on Vulkan: the monitors, exclusive fullscreen, changes of the video mode, the window's messages, and the
// renderer's end. Functions of r_init.cpp, r_videomode.cpp and win_wndproc.cpp (layer.h).
//
// Direct3D's swap chain does two things for fullscreen that Vulkan leaves to the game. It gives the monitor the mode asked for;
// here Windows is asked for it, for as long as the game wants it (CDS_FULLSCREEN: Windows takes it back by itself if the
// game ends, however it ends). And it has the monitor to itself; here the driver is asked for that (GfxVk_SetFullscreen).
// Both are done by the window's own thread, as the original has them done, so the window's size and the mode change together.

#include "disk_cache.h"
#include "layer.h"
#include "r_latency.h"

#include <string.h>

#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_videomode_bodies.h"
#include "universal/dvar.h"
#include "win32/win_wndproc_bodies.h"

namespace gfxvk
{
// ---- the monitors --------------------------------------------------------------------------------------------
// The monitors r_monitor counts, as DXGI numbers them: the primary one first, then in Windows' order. Whichever card they are
// on: a window can be shown on any.
unsigned int ListMonitors(DISPLAY_DEVICEA *monitors)
{
	unsigned int count = 0;
	for (int primary = 1; primary >= 0; primary--)
	{
		DISPLAY_DEVICEA display;
		memset(&display, 0, sizeof(display));
		display.cb = sizeof(display);
		for (unsigned int i = 0; count < DX_MAX_MONITORS && EnumDisplayDevicesA(nullptr, i, &display, 0); i++)
		{
			const bool shows = (display.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
				!(display.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER);
			if (shows && ((display.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0) == (primary != 0))
				monitors[count++] = display;
		}
	}
	return count;
}

bool CurrentMode(const char *device, DEVMODEA *mode)
{
	memset(mode, 0, sizeof(*mode));
	mode->dmSize = sizeof(*mode);
	return EnumDisplaySettingsA(device, ENUM_CURRENT_SETTINGS, mode) && mode->dmPelsWidth && mode->dmPelsHeight;
}

// The monitor r_monitor names: 0 and 1 are both the first.
static bool ChosenMonitor(DEVMODEA *mode)
{
	const int number = Dvar_GetInt(r_monitor);
	DISPLAY_DEVICEA monitors[DX_MAX_MONITORS];
	const unsigned int count = ListMonitors(monitors), chosen = number > 1 ? (unsigned int)number - 1 : 0;
	return chosen < count && CurrentMode(monitors[chosen].DeviceName, mode);
}

void sub_141DA9270(int *x, int *y, int *width, int *height)
{
	DEVMODEA mode;
	const bool found = ChosenMonitor(&mode);
	*x = found ? mode.dmPositionX : 0;
	*y = found ? mode.dmPositionY : 0;
	*width = found ? (int)mode.dmPelsWidth : GetSystemMetrics(SM_CXSCREEN);
	*height = found ? (int)mode.dmPelsHeight : GetSystemMetrics(SM_CYSCREEN);
}

void sub_141DA94D0()
{
	int x, y, width, height;
	gfxvk::sub_141DA9270(&x, &y, &width, &height);
	sub_141DA93E0(width, height, 0);
}

bool WindowMonitor(HWND window, MONITORINFOEXA *info)
{
	memset(info, 0, sizeof(*info));
	info->info.cbSize = sizeof(*info);
	return GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info->info) != 0;
}

// ---- fullscreen ------------------------------------------------------------------------------------------------
typedef LONG (*ChangeDisplaySettingsEx)(const char *device, DEVMODEA *mode, HWND window, DWORD flags, void *param);

// Not among the exe's own imports. The one that is, ChangeDisplaySettingsA, only reaches the primary monitor.
static LONG ChangeMode(const char *device, DEVMODEA *mode, DWORD flags)
{
	static ChangeDisplaySettingsEx change;
	if (!change)
		change = (ChangeDisplaySettingsEx)GetProcAddress(GetModuleHandleA("user32.dll"), "ChangeDisplaySettingsExA");
	return change ? change(device, mode, nullptr, flags, nullptr) : DISP_CHANGE_FAILED;
}

struct FullscreenMode
{
	char device[32];
	unsigned int width, height;
	unsigned int rate;             // 0: the fastest there is
};
static FullscreenMode s_wanted;    // written before the window's thread is sent the message, which is waited for
static struct
{
	bool held;                     // the game is in fullscreen
	bool changed;                  // in a mode that isn't the desktop's
	char device[32];
} s_display;                       // the window's thread's

static void RestoreMode()
{
	if (s_display.changed)
		ChangeMode(s_display.device, nullptr, 0);
	s_display.changed = false;
}

static unsigned int FastestRate(const char *device, unsigned int width, unsigned int height)
{
	unsigned int fastest = 0;
	DEVMODEA mode;
	memset(&mode, 0, sizeof(mode));
	mode.dmSize = sizeof(mode);
	for (unsigned int i = 0; EnumDisplaySettingsA(device, i, &mode); i++)
	{
		if (mode.dmPelsWidth == width && mode.dmPelsHeight == height && mode.dmBitsPerPel == 32 && mode.dmDisplayFrequency > fastest)
			fastest = mode.dmDisplayFrequency;
	}
	return fastest;
}

// Gives the monitor the mode asked for, or one of that size, or leaves the one it has; the window covers it, whichever it is.
static void EnterFullscreen()
{
	if (s_display.held && strcmp(s_display.device, s_wanted.device))
		RestoreMode();
	strcpy(s_display.device, s_wanted.device);
	const unsigned int rate = s_wanted.rate ? s_wanted.rate : FastestRate(s_wanted.device, s_wanted.width, s_wanted.height);
	DEVMODEA mode;
	const bool known = CurrentMode(s_wanted.device, &mode);
	if (!known || mode.dmPelsWidth != s_wanted.width || mode.dmPelsHeight != s_wanted.height || (rate && mode.dmDisplayFrequency != rate))
	{
		memset(&mode, 0, sizeof(mode));
		mode.dmSize = sizeof(mode);
		mode.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | (rate ? DM_DISPLAYFREQUENCY : 0);
		mode.dmBitsPerPel = 32;
		mode.dmPelsWidth = s_wanted.width;
		mode.dmPelsHeight = s_wanted.height;
		mode.dmDisplayFrequency = rate;
		LONG result = ChangeMode(s_wanted.device, &mode, CDS_FULLSCREEN);
		if (result != DISP_CHANGE_SUCCESSFUL && rate)
		{
			mode.dmFields &= ~(DWORD)DM_DISPLAYFREQUENCY;
			result = ChangeMode(s_wanted.device, &mode, CDS_FULLSCREEN);
		}
		s_display.changed |= result == DISP_CHANGE_SUCCESSFUL;
	}
	s_display.held = true;
	if (CurrentMode(s_wanted.device, &mode))
		SetWindowPos(win_hWnd, nullptr, mode.dmPositionX, mode.dmPositionY, (int)mode.dmPelsWidth, (int)mode.dmPelsHeight, SWP_FRAMECHANGED);
	GfxVk_SetFullscreen(MonitorFromWindow(win_hWnd, MONITOR_DEFAULTTONEAREST));
}

static void LeaveFullscreen()
{
	GfxVk_SetFullscreen(nullptr);
	RestoreMode();
	s_display.held = false;
}

// The monitor r_monitor names, or with 0 the one the window is on. Its number, from 1.
static int FullscreenMonitor(char *device)
{
	DISPLAY_DEVICEA monitors[DX_MAX_MONITORS];
	const unsigned int count = ListMonitors(monitors);
	unsigned int chosen = (unsigned int)Dvar_GetInt(r_monitor) - 1;
	MONITORINFOEXA info;
	if (chosen >= count && WindowMonitor(win_hWnd, &info))
	{
		chosen = 0;
		while (chosen < count && strcmp(monitors[chosen].DeviceName, info.szDevice))
			chosen++;
	}
	if (chosen >= count)
		chosen = 0;
	if (count)
		strcpy(device, monitors[chosen].DeviceName);
	return count ? (int)chosen + 1 : 0;
}

void sub_141DAC020()
{
	if (!dx_device || !dx_swapChain)
		return;
	const int number = FullscreenMonitor(s_wanted.device);
	if (number)
	{
		GfxWindowParms wndParms;
		sub_141DABB90(&wndParms);
		wndParms.monitor = number;
		DXGI_SWAP_CHAIN_DESC desc;
		sub_141DA7A00(&desc, &wndParms);  // the listed mode nearest to r_refreshRate
		const DXGI_RATIONAL rate = desc.BufferDesc.RefreshRate;
		s_wanted.width = desc.BufferDesc.Width;
		s_wanted.height = desc.BufferDesc.Height;
		s_wanted.rate = rate.Denominator ? (rate.Numerator + rate.Denominator / 2) / rate.Denominator : 0;
		SendMessageA(win_hWnd, WM_T7_SET_FULLSCREEN, 1, 0);
	}
	Dvar_SetInt(r_currentMonitor, number, DVAR_SOURCE_INTERNAL);
}

// ---- r_videomode.cpp ---------------------------------------------------------------------------------------------
struct VulkanDisplay
{
	// In a window the size has been set already (141DAB810). In fullscreen the mode is, and the window is put back over the monitor.
	static void ResizeTarget(const DXGI_SWAP_CHAIN_DESC *)
	{
		if (s_display.held)
			gfxvk::sub_141DAC020();
	}
	// Windows has changed the mode by the time it says so: nothing to wait for (B0118).
	static void WaitForDesktop()
	{
	}
	static void WindowCloses()
	{
		GfxVk_DetachWindow();
	}
	static void Shutdown()
	{
		R_VkShutdownLatency();
		GfxObject_Release((GfxObject *)dx_context);
		dx_context = nullptr;
		GfxObject_Release((GfxObject *)dx_device);
		dx_device = nullptr;
		GfxVkDiskCache_Close();  // the clean way out of the game: 142219A10 gets here before the process ends
		GfxVkPipelines_Shutdown();
		GfxObjects_Shutdown();
		GfxVk_Shutdown();
	}
};

void sub_141DAC790()
{
	videomode::CheckVideoMode<VulkanDisplay>();
}

void sub_141DAD310()
{
	videomode::ShutdownRenderer<VulkanDisplay>();
}

// ---- win_wndproc.cpp ----------------------------------------------------------------------------------------------
struct VulkanWindow
{
	static HRESULT Message(UINT message, WPARAM wParam, LPARAM)
	{
		if (message != WM_T7_SET_FULLSCREEN)
			return -1;                 // nobody sends the other two: the swap chain is the device's
		if (wParam)
			EnterFullscreen();
		else
			gfxvk::LeaveFullscreen();
		return 0;
	}
	static void LeaveFullscreen()
	{
		gfxvk::LeaveFullscreen();
	}
};

long long sub_1423F3CE0(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	return wndproc::WindowProcedure<VulkanWindow>(window, message, wParam, lParam);
}
}
