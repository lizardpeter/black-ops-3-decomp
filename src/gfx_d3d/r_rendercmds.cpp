// gfx_d3d/r_rendercmds.cpp (reconstructed): R_BeginRemoteScreenUpdate / R_EndRemoteScreenUpdate. Names and path
// from the PS4 symbol builds; the PC has its own handshake with the render thread (an event and an acknowledge
// flag), where the PS4 yields until isRenderingRemoteUpdate changes.
#include <windows.h>
#include "gfx_d3d/r_rendercmds.h"
#include "qcommon/com_clients.h"
#include "qcommon/common.h"

// 142FB1700 (TLS offset 0x2B0): the calling thread's id, cached on first use (Sys_GetCurrentThreadId, inline).
extern __declspec(thread) unsigned long long t_currentThreadId;

static inline bool Sys_IsMainThread()
{
	unsigned long long id = t_currentThreadId;
	if (!id)
	{
		id = GetCurrentThreadId();
		t_currentThreadId = id;
	}
	return id == s_mainThreadId;
}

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
