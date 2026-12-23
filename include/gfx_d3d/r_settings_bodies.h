// gfx_d3d/r_settings_bodies.h (reconstructed): the body of 141DCC390, with the one call only Direct3D knows in a class, `Device`:
// Direct3D's in src/gfx_d3d/r_settings.cpp, Vulkan's in enhanced/gfx_vk/layer_capture.cpp. File name descriptive.
//
//   static void Flush();                    every target has been let go of: the device may free them now
#pragma once

#include <string.h>
#include <windows.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendercmds.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_settings.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/r_videomode.h"
#include "gfx_d3d/r_videomode_bodies.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "universal/dvar.h"

// Settings that wait to be applied (they are latched). Without a name of their own.
extern const dvar_t *unk_1486BF710;
extern const dvar_t *unk_1486BF4D0;
extern const dvar_t *unk_1486BEEC0;
extern const dvar_t *unk_1486BF1C8;
extern const dvar_t *unk_1486BF220;
extern const dvar_t *unk_1486BF190;
extern const dvar_t *unk_1486BF5A0;
extern const dvar_t *unk_1486BF848;
extern const dvar_t *unk_1486BF310;

extern bool unk_14FEB3B6D;                // the images are being loaded anew
extern unsigned int unk_1546836B0;        // a size for 141DD1DB0
extern unsigned int unk_1546790BC;
extern unsigned int unk_15465FC60;        // which GPU's turn it is
extern char *unk_1486EFDA0;             // the renderer's data of the map (PS4: rgp.world)
extern bool unk_1486EFA80;                // the materials changed: they are to be sorted again
extern bool unk_1486EFA81;                // they may be
extern HANDLE unk_1598046E8;
extern int unk_1486EFA84;                 // how many materials there are
extern __declspec(thread) unsigned long long t_currentThreadId;

void sub_141DCCEF0(bool *renderThreadRuns);  // waits for the render thread the first time, and clears the flag
void sub_1414DA910(int type, void (*callback)(void *asset, void *data), void *data, int unknown);  // calls it for every asset of a type
void sub_141DA4FF0(void *image, void *data);
void sub_141E08740(int unknown);
void sub_141D63660();
void sub_141DD1F90();
void sub_141DD1DB0(unsigned int width, unsigned int height);
void sub_141DC8770(unsigned int resolution, unsigned int width, unsigned int height);
void sub_141DCAC80();
int sub_14238CB50(int type, void **assets);  // every asset of a type
bool sub_141DC5A10(const void *a, const void *b);
void sub_141DC5C00(void **begin, void **end, long long count, bool (*less)(const void *, const void *));  // std::sort's

namespace settings
{
enum
{
	ASSET_MATERIAL = 6,
	RT_SCENE = 10,

	MATERIAL_FLAGS = 0x8,
	MATERIAL_SORT_KEY = 0xC,
	MATERIAL_DRAW_KEY = 0x10,
	MATERIAL_TECHNIQUES = 0x278,
	TECHNIQUES_FLAGS = 0x8,

