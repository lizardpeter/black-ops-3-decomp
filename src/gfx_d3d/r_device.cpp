// Finding the video card and making the device: the drivers' own interfaces (NVIDIA's NvAPI, AMD's extension and ADL), the
// monitors' display modes, and how much video memory there is. The original's names and source file are not known.

#include "gfx_d3d/r_device.h"

#include <dxgi.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_present.h"
#include "universal/dvar.h"

extern "C" int sscanf(const char *text, const char *format, ...);

// Whether the driver's answer about an extension means it is there: major version 0 is no, 1 needs a minor of 2 or more
static bool HasVersion(const unsigned int *version)
{
	return version[0] && (version[0] != 1 || version[1] >= 2);
}

// Asks a driver object for something of its own and lets go of it when it isn't there. AMD's Release is their method 1.
static void ReleaseAmd(void **object)
{
	if (*object)
	{
		ComCall<unsigned int>(*object, AMD_Release);
		*object = nullptr;
	}
}

// 141DA8D60  gfx_d3d (file unknown)
// AMD's driver extension, when the driver has it: overlapping writes (interface 15), shader intrinsics (21, when r_... says so),
// and several GPUs (20), which gives their number. True when the extension is there.
bool sub_141DA8D60(void *device)
{
	unk_1486F0E60 = nullptr;
	unk_1486F0E68 = nullptr;
	unk_1486F0E70 = nullptr;
	unk_1486F0E78 = nullptr;
	const HMODULE driver = GetModuleHandleA("atidxx64.dll");
	if (!driver)
		return false;
	typedef int (*AmdDxExtCreate11)(void *device, void **extension);
	const AmdDxExtCreate11 create = (AmdDxExtCreate11)GetProcAddress(driver, "AmdDxExtCreate11");
	if (!create)
		return false;
	void *extension;
	if (create(device, &extension) < 0 || !extension)
		return false;
	unsigned int version[2];
	if (ComCall<int>(extension, AMD_GetVersion, version) < 0 || !HasVersion(version))
	{
		ComCall<unsigned int>(extension, AMD_Release);
		return false;
	}
	unk_1486F0E60 = extension;
	unk_1486F0E68 = ComCall<void *>(extension, AMD_GetExtension, 15u);
	if (unk_1486F0E68)
	{
		if (ComCall<int>(unk_1486F0E68, 5, version) < 0 || !HasVersion(version))
			ReleaseAmd(&unk_1486F0E68);
	}
	if (Dvar_GetBool(unk_1486BF140))
	{
		unk_1486F0E70 = ComCall<void *>(extension, AMD_GetExtension, 21u);
		if (unk_1486F0E70)
		{
			if (ComCall<int>(unk_1486F0E70, 4, 0x41534900u) == 0)
			{
				unk_1486F0F5C = 4;
				ComCall<void>(unk_1486F0E70, 5);
			}
		}
	}
	unk_1486F0E78 = ComCall<void *>(extension, AMD_GetExtension, 20u);
	if (unk_1486F0E78)
	{
		const unsigned int gpuCount = ComCall<unsigned int>(unk_1486F0E78, 9);
		if (gpuCount > 1)
		{
			ComCall<void>(unk_1486F0E78, 4);
			dx_gpuCount = (int)gpuCount;
			dx_gpuCountDetected = (int)gpuCount;
			return true;
		}
		dx_gpuCount = 1;
		dx_gpuCountDetected = 1;
		ReleaseAmd(&unk_1486F0E78);
	}
	return true;
}

enum
{
	NVIDIA_WANTED_DRIVER = 35878,  // 358.78
	AMD_WANTED_DRIVER = 150020,    // 15.20
	MAX_GPUS = 4,
};

