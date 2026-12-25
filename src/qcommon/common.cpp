// qcommon/common.cpp (reconstructed: Com_Frame and the event loop). Source path from the engine lineage (IW's qcommon/common.cpp holds
// Com_Frame); most names here are descriptive, see include/qcommon/common.h.
//
// Com_Frame (1422174C0) is one function in the Store build. The reconstruction splits off two parts, the frame rate
// limit (Com_FrameMaxFps) and the wait for it (Com_FrameWait), so the enhanced build can replace the wait alone
// (enhanced/qcommon/common.cpp); the behaviour is the original's, verified as one function.

#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "client/cl_console.h"
#include "client/client.h"
#include "database/db_registry.h"
#include "gfx_d3d/r_stream_read.h"
#include "lui/lui_cod.h"
#include "lui/ui_datamodel.h"
#include "ui/ui_main.h"
#include "qcommon/com_clients.h"
#include "qcommon/common.h"
#include "qcommon/qcommon.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/sys_event.h"
#include "win32/win_input.h"

// The frame rate limit: com_maxfps, lowered to the server's sv_clientFpsLimit when that is set and lower. 0 or less:
// no limit.
int Com_FrameMaxFps(int controller)
{
	int maxFps = Dvar_GetInt(com_maxfps);
	int serverLimit = Com_GetClientFpsLimit(controller);
	if (serverLimit > 0 && (!maxFps || maxFps > serverLimit))
		return serverLimit;
	return maxFps;
}

// Waits until minMsec whole milliseconds have passed since the last frame started (com_frameTime), running the event
// loop and sleeping a millisecond at a time, at most 50 times. Returns the milliseconds that passed; com_frameTime is
// the new frame's start. maxFps (Com_FrameMaxFps, minMsec's source) is passed for the enhanced build's wait; the
// original waits on minMsec alone.
int Com_FrameWait(int maxFps, int minMsec)
{
	int now;
	int msec;
	int tries = 0;
	do
	{
		Com_EventLoop(false);
		now = Sys_Milliseconds();
		int last = com_frameTime;
		if (now - last < 0)
			last = now;
		com_frameTime = last;
		msec = now - last;
		if (msec >= minMsec)
			break;
		Sleep(1);
		++tries;
	} while (tries < 50);
	com_frameTime = now;
	return msec;
}

static float Com_TicksToMsec(long long ticks)
{
	return (float)((double)(unsigned long long)ticks * com_msecPerTick);
}

static void Com_AddFrameTime(FrameTimeHistory *history, float msec)
{
	int index = history->index;
	history->total = msec - history->times[index] + history->total;
	history->times[index] = msec;
	history->index = index + 1;
	if ((unsigned int)history->index >= 32)
		history->index = 0;
}

// The local client a controller belongs to (the keyboard and mouse are one), -1 for none.
static inline int Com_ControllerToLocalClientNum(int controllerIndex)
{
	for (int i = 0; i < 2; i++)
		if (clientGameStates[i].controllerIndex == controllerIndex)
			return clientGameStates[i].localClientNum;
	return -1;
}

// The part of Com_EventLoop that gives a key to the client; the enhanced build does more with the time.
void Com_KeyEvent(int localClientNum, int key, int down, int time)
{
	CL_KeyEvent(localClientNum, key, down, time);
}

// A character typed: to the console when it is open, a menu's text field, the menus, or the chat. Part of Com_EventLoop.
static inline void Com_CharEvent(int localClientNum, int character)
{
	if (character == '`' || character == '~')
		return;
	const clientUIActive_t *active = &clientUIActives[localClientNum];
	const int catchers = active->keyCatchers;
	if (catchers & KEYCATCH_CONSOLE)
	{
		if (character == 8 && conDrawInputGlob.matchIndex >= 0 && conDrawInputGlob.autoCompleteChoice[0])
		{
			conDrawInputGlob.matchIndex = -1;
			conDrawInputGlob.autoCompleteChoice[0] = 0;
			return;
		}
	}
	else
	{
		if (catchers & KEYCATCH_CHAT)
		{
			const ClientGameState *state = &clientGameStates[localClientNum];
			const int context = state->localClientNum == localClientNum ? state->uiContextIndex : -1;
			Field_CharEvent(localClientNum, &scrPlaceView[context], (field_t *)unk_1440ACFE0[localClientNum], character);
			return;
		}
		if ((catchers & KEYCATCH_UI) && Dvar_GetBool(ui_enabled) && byte_1490E7A30)
			sub_14203C9A0(localClientNum, character | 0x400);
		if ((active->keyCatchers & KEYCATCH_LUI) || active->connectionState)
			return;
	}
	if (Field_CharEvent(localClientNum, &unk_1440E5CA0, &g_consoleField, character))
		byte_14F2E0E25 = 1;
}