	WORLD_SURFACE_INFO = 0x2B8,
	WORLD_SURFACES = 0x430,
	WORLD_SURFACE_KEYS = 0x440,
	SURFACE_SIZE = 0x60,
	SURFACE_MATERIAL = 0x48,
	SURFACE_FLAGS = 0x50,
	SURFACE_SORT_KEY = 0x51,
};

inline bool OnMainThread()
{
	unsigned long long id = t_currentThreadId;
	if (!id)
	{
		id = GetCurrentThreadId();
		t_currentThreadId = id;
	}
	return id == s_mainThreadId;
}

inline bool AnyHasNewValue(const dvar_t *const *dvars, int count)
{
	for (int i = 0; i < count; i++)
		if (videomode::HasNewValue(dvars[i]))
			return true;
	return false;
}

// The position of the highest bit set, as compiled; 63 for none.
inline unsigned int HighestBit(unsigned int value)
{
	return (value ? (unsigned int)__builtin_clz(value) : 32u) ^ 31u;
}

inline void ReloadImages()
{
	if (unk_14FEB3B6D)
		return;
	unk_14FEB3B6D = true;
	unk_154896E7A = 0;
	unsigned int limits[2];
	limits[0] = (unsigned int)Dvar_GetInt(dvar_F16300C0);
	limits[1] = HighestBit((unsigned int)Dvar_GetInt(dvar_DC4A3483));
	sub_1414DA910(ASSET_MATERIAL, sub_141DA4FF0, limits, 0);
	sub_141E08740(2);
	unk_14FEB3B6D = false;
}

template <typename Device>
inline void RemakeTargets()
{
	for (unsigned int i = 0; i < 8; i++)
	{
		GfxImageAndView *texture = &unk_14FEB3190[i];
		if (texture->image.texture)
		{
			sub_141DD3730(texture->image.texture, MEMORY_TEXTURES);
			ComCall<unsigned long>(texture->image.texture, UNK_Release);
			texture->image.texture = nullptr;
		}
		videomode::ReleaseAndClear(texture->rwTexture.view);
	}
	sub_141DC86D0();
	sub_14156BF50(false);
	sub_141D63660();
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueHBuffer);
	unk_14FEB3A20 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueVBuffer);
	unk_14FEB3B40 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaIndirectBuffer);
	unk_14FEB3A18 = nullptr;
	sub_141DCA670();
	sub_141DB2310();
	sub_141DD3730(((GfxRenderTarget *)gfx_renderTargetState)[RENDER_TARGET_BACK_BUFFER].resolutions[0].depthViews[0], MEMORY_RENDER_TARGETS);
	for (unsigned int i = 0; i < RENDER_TARGET_COUNT; i++)
	{
		GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + i;
		for (unsigned int resolution = 0; resolution < RESOLUTION_COUNT; resolution++)
			R_ShutDownSingleRenderTargetPart(target, resolution);
		memset(&target->numColorRenderTargets, 0, 0x60);
	}
	Device::Flush();
	sub_141DCDA90(vidConfig_sceneWidth, vidConfig_sceneHeight, vidConfig_displayWidth, vidConfig_displayHeight, false, false);
	sub_141DD1F90();
	sub_141DD1DB0(unk_1546836B0, unk_1546790BC);
	sub_141D86C50();
	sub_141DB5010();
	const GfxResolutionParts *sizes = ((const GfxRenderTarget *)gfx_renderTargetState)[RT_SCENE].resolutions;
	for (unsigned int i = 1; i < RESOLUTION_COUNT; i++)
		if (sizes[i].width)
			sub_141DC8770(i, sizes[i].width, sizes[i].height);
}

// Puts the materials in the order they are drawn in, and their places in that order into their keys and the map's surfaces'.
inline void SortMaterials()
{
	void **materials = (void **)unk_1486C3A80;
	const unsigned int count = (unsigned int)sub_14238CB50(ASSET_MATERIAL, materials);
	unk_1486EFA84 = (int)count;
	sub_141DC5C00(materials, materials + count, count, sub_141DC5A10);
	for (unsigned int i = 0; i < count; i++)
	{
		char *material = (char *)materials[i];
		unsigned long long *key = (unsigned long long *)(material + MATERIAL_DRAW_KEY);
		*key = (unsigned long long)(unsigned short)i << 27 | 0xFFFE000007F80000;
		const char *techniques = *(const char *const *)(material + MATERIAL_TECHNIQUES);
		if (techniques && (*(const unsigned int *)(techniques + TECHNIQUES_FLAGS) & 0x800008))
			*key |= (unsigned long long)(~*(const unsigned char *)(material + MATERIAL_SORT_KEY) & 0x3F) << 43;
	}
	char *world = unk_1486EFDA0;
	const int *info = *(const int *const *)(world + WORLD_SURFACE_INFO);
	if (info[0x3C / 4] == -1)
		return;
	const unsigned int surfaceCount = (unsigned int)info[0x38 / 4];
	const char *surface = *(const char *const *)(world + WORLD_SURFACES);
	if (!surfaceCount)
		return;
	memset(*(void **)(world + 0x450), 0, surfaceCount);
	memset(*(void **)(world + 0x460), 0, surfaceCount);
	for (unsigned int i = 0; i < surfaceCount; i++, surface += SURFACE_SIZE)
	{
		const char *material = *(const char *const *)(surface + SURFACE_MATERIAL);
		unsigned long long key = *(const unsigned long long *)(material + MATERIAL_DRAW_KEY);
		if (material[MATERIAL_FLAGS] & 0x40)
		{
			(*(unsigned char **)(world + 0x460))[i] = 1;
			if (surface[SURFACE_FLAGS] & 1)
				(*(unsigned char **)(world + 0x450))[i] = 1;
		}
		const char *techniques = *(const char *const *)(material + MATERIAL_TECHNIQUES);
		if (*(const unsigned int *)(techniques + TECHNIQUES_FLAGS) & 8)
		{
			const unsigned long long mask = 0x3Full << 43;
			key = (key & ~mask) | (((unsigned long long)~(unsigned int)*(const unsigned char *)(surface + SURFACE_SORT_KEY) << 43) & mask);
		}
		(*(unsigned long long **)(world + WORLD_SURFACE_KEYS))[i] = key;
	}
}