// 141DA8FC0  gfx_d3d (file unknown)
// What the maker's driver library says: its version, kept in a dvar (one that is too old, and wasn't the last time, brings up the
// question to update it), and which of NVIDIA's GPUs the adapter is, or how many of AMD's work together.
void sub_141DA8FC0(const DXGI_ADAPTER_DESC *adapter)
{
	unk_1486F0E58 = nullptr;
	dx_gpuCount = 1;
	dx_gpuCountDetected = 1;
	unk_1486F0F5C = 2;
	if (dx_vendor == 1)
	{
		dx_nvapiInitialized = NvAPI_Initialize() == 0;
		if (!dx_nvapiInitialized)
			return;
		unsigned int version;
		char branch[64];
		if (NvAPI_SYS_GetDriverAndBranchVersion(&version, branch) == 0)
		{
			const int last = Dvar_GetInt(unk_1486BF0E8);
			if (version < NVIDIA_WANTED_DRIVER && last != (int)version)
				sub_141DA8F50();
			Dvar_SetInt(unk_1486BF0E8, (int)version, DVAR_SOURCE_INTERNAL);
		}
		void *gpus[64];
		unsigned int count = 0;
		if (NvAPI_EnumPhysicalGPUs(gpus, &count) != 0 || !count)
			return;
		for (unsigned int i = 0; i < count; i++)
		{
			void *gpuAdapter = nullptr;
			sub_14002DBB0(gpus[i], &gpuAdapter);
			if (!gpuAdapter)
				continue;
			DXGI_ADAPTER_DESC desc;
			ComCall<HRESULT>(gpuAdapter, ADAPTER_GetDesc, &desc);
			ComCall<unsigned long>(gpuAdapter, UNK_Release);
			if (desc.AdapterLuid.LowPart == adapter->AdapterLuid.LowPart && desc.AdapterLuid.HighPart == adapter->AdapterLuid.HighPart)
			{
				unk_1486F0E58 = gpus[i];
				return;
			}
		}
	}
	else if (dx_vendor == 2 && sub_140007E50() == 1)
	{
		unsigned int primary = 0;
		DISPLAY_DEVICEA display;
		display.cb = sizeof(display);
		unsigned int i = 0;
		BOOL found = EnumDisplayDevicesA(nullptr, 0, &display, 0);
		while (found)
		{
			if (display.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
			{
				primary = i;
				break;
			}
			i++;
			found = EnumDisplayDevicesA(nullptr, i, &display, 0);
		}
		char versions[0x300];
		memset(versions, 0, sizeof(versions));
		if (sub_140008080(versions) == 1)
		{
			int major, minor, build;
			sscanf(versions, "%i.%i.%i", &major, &minor, &build);
			const int version = major * 10000 + minor;
			const int last = Dvar_GetInt(unk_1486BEF90);
			if (version < AMD_WANTED_DRIVER && last != version)
				sub_141DA8F50();
			Dvar_SetInt(unk_1486BEF90, version, DVAR_SOURCE_INTERNAL);
		}
		int count = 1;
		if (sub_140007D90(primary, &count) == 1)
			dx_gpuCount = dx_gpuCountDetected = count > MAX_GPUS ? (int)MAX_GPUS : count;
		sub_140007FF0();
	}
}

enum
{
	MODE_WIDTH_MIN = 800,
	MODE_HEIGHT_MIN = 600,
	WINDOWS_10_1607 = 14393,
};

// The modes of one monitor, in memory of their own. Over a remote desktop, where DXGI has none, the desktop's size and 1600 x 900.
static DXGI_MODE_DESC *ListModes(void *output, unsigned int *count)
{
	*count = 0;
	const HRESULT hr = ComCall<HRESULT>(output, OUTPUT_GetDisplayModeList, (unsigned int)DXGI_FORMAT_R8G8B8A8_UNORM,
	                                    (unsigned int)DXGI_ENUM_MODES_SCALING, count, (DXGI_MODE_DESC *)nullptr);
	if (hr >= 0)
	{
		DXGI_MODE_DESC *modes = (DXGI_MODE_DESC *)operator new(*count * sizeof(DXGI_MODE_DESC));
		if (ComCall<HRESULT>(output, OUTPUT_GetDisplayModeList, (unsigned int)DXGI_FORMAT_R8G8B8A8_UNORM,
		                     (unsigned int)DXGI_ENUM_MODES_SCALING, count, modes) < 0)
			*count = 0;
		return modes;
	}
	if (hr != DXGI_ERROR_NOT_CURRENTLY_AVAILABLE)
	{
		*count = 0;
		return nullptr;
	}
	if (!GetSystemMetrics(SM_REMOTESESSION))
		return nullptr;
	DEVMODEA desktop;
	desktop.dmSize = sizeof(desktop);
	*count = 2;
	DXGI_MODE_DESC *modes = (DXGI_MODE_DESC *)operator new(2 * sizeof(DXGI_MODE_DESC));
	if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &desktop))
	{
		modes[0].Width = desktop.dmPelsWidth;
		modes[0].Height = desktop.dmPelsHeight;
		modes[0].Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		modes[0].RefreshRate.Numerator = 60;
		modes[0].RefreshRate.Denominator = 1;
		modes[0].ScanlineOrdering = (DXGI_MODE_SCANLINE_ORDER)1;
		modes[0].Scaling = (DXGI_MODE_SCALING)1;
		modes[1] = modes[0];
		modes[1].Width = 1600;
		modes[1].Height = 900;
	}
	return modes;
}

