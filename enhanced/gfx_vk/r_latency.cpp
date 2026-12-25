// P0103: the low latency modes around the game's frame, from black-ops-2-decomp's P0166 (docs/low-latency.md): the wait at
// the start of each main-thread frame, and the built-in mode's clockwork (frame_pacer.h).
//
// The main thread waits here just before the frame's keys and mouse are read (enhanced/client/cl_keys.cpp), after the frame
// cap's wait and r_maxFrameLatency's. The wait is the vendor's (vk_latency.h) or, in the built-in mode, until the moment
// this frame would reach the GPU just as it runs out of work. A frame's number goes with it from here through the hand-over
// to the render thread's submission and present.
//
// The render thread takes the next frame when it is through with the present and with the wait for a free frame slot
// (GfxVk_BeginFrame), so that both are one wait on the main thread's side: the pacer's `present`.
#include "r_latency.h"

#include <windows.h>

#include "../frame_pacer.h"
#include "universal/dvar.h"
#include "vk_device.h"
#include "vk_platform.h"

void Com_SleepTicks(long long ticks);  // enhanced/qcommon/common.cpp: to a few microseconds

const dvar_t *r_lowLatency;

namespace
{
u64 s_frame;                       // the main thread's frame
volatile u64 s_handed;             // the last frame handed to the render thread
volatile u64 s_submitted;          // the last frame sent to the GPU
volatile double s_handedAt;        // when
double s_waitBegan;                // the main thread's wait for the render thread
struct { const char *volatile frontEnd; volatile u64 frame; } s_buffers[2];  // the frame in each frontend buffer
unsigned int s_logged = ~0u;       // the mode the log was last told

double PerSecond()
{
	static double ticks;
	if (!ticks)
	{
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		ticks = (double)frequency.QuadPart;
	}
	return ticks;
}

double Microseconds()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return (double)now.QuadPart * 1000000.0 / PerSecond();
}

// ---- the built-in mode -------------------------------------------------------------------------------------------
// The pacer is told of submissions by the render thread and of finished frames by a thread that waits for them, and asked
// by the main thread.
struct
{
	GfxVkLock lock;
	FramePacer pacer;
	bool tracking;                 // the mode is on, and the pacer up to date
	unsigned int generation;       // counts the times tracking started
	u64 points[FramePacer::KEPT];  // where the GPU is through with each submission the pacer knows
	double starts[16];             // of the frames, moved on by what the main thread then waited
	GfxVkSignal *submitted;
	GfxVkThread *thread;
	volatile bool stop;
} s_builtIn;

double &StartOf(u64 frame)
{
	return s_builtIn.starts[frame % 16];
}

void OnSubmit(u64 point)  // the render thread
{
	const u64 frame = gfxVk.latency.drawn;
	const double now = Microseconds();
	{
		const HeldLock held(&s_builtIn.lock);
		FramePacer &pacer = s_builtIn.pacer;
		if (gfxVk.latency.mode != GFXVK_LATENCY_BUILT_IN)
			s_builtIn.tracking = false;
		else
		{
			if (!s_builtIn.tracking)
			{
				s_builtIn.tracking = true;
				s_builtIn.generation++;
				pacer = {};
			}
			s_builtIn.points[pacer.submittedCount % FramePacer::KEPT] = point;
			pacer.Submitted(now, frame ? now - StartOf(frame) : 0.0);
			pacer.PresentStarts(now);
		}
	}
	if (frame)
		s_submitted = frame;
	GfxVkPlatform_Signal(s_builtIn.submitted);
}

void OnReady()  // the render thread
{
	const HeldLock held(&s_builtIn.lock);
	if (s_builtIn.tracking)
		s_builtIn.pacer.PresentReturned(Microseconds());
}

void WatchFinished()
{
	while (!s_builtIn.stop)
	{
		unsigned int generation, finished;
		uint64_t point = 0;
		{
			const HeldLock held(&s_builtIn.lock);
			const FramePacer &pacer = s_builtIn.pacer;
			generation = s_builtIn.generation;
			finished = pacer.finishedCount;
			if (s_builtIn.tracking && finished != pacer.submittedCount)
				point = s_builtIn.points[finished % FramePacer::KEPT];
		}
		if (!point)
		{
			GfxVkPlatform_Wait(s_builtIn.submitted, 100);
			continue;
		}
		VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
		wait.semaphoreCount = 1;
		wait.pSemaphores = &gfxVk.frameTimeline.semaphore;
		wait.pValues = &point;
		const VkResult result = vk.WaitSemaphores(gfxVk.device, &wait, 100000000);  // a tenth of a second, then look at `stop`
		if (result == VK_TIMEOUT)
			continue;
		if (result != VK_SUCCESS)
			return;  // the GPU is gone: the render thread's to deal with
		const double now = Microseconds();
		const HeldLock held(&s_builtIn.lock);
		if (s_builtIn.tracking && s_builtIn.generation == generation && s_builtIn.pacer.finishedCount == finished)
			s_builtIn.pacer.Finished(now);
	}
}