// 142212190  qcommon/common.cpp
// Hands out the events the window's thread queued, until there are none. `commandsAllowed` false: the wait between two frames.
// With a dvar set the queue is left alone (a journal is played back; there is none in this build).
void Com_EventLoop(bool commandsAllowed)
{
	int localClientNum = primaryLocalClient;
	const bool journal = commandsAllowed && Dvar_GetInt(dvar_DC3DB9C4) == 1;
	for (;;)
	{
		sysEvent_t event;
		if (journal)
		{
			memset(&event, 0, sizeof(event));
			event.time = Sys_Milliseconds();
		}
		else
		{
			sysEvent_t next;
			event = *Sys_GetEvent(&next);
		}
		switch (event.type)
		{
		case SE_NONE:
			sub_142211E70();
			return;
		case SE_KEY:
			localClientNum = Com_ControllerToLocalClientNum(event.controllerIndex);
			Com_KeyEvent(localClientNum, event.value, event.value2, event.time);
			break;
		case SE_CHAR:
			localClientNum = Com_ControllerToLocalClientNum(event.controllerIndex);
			Com_CharEvent(localClientNum, event.value);
			break;
		case SE_CONSOLE:
			sub_1413E6580(localClientNum, (const char *)event.ptr);
			free(event.ptr);
			break;
		default:
			Com_Error_("", 0, ERR_DROP, "\x15" "Com_EventLoop: bad event type %i", event.type);
		}
	}
}

