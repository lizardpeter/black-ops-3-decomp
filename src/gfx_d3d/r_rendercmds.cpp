// gfx_d3d/r_rendercmds.cpp (reconstructed): R_BeginRemoteScreenUpdate / R_EndRemoteScreenUpdate, and the
// hand-over of a frame to the render thread. Names and path from the PS4 symbol builds; the PC has its own handshake with the render thread (an event and an acknowledge
// flag), where the PS4 yields until isRenderingRemoteUpdate changes.
#include <windows.h>
#include "gfx_d3d/r_rendercmds.h"
#include "qcommon/com_clients.h"
#include "qcommon/common.h"
#include "universal/dvar.h"
#include "universal/sys_thread.h"

// Whether the remote screen update applies now: on the main thread, not disabled, with the render thread running,
// and not in game unless remoteScreenUpdateInGame allows it.
static inline bool R_RemoteScreenUpdateAllowed()
{
	if (!Sys_IsMainThread())
		return false;
	if (dword_1486F0D98 > 0)
		return false;
	if (!r_startedRenderThread)
		return false;
	int localClientNum = primaryLocalClient;
	if (localClientNum != -1 && clientUIActives[localClientNum].connectionState == CA_ACTIVE
	    && !r_remoteScreenUpdateInGame)
		return false;
	return true;
}

// 141DCD4D0  gfx_d3d/r_rendercmds.cpp
void R_BeginRemoteScreenUpdate()
{
	if (!R_RemoteScreenUpdateAllowed())
		return;
	if (dx_remoteScreenUpdateNesting)
	{
		++dx_remoteScreenUpdateNesting;
		return;
	}
	++dx_remoteScreenUpdateNesting;
	SetEvent(s_rendererEvent);
}

// 141DCD590  gfx_d3d/r_rendercmds.cpp
void R_EndRemoteScreenUpdate()
{
	if (!R_RemoteScreenUpdateAllowed())
		return;
	if (dx_remoteScreenUpdateNesting != 1)
	{
		--dx_remoteScreenUpdateNesting;
		return;
	}
	// wait for the render thread to take the update, then for it to finish drawing
	while (!r_remoteScreenUpdateAck)
	{
		Sleep(1);
		R_SyncRenderThread();
	}
	r_remoteScreenUpdateAck = 0;
	--dx_remoteScreenUpdateNesting;
	while (!r_remoteScreenUpdateAck)
	{
		++dword_147C79C08;
		Sleep(1);
		sub_1423BEC80();
		R_SyncRenderThread();
		--dword_147C79C08;
	}
	r_remoteScreenUpdateAck = 0;
}

// 142253630  gfx_d3d/r_rendercmds.cpp
// The main thread waits until the render thread is done with the frame it was given. Other threads don't.
int R_SyncRenderThread()
{
	if (Sys_IsMainThread())
		while (WaitForSingleObject(s_renderThreadDone, 1))
			;
	return 0;
}

// 141DCAC80  gfx_d3d/r_rendercmds.cpp
// Waits until the render thread has nothing left to do, the loading screen it may be drawing by itself included, which
// goes on after. The render thread itself doesn't wait. Name unknown.
void sub_141DCAC80()
{
	unsigned long long id = t_currentThreadId;
	if (!id)
	{
		id = GetCurrentThreadId();
		t_currentThreadId = id;
	}
	int nesting = dx_remoteScreenUpdateNesting;
	if (id == s_renderThreadId)
		return;
	while (dx_remoteScreenUpdateNesting)
		R_EndRemoteScreenUpdate();
	if (r_startedRenderThread)
	{
		WaitForSingleObject(s_renderThreadIdle, INFINITE);
		while (s_publishedFrontEnd)
			Sleep(0);
		R_SyncRenderThread();
	}
	for (; nesting; nesting--)
		R_BeginRemoteScreenUpdate();
}

// The workers' jobs a frame waits for, in the order they are looked at: each counts what is left to do.
static inline bool FrameJobsLeft()
{
	return qword_1431633A0 || qword_1431632E0 || qword_143163100 || qword_143141240 || qword_143141420 ||
		qword_143141180 || qword_1431412A0 || qword_1431413A0 || qword_1431630A0 || qword_143163340 || qword_14A32C268
		|| qword_143163160 || qword_143163450 || qword_143163280 || qword_143388760 || qword_143162680 ||
		qword_143162320 || qword_143162380 || qword_143141590 || qword_143162620 || qword_143141320 || qword_1431633F0
		|| qword_143162C20 || qword_143163220 || qword_1431631C0;
}

// The part of 141DCAD40 that gives the render thread a frame.
void R_PublishFrontEnd(char *frontEnd)
{
	ResetEvent(s_renderThreadDone);
	s_publishedFrontEnd = frontEnd;
	SetEvent(s_rendererEvent);
	SetEvent(unk_1598048A0);
}

// 141DCAD40  gfx_d3d/r_rendercmds.cpp
// Hands the frame over to the render thread and begins the next: waits for the frame before it to be drawn and for this
// one's jobs (that wait's average over 32 frames is kept), publishes the frontend's data and wakes the render thread. When
// the two threads are not to work at the same time (a dvar), waits for it as well. Name unknown.
void sub_141DCAD40()
{
	R_SyncRenderThread();
	LARGE_INTEGER start, end;
	QueryPerformanceCounter(&start);
	while (FrameJobsLeft())
		Sleep(0);
	QueryPerformanceCounter(&end);
	const float waited = (float)((double)(unsigned long long)(end.QuadPart - start.QuadPart) * com_msecPerTick);
	float *slot = &flt_159B46820[dword_159B468A4];
	flt_159B468A0 += waited - *slot;
	*slot = waited;
	dword_159B468A4 = (unsigned int)dword_159B468A4 + 1 < 32 ? dword_159B468A4 + 1 : 0;
	R_PublishFrontEnd(frontEndDataOut);
	R_BeginFrame();
	if (Dvar_GetInt(unk_1486BF710) > 0)
		R_SyncRenderThread();
}