double NextStart(double now)
{
	const HeldLock held(&s_builtIn.lock);
	if (!s_builtIn.tracking)
		return now;
	// a frame handed over is on its way to the GPU
	const bool coming = s_handed != s_submitted && now - s_handedAt < 250000.0;
	return s_builtIn.pacer.NextStart(now, coming ? 1 : 0);
}

// Waits until the pacer's moment, which moves as frames finish: asked again every half millisecond.
void WaitForStart()
{
	const double give = Microseconds() + 250000.0;  // no frame waits longer than this, whatever the pacer says
	for (;;)
	{
		const double now = Microseconds(), wait = NextStart(now) - now;
		if (wait <= 0.0 || now >= give)
			return;
		Com_SleepTicks((long long)((wait < 500.0 ? wait : 500.0) * PerSecond() / 1000000.0) + 1);
	}
}

// ---- the mode ----------------------------------------------------------------------------------------------------
// r_lowLatency as a mode this GPU has. 1, the best there is, is the vendor's own where there is one; so is asking for one the
// GPU doesn't have (settings from another machine).
unsigned int WantedMode()
{
	const int wanted = Dvar_GetInt(r_lowLatency);
	if (wanted <= 0)
		return GFXVK_LATENCY_OFF;
	const unsigned int mode = (unsigned int)wanted - 1;  // 2 is the built-in one, then as GfxVkLatencyMode
	if (mode && GfxVkLatency_Has(mode))
		return mode;
	return gfxVk.latency.reflex ? GFXVK_LATENCY_REFLEX : gfxVk.latency.antiLag ? GFXVK_LATENCY_ANTI_LAG : GFXVK_LATENCY_BUILT_IN;
}
}  // namespace

void R_VkInitLatency()
{
	if (s_builtIn.thread)
		return;
	s_logged = ~0u;
	s_builtIn.tracking = false;
	s_builtIn.stop = false;
	s_builtIn.submitted = GfxVkPlatform_CreateSignal();
	s_builtIn.thread = GfxVkPlatform_StartThread(WatchFinished, true);
	gfxVk.latency.onSubmit = OnSubmit;
	gfxVk.latency.onReady = OnReady;
}

void R_VkShutdownLatency()
{
	gfxVk.latency.onSubmit = nullptr;
	gfxVk.latency.onReady = nullptr;
	if (!s_builtIn.thread)
		return;
	s_builtIn.stop = true;
	GfxVkPlatform_Signal(s_builtIn.submitted);
	GfxVkPlatform_JoinThread(s_builtIn.thread);  // a tenth of a second at most
	GfxVkPlatform_DestroySignal(s_builtIn.submitted);
	s_builtIn.thread = nullptr;
	s_builtIn.submitted = nullptr;
}

void R_VkFrameStart()
{
	if (!s_builtIn.thread)
		return;
	const unsigned int mode = WantedMode();
	GfxVkLatency_SetMode(mode);
	if (mode != s_logged)
	{
		static const char *const names[GFXVK_LATENCY_MODES] = {"low latency mode: off", "low latency mode: built-in",
			"low latency mode: NVIDIA Reflex", "low latency mode: NVIDIA Reflex + Boost", "low latency mode: AMD Radeon Anti-Lag 2"};
		s_logged = mode;
		GfxVkPlatform_Log(names[mode]);
	}
	s_frame = GfxVkLatency_NextNumber();
	if (mode == GFXVK_LATENCY_BUILT_IN)
		WaitForStart();
	else
		GfxVkLatency_Sleep(s_frame);
	StartOf(s_frame) = Microseconds();
	GfxVkLatency_Mark(s_frame, VK_LATENCY_MARKER_SIMULATION_START_NV);
	GfxVkLatency_Mark(s_frame, VK_LATENCY_MARKER_INPUT_SAMPLE_NV);  // it is read next
}

void R_VkRenderThreadWait(bool over)
{
	if (!s_builtIn.thread)
		return;
	const double now = Microseconds();
	if (over)
		StartOf(s_frame) += now - s_waitBegan;
	else
		s_waitBegan = now;
}

void R_VkFrameHandedOver(const char *frontEnd)
{
	if (!s_builtIn.thread)
		return;
	const bool first = s_handed != s_frame;  // (a loading screen hands over several pictures in one of the game's frames)
	const double now = Microseconds();
	if (first)
	{
		GfxVkLatency_Mark(s_frame, VK_LATENCY_MARKER_SIMULATION_END_NV);
		const HeldLock held(&s_builtIn.lock);
		s_builtIn.pacer.HandedOver(now - StartOf(s_frame));
	}
	auto &buffer = s_buffers[s_buffers[0].frontEnd && s_buffers[0].frontEnd != frontEnd];
	buffer.frontEnd = frontEnd;
	buffer.frame = first ? s_frame : 0;
	s_handedAt = now;
	s_handed = s_frame;
}

void R_VkFrameDrawn(const char *frontEnd)
{
	for (auto &buffer : s_buffers)
		if (buffer.frontEnd == frontEnd && buffer.frame)
		{
			gfxVk.latency.drawn = buffer.frame;
			buffer.frame = 0;
		}
}