// 1422174C0  qcommon/common.cpp
void Com_Frame()
{
	const int controller = primaryLocalClient;
	FrameTimeHistory *frameTimes = &com_frameTimes;
	LARGE_INTEGER frameStart;
	QueryPerformanceCounter(&frameStart);
	dword_143B13A60 = 0;

	int minMsec = 1;
	int maxFps = Com_FrameMaxFps(primaryLocalClient);
	if (maxFps > 0)
	{
		minMsec = 1000u / (unsigned int)maxFps;
		if (!minMsec)
			minMsec = 1;
	}

	long long pending = com_pendingTime;
	if (pending)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, 6, SCOPED_CRITSECT_NORMAL);
		qword_154896EA8 += pending;
		qword_154896EB0 += pending;
		ScopedCriticalSection_Destruct(&lock);
		com_pendingTime = 0;
	}

	const int slot = com_lastFrameIndex % 3;
	com_lastFrameIndex++;

	int msec = Com_FrameWait(maxFps, minMsec);
	com_rawFrameSeconds = (float)msec * 0.001f;
	if (msec < 1)
		msec = 1;
	unsigned int maxMsec = Dvar_GetBool(sv_running) ? 100 : 5000;
	if ((unsigned int)msec <= maxMsec)
		maxMsec = (unsigned int)msec;
	int frameMsec = (int)maxMsec;
	float frameSeconds = (float)frameMsec * 0.001f;

	if (Dvar_GetBool(com_smoothFrames))
	{
		if ((unsigned int)frameMsec <= 40)
		{
			com_smoothMsec[0] += frameMsec;
			com_smoothMsec[1] += frameMsec;
			com_smoothMsec[2] += frameMsec;
			int oldest = com_smoothMsec[slot];
			if (oldest < minMsec)
				oldest = minMsec;
			com_smoothMsec[slot] = (com_smoothMsec[1] + com_smoothMsec[2] + com_smoothMsec[0] - 2 * oldest) * 2 / 6;
			frameMsec = (slot + oldest) / 3;
			if (!frameMsec)
				frameMsec = 1;
			com_smoothSeconds[0] += frameSeconds;
			com_smoothSeconds[1] += frameSeconds;
			com_smoothSeconds[2] += frameSeconds;
			float minSeconds = (float)minMsec * 0.001f;
			float oldestSeconds = com_smoothSeconds[slot];
			if (!(oldestSeconds - minSeconds >= 0.0f))
				oldestSeconds = minSeconds;
			float sum = com_smoothSeconds[0] + 0.0f + com_smoothSeconds[1] + com_smoothSeconds[2];
			frameSeconds = oldestSeconds / 3.0f;
			com_smoothSeconds[slot] = (sum + sum - oldestSeconds * 4.0f) / 6.0f;
		}
		else
		{
			com_smoothMsec[0] += 40;
			com_smoothSeconds[0] += 40 * 0.001f;  // 0x3D23D70B: the 40 ms cap in seconds, as the engine writes it
			com_smoothMsec[1] += 40;
			com_smoothSeconds[1] += 40 * 0.001f;  // 0x3D23D70B: the 40 ms cap in seconds, as the engine writes it
			com_smoothMsec[2] += 40;
			com_smoothSeconds[2] += 40 * 0.001f;  // 0x3D23D70B: the 40 ms cap in seconds, as the engine writes it
			com_smoothMsec[slot] = 0;
			com_smoothSeconds[slot] = 0.0f;
		}
	}
	else
	{
		com_smoothMsec[0] = frameMsec;
		com_smoothSeconds[0] = frameSeconds;
		com_smoothMsec[1] = frameMsec;
		com_smoothSeconds[1] = frameSeconds;
		com_smoothMsec[2] = frameMsec;
		com_smoothSeconds[2] = frameSeconds;
	}

	bool connecting = false;
	for (int i = 0; i < 2; ++i)
	{
		if ((unsigned int)(clientUIActives[i].connectionState - CA_CONNECTING) <= CA_LOADING - CA_CONNECTING)
		{
			connecting = true;
			if (Dvar_GetBool(allowTaskManagerRSU))
				R_BeginRemoteScreenUpdate();
			break;
		}
	}
	for (int i = 0; i < 2; ++i)
		TaskManager2_ProcessTasks(i);
	if (connecting && Dvar_GetBool(allowTaskManagerRSU))
		R_EndRemoteScreenUpdate();
	sub_142218A60();

	if (byte_158835226)
	{
		int start = Sys_Milliseconds();
		__atomic_fetch_add(&com_deferredCallsBusy, 1, __ATOMIC_SEQ_CST);
		while (com_deferredCallsHold)
			Sleep(0);
		for (int i = 0; i < dword_1599E7624; ++i)
		{
			DeferredCall *call = &com_deferredCalls[i];
			if (call->pending)
			{
				__atomic_fetch_sub(&com_deferredCallsBusy, 1, __ATOMIC_SEQ_CST);
				call->function(call->argument);
				__atomic_fetch_add(&com_deferredCallsBusy, 1, __ATOMIC_SEQ_CST);
				while (com_deferredCallsHold)
					Sleep(0);
				call->pending = false;
			}
			if (Sys_Milliseconds() - start >= 10)
				break;
		}
		__atomic_fetch_sub(&com_deferredCallsBusy, 1, __ATOMIC_SEQ_CST);
	}

	if (!controller && !sub_1421F0750(0) && clientUIActives[0].connectionState >= CA_ACTIVE && Dvar_GetBool(ui_level_sv) &&
	    s_runningUILevel)
	{
		const char *game;
		const dvar_t *dvar = fs_game;
		if (!dvar)
			game = "";
		else
		{
			if (*(const int *)((const char *)dvar + 0x1C) == 0xF)
				dvar = Dvar_GetSessionModeSpecificDvarInternal(dvar, (int)(com_sessionModeState << 28) >> 28);
			if (*(const int *)((const char *)dvar + 0x1C) == 7)
				game = sub_142396F80(dvar);
			else
				game = *(const char *const *)((const char *)dvar + 0x28);
		}
		int differs;
		if (!game)
			differs = -(int)(unsigned long long)byte_158A58664;
		else
		{
			differs = 0;
			const char *loaded = byte_158A58664;
			const char *s = game;
			for (long long n = 0x7FFFFFFF;; --n)
			{
				char c0 = *loaded++;
				char c1 = *s++;
				if (!n)
					break;
				if (c0 != c1)
				{
					differs = c0 < c1 ? -1 : 1;
					break;
				}
				if (!c0)
					break;
			}
		}
		if (differs && !sub_142218640() && !sub_142218730())
			UGC_LoadModByPublisherId(0, game, true);
	}

	Cbuf_Execute(controller, clientGameStates[controller].localClientNum == controller
	                              ? clientGameStates[controller].controllerIndex : -1);
	if (Dvar_GetInt(sv_paused))
		sv_pausedTime += frameMsec;

	while (XTaskQueueDispatch(qword_148D06420, 1, 0))
		;
	int connectivityIndex;
	for (connectivityIndex = 0; connectivityIndex < 2; ++connectivityIndex)
	{
		if (*ptr_1433614D0[connectivityIndex] == qword_1548F7458)
			break;
	}
	if (connectivityIndex == 2)
		connectivityIndex = -1;
	int connectivity = 0;
	if (Live_GetConnectivityInformation(connectivityIndex, &connectivity, 0) && byte_1548F76B8)
	{
		ProcessInviteJoin(unk_1548F7688);
		byte_1548F76B8 = 0;
	}

	if (demo.state == DEMO_STATE_PLAYING && frameMsec > 200)
		frameMsec = 200;
	int serverMsec = Com_TimeScaleMsec(frameMsec);
	Demo_Frame(frameMsec, serverMsec);
	if (demo.state == DEMO_STATE_PLAYING || serverMsec != frameMsec || Dvar_GetBool(com_forceSVLockStep))
	{
		sv_allowSelfTick = 0;
		SV_Frame(serverMsec);
	}
	else
	{
		sv_allowSelfTick = 1;
		sv_lastMainTickMS = Sys_Milliseconds();
		if (sv_killServer)
		{
			sv_allowSelfTick = 0;
			const char *reason = sv_killReason;
			if (!reason || !*reason)
				reason = "EXE_SERVERKILLED";
			s_runningUILevel = 1;
			Com_Shutdown(reason);
			sv_killServer = 0;
			sv_killReason = nullptr;
		}
		else if (Dvar_GetBool(sv_running))
		{
			if (sub_142325D00())
				SV_WaitServer();
			else
				SV_FrameInternal(-1);
		}
	}

	com_frameEndTime = com_smoothMsec[slot];
	LARGE_INTEGER clientStart;
	QueryPerformanceCounter(&clientStart);
	CL_RunOncePerClientFrame(controller, serverMsec, frameSeconds);
	sub_1413ED0D0();
	Com_EventLoop(true);
	NetStats_Frame();
	for (int i = 0; i < 2; ++i)
		Cbuf_Execute(i, clientGameStates[i].localClientNum == i ? clientGameStates[i].controllerIndex : -1);
	LARGE_INTEGER clientEnd;
	QueryPerformanceCounter(&clientEnd);
	Com_AddFrameTime(&com_clientFrameTimes, Com_TicksToMsec(clientEnd.QuadPart - clientStart.QuadPart));

	if (Dvar_GetInt(dvar_DC3DB9C4) == 2)
		sub_142325D00();
	for (int i = 0; i < 2; ++i)
		BG_Cache_CheckForChecksumMismatchForClient(i, serverMsec);
	sub_1422170E0();
	SCR_UpdateScreen();
	// SCR_UpdateRumble, inline (the PS4 build has it as a function with the same loop)
	long long paused = Dvar_GetInt(cl_paused);
	for (int i = 0; i < 2; ++i)
	{
		if (clientGameStates[i].localClientNum == i && clientGameStates[i].controllerIndex != -1)
		{
			if (clientUIActives[i].connectionState == CA_ACTIVE && !paused)
				GPad_UpdateRumbles(clientGameStates[i].controllerIndex);
			else
				GPad_StopRumbles(clientGameStates[i].controllerIndex);
		}
	}
	if (Dvar_GetBool(com_statmon))
	{
		if (dword_1491000E4)
		{
			StatMon_Warning(11);
			dword_1491000E4 = 0;
		}
		com_statmonTime = Sys_Milliseconds();
	}
	while (Sys_Milliseconds() - com_frameEndTime < 0)
		Sleep(1);
	LARGE_INTEGER frameEnd;
	QueryPerformanceCounter(&frameEnd);
	Com_AddFrameTime(frameTimes, Com_TicksToMsec(frameEnd.QuadPart - frameStart.QuadPart));
}