template <typename Device>
inline bool Apply()  // 141DCC390
{
	bool renderThreadRuns = true;
	if (videomode::HasNewValue(r_texFilterQuality))
	{
		sub_141DCCEF0(&renderThreadRuns);
		videomode::UseNewValue(r_texFilterQuality);
		for (int i = 0; i < SAMPLER_STATE_COUNT; i++)
			videomode::ReleaseAndClear(dx_samplerStates[i]);
		if (dx_videoChangeCallback)
			dx_videoChangeCallback(false);
	}
	if (videomode::HasNewValue(r_maxFrameLatency))
	{
		sub_141DCCEF0(&renderThreadRuns);
		videomode::UseNewValue(r_maxFrameLatency);
		void *dxgiDevice = nullptr;
		ComCall<int>(dx_device, UNK_QueryInterface, &IID_IDXGIDevice1, &dxgiDevice);
		if (dxgiDevice)
		{
			int latency = Dvar_GetInt(r_maxFrameLatency);
			if (latency && dx_gpuCount >= latency)
				latency = dx_gpuCount;
			ComCall<int>(dxgiDevice, DEVICE1_SetMaximumFrameLatency, (unsigned int)latency);
			ComCall<unsigned long>(dxgiDevice, UNK_Release);
		}
	}
	if (videomode::HasNewValue(unk_1486BF710))
	{
		videomode::UseNewValue(unk_1486BF710);
		sub_141DCCEF0(&renderThreadRuns);
	}
	const dvar_t *const forTargets[] = {unk_1486BF4D0, unk_1486BEEC0, unk_1486BF1C8, unk_1486BF220, unk_1486BF690, unk_1486BF190, unk_1486BF7A8,
		unk_1486BF5A0, unk_1486BF6F8, dvar_F16300C0, dvar_DC4A3483, unk_1486BF310, unk_1486BF848};
	const dvar_t *const forImages[] = {unk_1486BF690, dvar_F16300C0, dvar_DC4A3483, unk_1486BF310};
	const bool targets = AnyHasNewValue(forTargets, 13);
	const bool images = AnyHasNewValue(forImages, 4);
	if (images || targets)
	{
		sub_141DCCEF0(&renderThreadRuns);
		for (const dvar_t *dvar : forTargets)
			videomode::UseNewValue(dvar);
		for (const dvar_t *dvar : forImages)
			videomode::UseNewValue(dvar);
		if (images)
			ReloadImages();
		if (targets)
			RemakeTargets<Device>();
	}
	unk_15465FC60 = (unk_15465FC60 + 1) % (unsigned int)dx_gpuCount;
	if (dx_afrIndexRepeated)
	{
		dx_afrIndexRepeated = false;
		sub_141D86C50();
		sub_141DB5010();
	}
	if (OnMainThread())
		Dvar_GetInt(r_forceLod);  // what it says is not used
	if (unk_1486EFDA0 && unk_1486EFA80 && WaitForSingleObject(unk_1598046E8, 0) == 0 && unk_1486EFA81)
	{
		unk_1486EFA80 = false;
		if (OnMainThread())
			sub_141DCAC80();
		R_SyncRenderThread();
		SortMaterials();
	}
	return targets;
}
}
