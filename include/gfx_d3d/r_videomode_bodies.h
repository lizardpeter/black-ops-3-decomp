// gfx_d3d/r_videomode_bodies.h (reconstructed): changing the video mode, and the renderer's end. File name descriptive.
//
// The bodies of 141DAC790 and 141DAD310, with what they ask of the device in a class, `Device`: Direct3D's in
// src/gfx_d3d/r_videomode.cpp, Vulkan's in enhanced/gfx_vk/layer_window.cpp. What a Device has:
//
//   static void ResizeTarget(const DXGI_SWAP_CHAIN_DESC *desc);  the window's size, or in fullscreen the monitor's mode
//   static void WaitForDesktop();                                after leaving fullscreen, before the window goes to another monitor
//   static void WindowCloses();                                  before the window's thread is ended
//   static void Shutdown();                                      the device and its context, last of all
#pragma once

#include <winuser.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_code_image.h"
#include "gfx_d3d/r_device.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/r_videomode.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/win_input.h"

namespace videomode
{
// A dvar's new value waits (it is latched) until it is applied here. Whether there was one.
inline bool HasNewValue(const dvar_t *dvar)
{
	dvar = OfSessionMode(dvar);
	return !Dvar_ValuesEqual(dvar->type, dvar->current, dvar->latched);
}

inline void UseNewValue(const dvar_t *dvar)
{
	dvar = OfSessionMode(dvar);
	Dvar_SetVariant(dvar, dvar->latched, DVAR_SOURCE_INTERNAL);
}

inline bool ApplyNewValue(const dvar_t *dvar)
{
	if (!HasNewValue(dvar))
		return false;
	UseNewValue(dvar);
	return true;
}

// Out of exclusive fullscreen, into the window the dvars describe.
inline void LeaveFullscreen()
{
	dx_movingWindow = true;
	GfxWindowParms windowed;
	sub_141DABB90(&windowed);
	if (dx_swapChain)
		SendMessageA(win_hWnd, WM_T7_SET_FULLSCREEN, 0, 0);
	sub_141DAB810(&windowed);
	dx_movingWindow = false;
}

template <typename Device>
void CheckVideoMode()  // 141DAC790
{
	if (ApplyNewValue(r_sceneResolutionMultiplier))
		dx_needResize = true;
	if (ApplyNewValue(r_backBufferCount))
		dx_needResize = true;
	if (dx_needFullscreen && !dx_needVideoChange && GetForegroundWindow() == win_hWnd)
	{
		dx_needFullscreen = false;
		if (Dvar_GetBool(unk_1486BF0E0))
		{
			Dvar_SetInt(r_fullscreen, 1, DVAR_SOURCE_EXTERNAL);
			sub_141DAC3E0();
			dx_needVideoChange = true;
		}
	}
	if (!dx_needVideoChange)
		return;
	bool renderThreadRuns = true;
	dx_changingVideoMode = true;
	const bool monitorChanged = ApplyNewValue(r_monitor);
	bool sizeChanged = monitorChanged;
	bool fullscreenChanged = false;
	if (HasNewValue(r_fullscreen))
	{
		sub_141DAD010(&renderThreadRuns);
		if (Dvar_GetInt(r_fullscreen))
			Dvar_SetInt(unk_1486BF1D0, Dvar_GetInt(r_fullscreen), DVAR_SOURCE_INTERNAL);
		UseNewValue(r_fullscreen);
		fullscreenChanged = true;
		if (Dvar_GetInt(r_fullscreen) == 2)
		{
			sizeChanged = true;
			LeaveFullscreen();
			sub_141DA94D0();
		}
	}
	if (ApplyNewValue(r_refreshRate))
		sizeChanged = true;
	if (HasNewValue(r_mode))
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_VIDEO_MODE, SCOPED_CRITSECT_NORMAL);
		UseNewValue(r_mode);
		sizeChanged = true;
		ScopedCriticalSection_Destruct(&lock);
	}
	GfxWindowParms wndParms;
	sub_141DABB90(&wndParms);
	DXGI_SWAP_CHAIN_DESC desc;
	sub_141DA7A00(&desc, &wndParms);
	R_StoreWindowSettings(&wndParms);
	if (monitorChanged && Dvar_GetInt(r_fullscreen) == 1)
	{
		sub_141DAD010(&renderThreadRuns);
		LeaveFullscreen();
		Device::WaitForDesktop();
		sub_141DAB810(&wndParms);
		Device::ResizeTarget(&desc);
		sub_141DAC020();
		Device::ResizeTarget(&desc);
		dx_needResize = true;
	}
	else if (fullscreenChanged)
	{
		sub_141DAD010(&renderThreadRuns);
		if (Dvar_GetInt(r_fullscreen) == 1)
		{
			sub_141DAB810(&wndParms);
			Device::ResizeTarget(&desc);
			sub_141DAC020();
		}
		else
		{
			LeaveFullscreen();
			sub_141DAB810(&wndParms);
		}
		Device::ResizeTarget(&desc);
		dx_needResize = true;
		sub_141DAB810(&wndParms);
		if (!sizeChanged)
		{
			R_StoreWindowSettings(&wndParms);
			dx_needResize = true;
			if (dx_videoChangeCallback)
				dx_videoChangeCallback(true);
		}
		Device::ResizeTarget(&desc);
	}
	else if (sizeChanged)
	{
		sub_141DAD010(&renderThreadRuns);
		sub_141DAB810(&wndParms);
		Device::ResizeTarget(&desc);
		dx_needResize = true;
	}
	if (dx_videoChangeCallback)
		dx_videoChangeCallback(false);
	if (dx_vendor == 2)
		dx_gpuCount = Dvar_GetInt(r_fullscreen) == 1 ? dx_gpuCountDetected : 1;
	sub_141D86C50();
	sub_141DB5010();
	dx_changingVideoMode = false;
	dx_needVideoChange = false;
}