static bool TooSmall(const DXGI_MODE_DESC *mode)
{
	return mode->Width < MODE_WIDTH_MIN || mode->Height < MODE_HEIGHT_MIN;
}

static float Rate(const DXGI_MODE_DESC *mode)
{
	return (float)mode->RefreshRate.Numerator / (float)mode->RefreshRate.Denominator;
}

// Of two modes alike in size and rate, whether the second is the one to keep: progressive before anything, anything before
// interlaced for an unspecified one, and of two with the same scanning the one without scaling.
static bool SecondIsBetter(const DXGI_MODE_DESC *first, const DXGI_MODE_DESC *second)
{
	if (first->ScanlineOrdering == second->ScanlineOrdering)
		return second->Scaling == DXGI_MODE_SCALING_UNSPECIFIED;
	if (second->ScanlineOrdering == 1)
		return true;
	return (unsigned int)first->ScanlineOrdering > 1 && second->ScanlineOrdering == 0;
}

// Part of 141DAA790: a monitor has no mode left. The original doesn't look.
void R_NoModes(unsigned int)
{
}

// Drops a monitor's modes under 800 x 600, sorts the rest, and keeps one of each size and rate. A monitor left without any
// makes the original read before its list (B0117).
static void TidyModes(unsigned int monitor)
{
	DXGI_MODE_DESC *out = dx_modes[monitor];
	DXGI_MODE_DESC *const end = out + dx_modeCount[monitor];
	while (out != end && !TooSmall(out))
		out++;
	if (out != end)
	{
		for (DXGI_MODE_DESC *mode = out + 1; mode != end; mode++)
		{
			if (!TooSmall(mode))
				*out++ = *mode;
		}
	}
	dx_modeCount[monitor] = (unsigned int)(out - dx_modes[monitor]);
	if (!dx_modeCount[monitor])
		R_NoModes(monitor);
	qsort(dx_modes[monitor], dx_modeCount[monitor], sizeof(DXGI_MODE_DESC), sub_141DAA730);
	unsigned int i = 0;
	if (dx_modeCount[monitor] == 1)
		return;
	do
	{
		DXGI_MODE_DESC *first = &dx_modes[monitor][i];
		DXGI_MODE_DESC *second = &dx_modes[monitor][i + 1];
		if (first->Width != second->Width || first->Height != second->Height || !(Rate(first) == Rate(second)))
		{
			i++;
			continue;
		}
		const unsigned int left = --dx_modeCount[monitor] - i;
		if (SecondIsBetter(first, second))
			memmove(first, second, left * (unsigned long long)sizeof(DXGI_MODE_DESC));
		else
			memmove(second, &dx_modes[monitor][i + 2], (left - 1) * (unsigned long long)sizeof(DXGI_MODE_DESC));
	} while (i < dx_modeCount[monitor] - 1);
}

// NVIDIA's shader extensions, on the slot 0, when the driver has all seven the game's shaders use
static void UseNvidiaShaderExtensions()
{
	bool has[7] = {};
	static const int codes[7] = {1, 3, 4, 5, 6, 7, 8};
	for (int i = 0; i < 7; i++)
		NvAPI_D3D11_IsNvShaderExtnOpCodeSupported(dx_device, codes[i], &has[i]);
	for (bool there : has)
	{
		if (!there)
			return;
	}
	NvAPI_D3D11_SetNvShaderExtnSlot(dx_device, 0);
	unk_1486F0F5C = 3;
}

