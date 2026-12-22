// The renderer's start on Vulkan: the device, the monitors and their modes, the window's swap chain, and everything made
// before the first frame. Functions of r_device.cpp, r_startup.cpp and r_init.cpp (layer.h).
//
// The game's window never enters exclusive fullscreen: r_fullscreen 1 becomes 2, a window that covers the monitor, which the
// display is handed to in the same way (docs/presentation.md). So the modes only say which resolutions to offer.

#include "layer.h"

#include <stdlib.h>
#include <string.h>

#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_device.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_startup.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/rb_backend.h"
#include "universal/dvar.h"
#include "vk_platform.h"

extern const bool s_constantBufferUsed[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferUsed");
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

namespace gfxvk
{
// ---- the monitors --------------------------------------------------------------------------------------------
enum
{
	MODE_WIDTH_MIN = 800,
	MODE_HEIGHT_MIN = 600,
	CONSTANTS_VARIANT_PLAIN = 2,   // the shaders without a maker's extensions
};

// The monitors r_monitor counts, as DXGI numbers them: the primary one first, then in Windows' order. Whichever card they are
// on: a window can be shown on any.
static unsigned int ListMonitors(DISPLAY_DEVICEA *monitors)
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

static bool CurrentMode(const char *device, DEVMODEA *mode)
{
	memset(mode, 0, sizeof(*mode));
	mode->dmSize = sizeof(*mode);
	return EnumDisplaySettingsA(device, ENUM_CURRENT_SETTINGS, mode) && mode->dmPelsWidth && mode->dmPelsHeight;
}

static DXGI_MODE_DESC ModeOf(const DEVMODEA *from)
{
	DXGI_MODE_DESC mode;
	memset(&mode, 0, sizeof(mode));
	mode.Width = from->dmPelsWidth;
	mode.Height = from->dmPelsHeight;
	// 0 and 1 stand for the hardware's own rate
	mode.RefreshRate.Numerator = from->dmDisplayFrequency > 1 ? from->dmDisplayFrequency : 60;
	mode.RefreshRate.Denominator = 1;
	mode.Format = (DXGI_FORMAT)DXGI_FORMAT_R8G8B8A8_UNORM;
	return mode;
}

// A monitor's modes, sorted, each once. One with none large enough offers the size it has now, so there is always one (the
// original reads outside its list then, B0117).
static DXGI_MODE_DESC *ListModes(const char *device, unsigned int *count)
{
	DEVMODEA found;
	unsigned int room = 0;
	memset(&found, 0, sizeof(found));
	found.dmSize = sizeof(found);
	while (EnumDisplaySettingsA(device, room, &found))
		room++;
	DXGI_MODE_DESC *modes = (DXGI_MODE_DESC *)GfxVkPlatform_Alloc((room + 1) * sizeof(DXGI_MODE_DESC));
	*count = 0;
	if (!modes)
		return nullptr;
	unsigned int used = 0;
	for (unsigned int i = 0; i < room && EnumDisplaySettingsA(device, i, &found); i++)
	{
		if (found.dmBitsPerPel == 32 && found.dmPelsWidth >= MODE_WIDTH_MIN && found.dmPelsHeight >= MODE_HEIGHT_MIN)
			modes[used++] = ModeOf(&found);
	}
	if (!used)
	{
		if (!CurrentMode(device, &found))
		{
			found.dmPelsWidth = (DWORD)dx_desktopWidth;
			found.dmPelsHeight = (DWORD)dx_desktopHeight;
		}
		modes[used++] = ModeOf(&found);
	}
	qsort(modes, used, sizeof(DXGI_MODE_DESC), sub_141DAA730);
	for (unsigned int i = 0; i < used; i++)
	{
		if (!*count || memcmp(&modes[*count - 1], &modes[i], sizeof(DXGI_MODE_DESC)))
			modes[(*count)++] = modes[i];
	}
	return modes;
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

static bool WindowMonitor(HWND window, MONITORINFOEXA *info)
{
	memset(info, 0, sizeof(*info));
	info->info.cbSize = sizeof(*info);
	return GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info->info) != 0;
}

// Nothing to enter: only which monitor the window is on is noted, 0 when it isn't known.
void sub_141DAC020()
{
	if (!dx_device || !dx_swapChain)
		return;
	MONITORINFOEXA info;
	int number = 0;
	if (WindowMonitor(win_hWnd, &info))
	{
		DISPLAY_DEVICEA monitors[DX_MAX_MONITORS];
		const unsigned int count = ListMonitors(monitors);
		for (unsigned int i = 0; i < count && !number; i++)
		{
			if (!strcmp(monitors[i].DeviceName, info.szDevice))
				number = (int)i + 1;
		}
	}
	Dvar_SetInt(r_currentMonitor, number, DVAR_SOURCE_INTERNAL);
}

// ---- r_device.cpp: the device ----------------------------------------------------------------------------------
static int CardMegabytes()
{
	VkDeviceSize most = 0;
	for (u32 i = 0; i < gfxVk.memory.memoryHeapCount; i++)
	{
		const VkMemoryHeap *heap = &gfxVk.memory.memoryHeaps[i];
		if ((heap->flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && heap->size > most)
			most = heap->size;
	}
	return (int)(most >> 20);
}

// One GPU draws every frame, and no maker's driver library is asked anything.
void sub_141DAA790()
{
	dx_desktopWidth = GetSystemMetrics(SM_CXSCREEN);
	dx_desktopHeight = GetSystemMetrics(SM_CYSCREEN);
	DISPLAY_DEVICEA monitors[DX_MAX_MONITORS];
	dx_monitorCount = (int)ListMonitors(monitors);
	if (!dx_monitorCount)
		sub_141DA7670(va("No monitor found."));
	const GfxVkInitParms parms = {true, false};
	GfxContext *context = GfxVk_Init(&parms) ? GfxContext_Create() : nullptr;
	GfxDeviceObject *device = context ? GfxDeviceObject_Create() : nullptr;
	if (!device)
		sub_141DA7670(va("Vulkan could not be started: %s", gfxVk.error));
	context->BeginFrame();
	dx_device = device;
	dx_context = context;
	const u32 maker = gfxVk.properties.vendorID;
	dx_vendor = maker == 0x1002 ? 2 : maker == 0x10DE ? 1 : maker == 0x8086 ? 3 : 0;
	dx_gpuCount = 1;
	dx_gpuCountDetected = 1;
	unk_1486F0F5C = CONSTANTS_VARIANT_PLAIN;
	dx_nvapiInitialized = false;
	dx_stereoActivated = false;
	for (int i = 0; i < dx_monitorCount; i++)
		dx_modes[i] = ListModes(monitors[i].DeviceName, &dx_modeCount[i]);
	Dvar_SetInt(r_monitorCount, dx_monitorCount, DVAR_SOURCE_INTERNAL);
	startup::ChooseSettings(gfxVk.properties.deviceName, CardMegabytes());
	if (Dvar_GetInt(r_fullscreen) == 1)
		Dvar_SetInt(r_fullscreen, 2, DVAR_SOURCE_INTERNAL);
}

// ---- r_init.cpp: the window's swap chain -----------------------------------------------------------------------
HRESULT sub_141DAB250(const GfxWindowParms *wndParms)
{
	dx_desktopWidth = GetSystemMetrics(SM_CXSCREEN);
	dx_desktopHeight = GetSystemMetrics(SM_CYSCREEN);
	if (!GfxVk_AttachWindow(wndParms->hwnd))
		sub_141DA7670(va("Vulkan could not use the window: %s", gfxVk.error));
	dx_swapChain = GfxSwapChainObject_Create();
	MONITORINFOEXA info;
	if (WindowMonitor(wndParms->hwnd, &info))
	{
		dx_monitorWidth = info.info.rcMonitor.right - info.info.rcMonitor.left;
		dx_monitorHeight = info.info.rcMonitor.bottom - info.info.rcMonitor.top;
	}
	else
	{
		dx_monitorWidth = dx_desktopWidth;
		dx_monitorHeight = dx_desktopHeight;
	}
	dx_monitorSizeKnown = dx_monitorWidth > 0 && dx_monitorHeight > 0;
	gfxvk::sub_141DAC020();
	for (unsigned int i = 0; i < 12; i++)
		dx_constantBuffers[i] = s_constantBufferUsed[i] ? GfxBufferObject_Create(s_constantBufferSize[i], true, nullptr) : nullptr;
	gfxvk::sub_141DAB1C0(dx_context);
	RAWINPUTDEVICE rawMouse;
	rawMouse.usUsagePage = HID_USAGE_PAGE_GENERIC;
	rawMouse.usUsage = HID_USAGE_GENERIC_MOUSE;
	rawMouse.dwFlags = RIDEV_INPUTSINK;
	rawMouse.hwndTarget = win_hRawInputWnd;
	RegisterRawInputDevices(&rawMouse, 1, sizeof(rawMouse));
	return 0;
}

// ---- r_startup.cpp: what is made before the first frame ----------------------------------------------------------
struct VulkanDevice
{
	struct Lock
	{
	};

	static void CreateBuffer(const D3D11_BUFFER_DESC *desc, void **buffer)
	{
		*buffer = GfxBufferObject_Create(desc->ByteWidth, desc->Usage == D3D11_USAGE_DYNAMIC, nullptr);
	}
	static void CreateStructuredView(void *buffer, unsigned int, void **view)
	{
		GfxBufferObject *object = GfxObject_As<GfxBufferObject>(buffer);
		*view = object ? GfxViewObject_CreateBuffer(object, VK_FORMAT_UNDEFINED, 0, object->size, false) : nullptr;
	}
	static GfxTextureObject *TextureOf(const GfxImage *image)
	{
		GfxViewObject *view = GfxObject_As<GfxViewObject>(image->texture);
		return view ? (GfxTextureObject *)GfxObject_Check(view->resource, GFXOBJ_TEXTURE) : nullptr;
	}
	// With the loads, which go to the GPU before anything that reads them.
	static void CopyWhite(const GfxImage *white, const GfxImage *whiteArray, Lock *)
	{
		GfxTextureObject *from = TextureOf(white), *to = TextureOf(whiteArray);
		for (u32 slice = 0; from && to && slice < 3; slice++)
			GfxVkImage_LoadLevels(&to->image, 0, &from->image, 0, 1, slice);
	}
	static void Unlock(Lock *)
	{
	}
	static void CreateGlyphStaging(unsigned int)
	{
	}
	static void SetTriangles()     // a pipeline says it for itself
	{
	}
};

void sub_141DC9950()
{
	startup::CreateMeshBuffers<VulkanDevice>();
}

void R_InitLightingData()
{
	startup::CreateFrontendBuffers<VulkanDevice>();
}

void sub_141E07710()
{
	startup::CreateDrawBuffers<VulkanDevice>();
}

// No texture for the CPU to write glyphs to first: they are written to the frame's upload memory.
bool FontCache_Init()
{
	return startup::StartFontCache<VulkanDevice>();
}

bool sub_141DA7EB0()
{
	gfxvk::R_CreateRWTexture(&unk_14FEB3A30, (GfxRWTexture *)&unk_14FE33198, 32, 32, 32, 1, IMAGE_3D, DXGI_FORMAT_R11G11B10_FLOAT,
		"colorLUT3DLinear");
	startup::CreateParticleBuffers();
	sub_141DCDA90(vidConfig_sceneWidth, vidConfig_sceneHeight, vidConfig_displayWidth, vidConfig_displayHeight, false, false);
	gfxvk::FontCache_Init();
	startup::ResetStreaming();
	if (!unk_143B1F343)
		gfxvk::sub_141DC9950();
	startup::CreateDynamicBuffers();
	if (!unk_143B1F343)
		startup::CreateNoise();
	unk_1486F0F58 = 0;
	for (void *&fence : unk_1486F0F18)
	{
		fence = GfxQueryObject_Create();
		if (!fence)
			return false;
	}
	for (GfxCorona &corona : unk_1484B08C0)
	{
		for (int j = 0; j < 2; j++)
		{
			corona.queries[j] = GfxQueryObject_Create();
			corona.asked[j] = 0;
		}
	}
	unk_1548A2C88 = _PMem_Alloc(0xA0000, 16, nullptr, 2);
	return true;
}

bool sub_141DAB5A0(const GfxWindowParms *wndParms)
{
	return startup::StartRenderer<VulkanDevice>(wndParms);
}
}
