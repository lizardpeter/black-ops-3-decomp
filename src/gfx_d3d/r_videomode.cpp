// Changing the video mode while the game runs, and the renderer's end. The bodies the Vulkan versions share are in
// gfx_d3d/r_videomode_bodies.h.

#include "gfx_d3d/r_videomode.h"

#include <winuser.h>

#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_startup.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/r_videomode_bodies.h"

struct Direct3DDisplay
{
	static void ResizeTarget(const DXGI_SWAP_CHAIN_DESC *desc)
	{
		ComCall<HRESULT>(dx_swapChain, SWAPCHAIN_ResizeTarget, &desc->BufferDesc);
	}
	static void WaitForDesktop()
	{
		Sleep(1000);
	}
	static void WindowCloses()
	{
	}
	static void Shutdown()
	{
		NvAPI_Stereo_DestroyHandle(dx_stereoHandle);
		dx_stereoHandle = nullptr;
		ComCall<void>(dx_context, CTX_ClearState);
		ComCall<void>(dx_context, CTX_Flush);
		if (dx_context)
			ComCall<unsigned long>(dx_context, UNK_Release);
		dx_context = nullptr;
		ComCall<unsigned long>(dx_device, UNK_Release);
		dx_device = nullptr;
	}
};

// 141DAC790  gfx_d3d (file unknown)
// Once a frame: gives the video settings that wait for it (they are latched) their new values and changes the window, the
// monitor's mode and the swap chain to fit. The scene's resolution and the number of buffers only ask for new buffers.
// When fullscreen was left because the window lost the focus, it is entered again once the window is in front (unless a
// setting says not to). A change of monitor in fullscreen goes through a window for a second.
void sub_141DAC790()
{
	videomode::CheckVideoMode<Direct3DDisplay>();
}

// 141DAD310  gfx_d3d (file unknown)
// The renderer's end: closes the videos, releases what 141DA8620 does, ends the window's and the raw input's threads (waiting for
// each), then the states, samplers, buffers and images, the device last.
void sub_141DAD310()
{
	videomode::ShutdownRenderer<Direct3DDisplay>();
}

static void ReleaseView(void **view)
{
	if (*view)
	{
		ComCall<unsigned long>(*view, UNK_Release);
		*view = nullptr;
	}
}

// 141DA8620  gfx_d3d (file unknown)
// Leaves fullscreen and releases the swap chain, the render targets, and what 141DA7EB0 made. The memory of the buffers belongs
// to the engine's allocator; only the pointers to it are dropped. (One staging buffer, 1486C3968, and the frontend's and
// the scene's buffers are not released.)
void sub_141DA8620()
{
	ReleaseView(&dx_backBuffer);
	if (dx_swapChain)
	{
		SendMessageA(win_hWnd, WM_T7_SET_FULLSCREEN, 0, 0);
		if (dx_swapChain)
			ComCall<unsigned long>(dx_swapChain, UNK_Release);
		dx_swapChain = nullptr;
	}
	sub_141DD3730(((GfxRenderTarget *)gfx_renderTargetState)[RENDER_TARGET_BACK_BUFFER].resolutions[0].depthViews[0], MEMORY_RENDER_TARGETS);
	for (unsigned int i = 0; i < RENDER_TARGET_COUNT; i++)
	{
		GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + i;
		for (unsigned int resolution = 0; resolution < RESOLUTION_COUNT; resolution++)
			R_ShutDownSingleRenderTargetPart(target, resolution);
		memset(&target->numColorRenderTargets, 0, 0x60);
	}
	for (int i = 0; i < GPU_FENCE_COUNT; i++)
		ReleaseView(&unk_1486F0F18[i]);
	unk_150042D58 = nullptr;
	R_ReleaseGfxBuffer(&unk_14A5086B8);
	R_ReleaseGfxBuffer(&unk_14A860618);
	R_ReleaseGfxBuffer(&unk_14A8604D8);
	R_ReleaseGfxBuffer(&unk_14A860578);
	unk_15467D0A8 = nullptr;
	unk_15467D0A0 = nullptr;
	unk_1546790C0 = nullptr;
	unk_1546790B0 = nullptr;
	if (unk_14FEB3A30.texture)
	{
		sub_141DD3730(unk_14FEB3A30.texture, MEMORY_TEXTURES);
		ComCall<unsigned long>(unk_14FEB3A30.texture, UNK_Release);
		unk_14FEB3A30.texture = nullptr;
	}
	ReleaseView(&unk_14FE33198);
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueHBuffer);
	unk_14FEB3A20 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueVBuffer);
	unk_14FEB3B40 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaIndirectBuffer);
	unk_14FEB3A18 = nullptr;
	R_ReleaseGfxBuffer(&g_smaaFilmicWorkQueueBuffer);
	R_ReleaseGfxBuffer(&g_smaaMorphologicalWorkQueueHBuffer);
	R_ReleaseGfxBuffer(&g_smaaMorphologicalWorkQueueVBuffer);
	unk_14FEB3A28 = nullptr;
	unk_14FEB3B38 = nullptr;
	R_ReleaseGfxBuffer(&g_smaaIndirectBuffer);
	unk_14FEB3A10 = nullptr;
	ReleaseView(&gfxBuf_dynamicVertexBuffer.buffer);
	ReleaseView(&unk_14A32C1E0.buffer);
	if (!unk_143B1F343)
	{
		R_ReleaseGfxBuffer(&unk_14A32C240);
		if (unk_14A32C238)
		{
			sub_141DD3730(unk_14A32C238, MEMORY_INDEX_BUFFERS);
			ReleaseView(&unk_14A32C238);
		}
		R_ReleaseGfxBuffer(&unk_14A32C210);
		sub_141DCA6D0();
	}
	for (unsigned int i = 0; i < unk_1486C3938; i++)
	{
		for (int set = 0; set < VIEW_GROUP_SETS; set++)
		{
			for (int row = 0; row < VIEW_GROUP_ROWS; row++)
			{
				void **views = (void **)(unk_14FD313D0 + i * (unsigned long long)VIEW_GROUP_STRIDE + set * VIEW_GROUP_SET_SIZE + row * VIEW_GROUP_ROW_SIZE);
				for (int view = 0; view < VIEW_GROUP_VIEWS; view++)
				{
					ReleaseView(&views[VIEW_GROUP_VIEWS + view]);
					ReleaseView(&views[view]);
				}
			}
		}
	}
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, 2, SCOPED_CRITSECT_NORMAL);
	for (int i = 0; i < OCCLUSION_QUERY_COUNT; i++)
	{
		for (int j = 0; j < 2; j++)
			ReleaseView(&occlusionQueryArray[i].query[j]);
	}
	ScopedCriticalSection_Destruct(&lock);
	ReleaseView(&unk_150446E80);
	Image_Release(unk_1486EFAE8);
	FT_Done_Library(unk_150446E68);
}
