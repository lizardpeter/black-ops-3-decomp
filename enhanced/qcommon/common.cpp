// P0034: the frame rate limit to the microsecond (B0052). As black-ops-2-decomp P0006.
//
// Com_Frame (1422174C0) waits for 1000 / com_maxfps whole milliseconds since the last frame (integer division),
// polling the millisecond clock with Sleep(1): a limit of 144 runs at about 166 fps, 240 at 250, 333 at 333 to 500,
// anything above 500 at up to 1000, and every frame can end up to a millisecond or more late. Here (Com_FrameWait,
// the part of Com_Frame the reconstruction split off):
// - frames start on a cadence of exactly 1 / limit seconds on the performance counter, the limit being com_maxfps or
//   the server's lower sv_clientFpsLimit, as before (Com_FrameMaxFps): 144 is 144. A frame that falls more than a
//   frame behind starts the cadence again from now instead of hurrying to catch up;
// - the wait sleeps on a high-resolution waitable timer and spins its last half millisecond, so it ends within a few
//   microseconds of its deadline without a busy CPU for most of it (Sleep(1) where the timer is missing, before
//   Windows 10 1803);
// - the event loop still runs at least once a millisecond while waiting, and once more when it ends;
// - a frame still lasts until the game's millisecond clock has moved (the engine counts whole milliseconds), so the
//   frame rate stays at most 1000, com_maxfps's own maximum.
// The rest of Com_Frame is the reconstruction's (src/qcommon/common.cpp), which the game runs from the DLL for it.

#include <windows.h>

#include "qcommon/common.h"
#include "win32/win_input.h"

#include <t7_redirect.h>

T7_REDIRECT("?Com_Frame@@YAXXZ");

typedef HANDLE (*CreateWaitableTimerExWFn)(void *attributes, const wchar_t *name, DWORD flags, DWORD access);
typedef BOOL (*SetWaitableTimerFn)(HANDLE timer, const LARGE_INTEGER *due, LONG period, void *routine, void *argument,
                                   BOOL resume);

static long long s_qpcFrequency;        // performance counter ticks per second (0 until the first frame)
static long long s_nextFrame;           // the counter value when the next frame may start
static HANDLE s_frameTimer;             // a high-resolution waitable timer, or 0 (then Sleep)
static SetWaitableTimerFn s_setTimer;

static long long Com_Qpc()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return now.QuadPart;
}

// The exe imports neither function: they come from kernel32 itself.
static void Com_CreateFrameTimer()
{
	HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
	if (!kernel32)
		return;
	auto create = (CreateWaitableTimerExWFn)GetProcAddress(kernel32, "CreateWaitableTimerExW");
	s_setTimer = (SetWaitableTimerFn)GetProcAddress(kernel32, "SetWaitableTimer");
	if (create && s_setTimer)
		s_frameTimer = create(nullptr, nullptr, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,
		                      0x1F0003 /* TIMER_ALL_ACCESS */);
}

// Sleeps about `ticks`: on the timer for all but the last half millisecond, which is spun through; without the timer,
// Sleep(1) while a millisecond or more is left beyond that. The low latency modes wait with it too
// (enhanced/gfx_vk/r_latency.cpp).
void Com_SleepTicks(long long ticks)
{
	long long spin = s_qpcFrequency / 2000;
	if (ticks > spin)
	{
		long long sleep100ns = (ticks - spin) * 10000000 / s_qpcFrequency;
		if (s_frameTimer)
		{
			LARGE_INTEGER due;
			due.QuadPart = -sleep100ns;  // relative
			if (s_setTimer(s_frameTimer, &due, 0, nullptr, nullptr, 0))
			{
				WaitForSingleObject(s_frameTimer, 0xFFFFFFFF);
				return;
			}
		}
		if (sleep100ns >= 10000)
		{
			Sleep(1);
			return;
		}
	}
	long long end = Com_Qpc() + ticks;
	while (Com_Qpc() < end)
		;
}

// src: Com_FrameWait. Enhanced: the cadence and the precise wait (see the top of this file); minMsec, the original's
// whole-millisecond wait, isn't used. Returns the frame's msec on the game's millisecond clock (at least 1) and sets
// com_frameTime, as the original.
int Com_FrameWait(int maxFps, int minMsec)
{
	(void)minMsec;
	if (!s_qpcFrequency)
	{
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		s_qpcFrequency = frequency.QuadPart;
		Com_CreateFrameTimer();
	}
	long long period = maxFps > 0 ? s_qpcFrequency / maxFps : 0;
	long long millisecond = s_qpcFrequency / 1000;
	for (;;)
	{
		Com_EventLoop(false);
		int now = Sys_Milliseconds();
		if (now - com_frameTime < 0)
			com_frameTime = now;
		int msec = now - com_frameTime;
		long long qpc = Com_Qpc();
		if (msec >= 1 && qpc >= s_nextFrame)
		{
			// the next frame one period after this one was due, unless this one is more than a period late
			s_nextFrame = period && qpc - s_nextFrame < period ? s_nextFrame + period : qpc + period;
			com_frameTime = now;
			return msec;
		}
		long long wait = msec < 1 ? millisecond / 4 : s_nextFrame - qpc;  // the clock's next tick, or the deadline
		if (wait > millisecond)
			wait = millisecond;  // the event loop at least once a millisecond
		Com_SleepTicks(wait);
	}
}