// 142216EB0  qcommon/common.cpp
// The PS4 Com_Frame has this inline between the frame wait and Demo_Frame; the name is the IW engines' for the same
// step. Advances slow motion, then scales the frame's msec by com_timescale * slow motion * dev_timescale, carrying
// the fraction, or replaces it with com_fixedtime / com_fixedtime_float. At least 1.
int Com_TimeScaleMsec(int msec)
{
	if (g_slowmoCommon.delayMsec > 0)
	{
		g_slowmoCommon.delayMsec -= msec;
	}
	else if (g_slowmoCommon.enable)
	{
		float end = g_slowmoCommon.endTimescale;
		bool done = true;
		if (g_slowmoCommon.endMsec != g_slowmoCommon.startMsec)
		{
			float start = g_slowmoCommon.startTimescale;
			float value = (end - start) * (float)msec / (float)(g_slowmoCommon.endMsec - g_slowmoCommon.startMsec)
			              + com_codeTimeScale;
			if (end > start)
				done = value >= end;
			else if (start > end)
				done = end >= value;
			else
				done = start == end;
			if (!done)
				com_codeTimeScale = value;
		}
		if (done)
		{
			g_slowmoCommon.enable = false;
			com_codeTimeScale = end;
		}
	}

	float scale;
	if (Dvar_GetFloat(com_timescale) == 1.0f && com_codeTimeScale == 1.0f && Dvar_GetFloat(dev_timescale) == 1.0f)
	{
		scale = 1.0f;
	}
	else
	{
		float codeScaled = Dvar_GetFloat(com_timescale) * com_codeTimeScale;
		scale = Dvar_GetFloat(dev_timescale) * codeScaled;
	}

	int scaled;
	float accul = 0.0f;
	float value;
	if (Dvar_GetInt(com_fixedtime))
	{
		scaled = Dvar_GetInt(com_fixedtime);
		value = (float)scaled / (float)msec;
	}
	else if (Dvar_GetFloat(com_fixedtime_float) == 0.0f)
	{
		if (scale == 1.0f)
		{
			scaled = msec;
			value = 1.0f;
		}
		else
		{
			accul = (float)msec * scale + g_acculMsec;
			scaled = (int)accul;
			accul -= (float)scaled;
			value = scale;
		}
	}
	else
	{
		float fixed = Dvar_GetFloat(com_fixedtime_float) + s_fixedtime_frac;
		if (demo.state == DEMO_STATE_PLAYING && demo.playbackMode)
			fixed = Dvar_GetFloat(com_fixedtime_float) * scale + s_fixedtime_frac;
		scaled = (int)fixed;
		float whole = (float)scaled;
		s_fixedtime_frac = fixed - whole;
		value = whole / (float)msec;
	}
	com_timescaleValue = value;
	g_acculMsec = accul;
	return scaled < 1 ? 1 : scaled;
}