inline void ReleaseAndClear(void *&object)
{
	if (object)
	{
		ComCall<unsigned long>(object, UNK_Release);
		object = nullptr;
	}
}

inline void ReleaseAmdAndClear(void *&object)
{
	if (object)
	{
		ComCall<unsigned int>(object, AMD_Release);
		object = nullptr;
	}
}

// Every view still waiting to be released (141DA5310).
inline void ReleaseDelayed()
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_DELAYED_RELEASE, SCOPED_CRITSECT_NORMAL);
	while (unk_1431422C0)
	{
		if (unk_1431422C0->tracked)
			sub_141DD3730(unk_1431422C0->resource, MEMORY_TEXTURES);
		if (unk_1431422C0->resource)
			ComCall<unsigned long>(unk_1431422C0->resource, UNK_Release);
		unk_1431422C0->resource = nullptr;
		DelayedRelease *next = NextDelayedRelease(unk_1431422C0);
		unk_1431422C0 = next == unk_1431422C8 ? nullptr : next;
	}
	ScopedCriticalSection_Destruct(&lock);
}

template <typename Device>
void ShutdownRenderer()  // 141DAD310
{
	for (void **video = unk_143B131F0, **end = unk_143B131F0 + unk_143B13244; video != end; video++)
		sub_141364230(*video);
	unk_143B13244 = 0;
	MFShutdown();
	if (unk_1486C3958)
	{
		sub_141DD3730(unk_1486C3958, MEMORY_INDEX_BUFFERS);
		if (unk_1486C3958)
			ComCall<unsigned long>(unk_1486C3958, UNK_Release);
		unk_1486C3958 = nullptr;
	}
	unk_14FEB3B6F = false;
	sub_1414E0180();
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	sub_141DA8620();
	Device::WindowCloses();
	sys_windowThreadQuit = true;
	sys_rawInputThreadQuit = true;
	while (sys_windowThreadQuit)
		Sleep(1);
	while (sys_rawInputThreadQuit)
		Sleep(1);
	win_hWnd = nullptr;
	win_hRawInputWnd = nullptr;
	if (IsWindow(dx_windowHwnd))
		DestroyWindow(dx_windowHwnd);
	dx_windowHwnd = nullptr;
	for (int i = 0; i < SAMPLER_STATE_COUNT; i++)
		ReleaseAndClear(dx_samplerStates[i]);
	for (unsigned int i = 0; i < unk_1546836B8; i++)
		ComCall<unsigned long>(unk_154895110[i].blendState, UNK_Release);
	unk_1546836B8 = 0;
	for (unsigned int i = 0; i < unk_1546836BC; i++)
		ComCall<unsigned long>(unk_154893510[i].depthStencilState, UNK_Release);
	unk_1546836BC = 0;
	for (unsigned int i = 0; i < unk_1546836B4; i++)
		ComCall<unsigned long>(unk_154891910[i].rasterizerState, UNK_Release);
	unk_1546836B4 = 0;
	ReleaseAmdAndClear(unk_1486F0E78);
	ReleaseAmdAndClear(unk_1486F0E70);
	ReleaseAmdAndClear(unk_1486F0E68);
	ReleaseAmdAndClear(unk_1486F0E60);
	for (int i = 0; i < 12; i++)
		ReleaseAndClear(dx_constantBuffers[i]);
	sub_141DC86D0();
	sub_14156BF50(true);
	sub_141DB3C80();
	sub_141DB2310();
	ReleaseDelayed();
	for (int i = 0; i < CODE_IMAGE_COUNT; i++)
	{
		char *image = unk_150013CC0 + i * IMAGE_SIZE;
		void *&texture = *(void **)(image + IMAGE_TEXTURE);
		if (texture)
			sub_141DD3730(texture, MEMORY_TEXTURES);
		ReleaseAndClear(*(void **)(image + 0x168));
		ReleaseAndClear(texture);
		image[0x108] = 0;
		image[0x148] = 0;
		*(void **)(image + 0x158) = nullptr;
	}
	if (dx_device)
		Device::Shutdown();
	ScopedCriticalSection_Destruct(&lock);
}
}
