// gfx_d3d/r_device.h (reconstructed): finding the video card and making the device. File name descriptive.
#pragma once

#include <dxgi.h>

#include "universal/dvar.h"

bool sub_141DA8D60(void *device);
void sub_141DA8FC0(const DXGI_ADAPTER_DESC *adapter);
void sub_141DAA790();

enum
{
	D3D_DRIVER_TYPE_UNKNOWN = 0,
	D3D11_SDK_VERSION = 7,
};
extern "C" HRESULT D3D11CreateDevice(void *adapter, int driverType, void *software, unsigned int flags, const unsigned int *featureLevels,
                                     unsigned int levelCount, unsigned int sdkVersion, void **device, unsigned int *featureLevel,
                                     void **context);
extern "C" HRESULT CreateDXGIFactory1(const GUID &riid, void **factory);

// AMD's driver extension objects (not COM: Release comes second). The other methods by number: their names are not known.
enum AmdExtensionSlot : unsigned int
{
	AMD_Release = 1,
	AMD_GetVersion = 3,
	AMD_GetExtension = 4,
};

extern const unsigned int unk_14311AACC;  // the one feature level asked for
extern void *unk_1486F0E58;               // NvAPI: the GPU the device is on
extern void *unk_1486F0E60;               // AMD's extension and three interfaces of it (the last two are in r_dx.h)
extern void *unk_1486F0E70;
extern int dx_gpuCountDetected;                 // the GPUs working together, as found
extern bool unk_1486F0F00;                // no driver extensions
extern unsigned char unk_1486F0F5C;       // the constants variant shaders are chosen by: 2, 3 with NVIDIA's extensions, 4 AMD's
extern int unk_159B7FA48;                 // the card's memory in megabytes, and its name
extern char unk_159B7FA4C[0x200];
extern bool unk_158835227;                // safe mode: every setting low
extern const dvar_t *unk_1486BEFB8;       // bool: the settings have been chosen for this card
extern const dvar_t *unk_1486BF0E8;       // int: NVIDIA's driver version, the last time
extern const dvar_t *unk_1486BEF90;       // int: AMD's
extern const dvar_t *r_monitorCount;       // int: how many monitors there are
extern const dvar_t *unk_1486BF140;       // bool: AMD's shader extensions

// NvAPI, linked statically (nvapi64.lib's wrappers)
extern "C" int NvAPI_Initialize();                                                                                  // 140008180
extern "C" int NvAPI_SYS_GetDriverAndBranchVersion(unsigned int *version, char *branch);                            // 140009BE0
extern "C" int NvAPI_EnumPhysicalGPUs(void **gpus, unsigned int *count);                                            // 14000AD40
int sub_14002DBB0(void *gpu, void **adapter);  // the IDXGIAdapter of a GPU
extern "C" int NvAPI_Stereo_CreateHandleFromIUnknown(void *device, void **stereoHandle);                            // 1400343F0
extern "C" int NvAPI_D3D11_IsNvShaderExtnOpCodeSupported(void *device, unsigned int code, bool *supported);         // 14002EA50
extern "C" int NvAPI_D3D11_SetNvShaderExtnSlot(void *device, unsigned int slot);                                    // 14002EBF0
extern "C" int NvAPI_D3D_GetObjectHandleForResource(void *device, void *resource, void **handle);                   // 140025E30
extern "C" int NvAPI_D3D_BeginResourceRendering(void *device, void *handle, unsigned int flags);                    // 140026180
extern "C" int NvAPI_D3D_EndResourceRendering(void *device, void *handle, unsigned int flags);                      // 140026320
// AMD's ADL (atiadlxx.dll): 1 is success
int sub_140007E50();                                  // loads it
int sub_140008080(char *versions);                    // 0x300 bytes: the driver's version as text
int sub_140007D90(unsigned int display, int *count);  // the GPUs behind a display
int sub_140007FF0();                                  // lets go of it

void sub_141DA8F50();               // asks to update the driver; yes ends the game
int sub_141DAA730(const void *a, const void *b);
void R_NoModes(unsigned int monitor);                  // part of 141DAA790
void sub_141DD2FF0();
void sub_141DAA490();               // every setting low, 800 x 600 in a window
void sub_141DA9940(bool unknown);   // settings chosen by the card
void sub_142211480(const char *unknown);
[[noreturn]] void sub_141DA7670(const char *message);  // ends the game with it
const char *va(const char *format, ...);

namespace startup
{
// The part of 141DAA790 that doesn't depend on the device: the card's name and memory are noted, and unless the player has
// chosen settings already, they are chosen by them.
inline void ChooseSettings(const char *name, int megabytes)
{
	unsigned int at = 0;
	while (at < sizeof(unk_159B7FA4C) && (unk_159B7FA4C[at] = name[at]) != 0)
		at++;
	if (at == sizeof(unk_159B7FA4C))
		unk_159B7FA4C[sizeof(unk_159B7FA4C) - 1] = 0;
	unk_159B7FA48 = megabytes;
	sub_141DD2FF0();
	if (unk_158835227)
	{
		sub_141DAA490();
	}
	else if (!Dvar_GetBool(unk_1486BEFB8))
	{
		sub_141DA9940(false);
		Dvar_SetBool(unk_1486BEFB8, true, DVAR_SOURCE_INTERNAL);
		sub_142211480(nullptr);
	}
}
}