// UI_CoD_SetInitialMenu (LUI/LUI_CoD.cpp), inline here as in the original; the PS4 builds have it out of line. The
// menu is never 0xF here, so the PS4's s_dirtySystems update for that menu is not part of it.
static void UI_CoD_SetInitialMenu(int localClientNum, int menu)
{
	ScopedCriticalSection lock;
	for (ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_TRY); lock.isScopedLock;
	     lock.isScopedLock = false, Sys_LeaveCriticalSection(lock.s))
	{
		const int controllerIndex = CL_ControllerIndexFromClientNum(localClientNum);
		RootData *rootData = s_luaInFrontend ? &s_fullscreenRootData : &s_rootData[controllerIndex];
		if (!rootData->initialScreenShown)
		{
			Com_SetupInitialMode(localClientNum);
			UI_SetActiveMenu(localClientNum, menu);
			if (s_messageDialoglInfoMode_2)
				UI_Model_NotifySubscriptions(s_messageDialoglInfoMode_2);
			rootData->initialScreenShown = true;
		}
	}
	ScopedCriticalSection_Destruct(&lock);
}

// UI_Model_SetInt (LUI/UI_DataModel.cpp), inline here as in the original
static bool UI_Model_SetInt(unsigned short nodeIndex, int newValue)
{
	if (!nodeIndex)
		return false;
	UIModelData *data = &s_modelNodePool[nodeIndex].data;
	if (data->dataType == UI_MODEL_DT_INT && data->integer == newValue)
		return false;
	data->dataType = UI_MODEL_DT_INT;
	data->integer = newValue;
	UI_Model_NotifySubscriptions(nodeIndex);
	return true;
}