// 141DAA790  gfx_d3d (file unknown)
// Makes the device on the first adapter that gives one and has a monitor. The monitors' modes are listed, the maker's driver is
// asked about its extensions and how many GPUs work together, the frame latency is set (r_maxFrameLatency, raised to the
// number of GPUs), and the card's name and memory are kept: its share for each GPU, where Windows is too old to give the
// whole. The first time on a card the settings are chosen for it. No card, or no mode of 800 x 600, ends the game.
void sub_141DAA790()
{
	dx_desktopWidth = GetSystemMetrics(SM_CXSCREEN);
	dx_desktopHeight = GetSystemMetrics(SM_CYSCREEN);
	void *factory;
	if (CreateDXGIFactory1(IID_IDXGIFactory1, &factory) < 0)
		return;
	void *adapter;
	for (unsigned int i = 0; ComCall<HRESULT>(factory, FACTORY_EnumAdapters1, i, &adapter) >= 0; i++)
	{
		void *device;
		void *context;
		unsigned int level;
		if (D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &unk_14311AACC, 1, D3D11_SDK_VERSION, &device, &level,
		                      &context) < 0)
		{
			ComCall<unsigned long>(adapter, UNK_Release);
			continue;
		}
		dx_monitorCount = 0;
		do
		{
			void *output = nullptr;
			if (ComCall<HRESULT>(adapter, ADAPTER_EnumOutputs, dx_monitorCount, &output) < 0)
				break;
			DXGI_OUTPUT_DESC outputDesc;
			ComCall<HRESULT>(output, OUTPUT_GetDesc, &outputDesc);
			unsigned int count;
			DXGI_MODE_DESC *modes = ListModes(output, &count);
			dx_modeCount[dx_monitorCount] = count;
			dx_modes[dx_monitorCount] = modes;
			ComCall<unsigned long>(output, UNK_Release);
			dx_monitorCount++;
		} while ((unsigned int)dx_monitorCount < DX_MAX_MONITORS);
		if (!dx_monitorCount)
		{
			ComCall<unsigned long>(adapter, UNK_Release);
			ComCall<unsigned long>(device, UNK_Release);
			ComCall<unsigned long>(context, UNK_Release);
			continue;
		}
		DXGI_ADAPTER_DESC desc;
		ComCall<HRESULT>(adapter, ADAPTER_GetDesc, &desc);
		dx_vendor = desc.VendorId == 0x1002 ? 2 : desc.VendorId == 0x10DE ? 1 : desc.VendorId == 0x8086 ? 3 : 0;
		sub_141DA8FC0(&desc);
		dx_device = device;
		dx_context = context;
		if (dx_vendor == 1)
		{
			dx_gpuCount = 1;
			if (dx_nvapiInitialized)
			{
				NV_GET_CURRENT_SLI_STATE sliState;
				sliState.version = NV_GET_CURRENT_SLI_STATE_VER1;
				if (NvAPI_D3D_GetCurrentSLIState(dx_device, &sliState) == 0)
					dx_gpuCount = (int)sliState.numAFRGroups > MAX_GPUS ? (int)MAX_GPUS : (int)sliState.numAFRGroups;
				if (NvAPI_Stereo_CreateHandleFromIUnknown(dx_device, &dx_stereoHandle) == 0)
				{
					unsigned char on;
					NvAPI_Stereo_IsActivated(dx_stereoHandle, &on);
					dx_stereoActivated = on != 0;
				}
				else
				{
					dx_stereoActivated = false;
				}
				if (!unk_1486F0F00)
					UseNvidiaShaderExtensions();
			}
		}
		else if (dx_vendor == 2 && !unk_1486F0F00)
		{
			sub_141DA8D60(dx_device);
		}
		void *dxgiDevice = nullptr;
		ComCall<HRESULT>(dx_device, UNK_QueryInterface, &IID_IDXGIDevice1, &dxgiDevice);
		if (dxgiDevice)
		{
			int latency = Dvar_GetInt(r_maxFrameLatency);
			if (latency)
				latency = dx_gpuCount < latency ? latency : dx_gpuCount;
			ComCall<HRESULT>(dxgiDevice, DEVICE1_SetMaximumFrameLatency, latency);
			ComCall<unsigned long>(dxgiDevice, UNK_Release);
		}
		char name[512];
		wcstombs(name, desc.Description, sizeof(name));
		int megabytes = (int)(desc.DedicatedVideoMemory >> 20);
		OSVERSIONINFOA windows;
		windows.dwOSVersionInfoSize = sizeof(windows);
		windows.dwMajorVersion = 0;
		windows.dwMinorVersion = 0;
		windows.dwBuildNumber = 0;
		windows.dwPlatformId = 0;
		memset(windows.szCSDVersion, 0, sizeof(windows.szCSDVersion));
		GetVersionExA(&windows);
		if ((dx_vendor != 1 && windows.dwMajorVersion < 10) || (windows.dwMajorVersion == 10 && windows.dwBuildNumber < WINDOWS_10_1607))
			megabytes /= dx_gpuCount;
		startup::ChooseSettings(name, megabytes);
		ComCall<unsigned long>(adapter, UNK_Release);
		break;
	}
	if (factory)
		ComCall<unsigned long>(factory, UNK_Release);
	if (!dx_monitorCount)
		sub_141DA7670(va("No valid DX11 video card found."));
	unsigned int modes = 0;
	for (unsigned int i = 0; i < (unsigned int)dx_monitorCount; i++)
	{
		TidyModes(i);
		modes += dx_modeCount[i];
		if (!dx_modeCount[i])
			dx_monitorCount = (int)i;
	}
	if (!modes)
		sub_141DA7670(va("No valid resolutions of %i x %i or above found", MODE_WIDTH_MIN, MODE_HEIGHT_MIN));
	Dvar_SetInt(r_monitorCount, dx_monitorCount, DVAR_SOURCE_INTERNAL);
}
