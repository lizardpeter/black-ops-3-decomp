// P0103: the low latency modes' places on the main thread (docs/low-latency.md): around each wait for the render thread, which
// isn't the frame's own work, and where the frame is handed over. The rest of the hand-over is the reconstruction's
// (src/gfx_d3d/r_rendercmds.cpp), which the game runs from the DLL for it. Nothing changes with Direct3D.
#include <windows.h>

#include "../gfx_vk/r_latency.h"
#include "gfx_d3d/r_rendercmds.h"
#include "universal/sys_thread.h"

#include <t7_redirect.h>

T7_REDIRECT("?sub_141DCAD40@@YAXXZ");

int R_SyncRenderThread()
{
	if (Sys_IsMainThread() && WaitForSingleObject(s_renderThreadDone, 0))
	{
		R_VkRenderThreadWait(false);
		while (WaitForSingleObject(s_renderThreadDone, 1))
			;
		R_VkRenderThreadWait(true);
	}
	return 0;
}

void R_PublishFrontEnd(char *frontEnd)
{
	R_VkFrameHandedOver(frontEnd);
	ResetEvent(s_renderThreadDone);
	s_publishedFrontEnd = frontEnd;
	SetEvent(s_rendererEvent);
	SetEvent(unk_1598048A0);
}