// 1422170E0: the end of the client side of Com_Frame (the PS4 Com_Frame has the first part inline, between the client
// frames and SCR_UpdateScreen). With split screen on, the menu goes to the client of the primary client's place among
// the active ones, by controller; then the initial menu is set while that client is disconnected (or in a UI
// cinematic), or, running the UI level, once it is active and the image streamer is done. The lobby_beginPlay part is
// PC only.
void sub_1422170E0()
{
	const int localClientNum = primaryLocalClient;
	int uiClient = localClientNum;
	const int activeCount = (clientUIActives[0].flags & 1) + (clientUIActives[1].flags & 1);
	if (activeCount && splitscreen)
	{
		const bool frontendSplitscreen = (com_sessionModeState & 0xF) == 1 && !(com_sessionModeState & 0x3C0);
		if (frontendSplitscreen || (splitscreen_playerCount && Dvar_GetInt(splitscreen_playerCount) > 1))
		{
			// the controller of the localClientNum-th active client (0 if there are fewer), then its client
			int controllerIndex = 0;
			for (int i = 0, active = 0; i < 2; ++i)
			{
				if (!(clientUIActives[i].flags & 1))
					continue;
				if (active == localClientNum)
				{
					controllerIndex = clientGameStates[i].localClientNum == i ? clientGameStates[i].controllerIndex : -1;
					break;
				}
				++active;
			}
			uiClient = -1;
			for (int i = 0; i < 2; ++i)
			{
				if (clientGameStates[i].controllerIndex == controllerIndex)
				{
					uiClient = clientGameStates[i].localClientNum;
					break;
				}
			}
		}
	}

	const connstate_t state = clientUIActives[uiClient].connectionState;
	bool streamed = true;
	if ((com_sessionModeState & 0xF) == 3 && !(R_Stream_GetProgress() >= 1.0f))
		streamed = false;
	bool setMenu;
	if (Dvar_GetBool(ui_level_sv) && s_runningUILevel && state == CA_ACTIVE)
		setMenu = streamed;
	else
		setMenu = !(state & ~CA_UICINEMATIC);
	if (setMenu)
	{
		const int menu = s_uiScreen ? 0x17 : 0x18;
		if (Dvar_GetBool(ui_enabled))
			UI_CoD_SetInitialMenu(localClientNum, menu);
		else
			UI_SetActiveMenu(localClientNum, menu);
	}

	const int beginPlay = Dvar_GetInt(lobby_beginPlay);
	if (beginPlay == 1 || beginPlay == 2)
	{
		const unsigned short model = UI_Model_GetModelFromPath(s_globalModel, "lobbyRoot.beginPlay", false, false);
		if (model)
		{
			UI_Model_SetInt(model, beginPlay);
			Dvar_SetInt(lobby_beginPlay, 0, DVAR_SOURCE_INTERNAL);
		}
	}
}

// The name of the first zone of the static zone table with these allocFlags (inline twice in 142218A60)
static const char *ZoneNameForFlags(int allocFlags)
{
	XZoneInfo zoneInfo;
	sub_1414E1AB0(allocFlags, &zoneInfo, 1);
	return zoneInfo.name;
}

// 142218A60: the pending common fastfile load (PC only). With flag 8, first the mod's zone (allocFlags 0x40) if a mod
// is loaded and has it; then, unless the session mode is 3 or sub_142218510 says otherwise, the common fastfile,
// fatal if the mod's zone came first. While sub_142218640 says a load is still going, it stays pending.
void sub_142218A60()
{
	if (!byte_1548FE74F)
		return;
	if (dword_158FAB2CC & 8)
	{
		sub_1422188C0();
		if (byte_158A58664[0] && sub_1421EFF50(ZoneNameForFlags(0x40)))
		{
			XZoneInfo zoneInfo = {};
			zoneInfo.name = ZoneNameForFlags(0x40);
			zoneInfo.allocFlags = 0x40;
			zoneInfo.freeFlags = 0x140;
			DB_ResetZoneSize(0);
			sub_1414E0120();
			DB_LoadXAssets(&zoneInfo, 1, true);
		}
		dword_158FAB2CC = (dword_158FAB2CC & ~8u) | 0x10;
	}
	if ((com_sessionModeState & 0xF) != 3 && !sub_142218510())
	{
		if (sub_142218640())
			return;
		Com_PrintWarning(9, 0x23, "CommonFastfileLoad: CURRENT mode fastfile STARTING LOAD.\n");
		Com_LoadCommonFastFile(0, (dword_158FAB2CC >> 4) & 1);
		dword_158FAB2CC &= ~0x10u;
	}
	byte_1548FE74F = false;
}
