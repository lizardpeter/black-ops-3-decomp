// gfx_vk/vk_latency.h: the low latency modes in the device layer (P0103; docs/low-latency.md). From black-ops-2-decomp.
// Each holds the game back at the start of a frame, before the frame reads its input, so that the frame doesn't then wait
// in a queue behind others.
// - GFXVK_LATENCY_REFLEX: NVIDIA Reflex, VK_NV_low_latency2. The driver decides the wait (GfxVkLatency_Sleep) from the
//   markers each frame sets on its way.
// - GFXVK_LATENCY_ANTI_LAG: AMD Radeon Anti-Lag 2, VK_AMD_anti_lag. The driver waits inside GfxVkLatency_Sleep, and is told
//   of the frame's present.
// - GFXVK_LATENCY_BUILT_IN: any GPU. The device layer only says when frames are sent and shown; the waiting is the
//   caller's (frame_pacer.h, r_latency.cpp).
//
// A frame's number is also the id its present is given, and those must go up. Pictures that belong to no frame of the game's (a
// loading screen's) are presented in between, so frames' numbers leave room for them.
#pragma once

#include "vk_api.h"
#include "vk_lock.h"

enum GfxVkLatencyMode : unsigned int
{
	GFXVK_LATENCY_OFF,
	GFXVK_LATENCY_BUILT_IN,
	GFXVK_LATENCY_REFLEX,
	GFXVK_LATENCY_REFLEX_BOOST,    // and the GPU's clocks kept up when the CPU is the limit
	GFXVK_LATENCY_ANTI_LAG,
	GFXVK_LATENCY_MODES,

	GFXVK_LATENCY_ROOM = 256,      // from one frame's number to the next
};

// VK_AMD_anti_lag, which our Vulkan headers are too old for. Khronos' names less the prefix.
enum : int
{
	AMD_STRUCTURE_ANTI_LAG_FEATURES = 1000476000,
	AMD_STRUCTURE_ANTI_LAG_DATA = 1000476001,
	AMD_STRUCTURE_ANTI_LAG_PRESENTATION_INFO = 1000476002,
};
struct AmdAntiLagFeatures { VkStructureType sType; void *pNext; VkBool32 antiLag; };
enum AmdAntiLagMode : int { AMD_ANTI_LAG_DRIVER_CONTROL = 0, AMD_ANTI_LAG_ON = 1, AMD_ANTI_LAG_OFF = 2 };
enum AmdAntiLagStage : int { AMD_ANTI_LAG_STAGE_INPUT = 0, AMD_ANTI_LAG_STAGE_PRESENT = 1 };
struct AmdAntiLagPresentationInfo { VkStructureType sType; void *pNext; AmdAntiLagStage stage; uint64_t frameIndex; };
struct AmdAntiLagData
{
	VkStructureType sType;
	const void *pNext;
	AmdAntiLagMode mode;
	uint32_t maxFPS;
	const AmdAntiLagPresentationInfo *pPresentationInfo;
};

struct GfxVkLatency
{
	bool reflex, antiLag;                // the device has it, and it is enabled
	VkSemaphore sleep;                   // timeline: Reflex signals it when the frame may start
	uint64_t slept;
	volatile unsigned int mode;          // GfxVkLatencyMode, set between frames by the thread that sleeps
	unsigned long long number;           // the last number given out
	unsigned long long drawn;            // the frame the render thread is drawing, 0 when it isn't one of the game's
	volatile unsigned long long presented;  // the last number given to a present
	// The caller's, for the built-in mode, or null. On the render thread.
	void (*onSubmit)(unsigned long long point);  // a frame's drawing was sent: finished once the GPU is past the point
	void (*onReady)();                   // the render thread can take the next frame
	bool swapChain;                      // there is one, and it isn't being replaced
	GfxVkLock lock;                      // that, and the calls that name it
};

bool GfxVkLatency_Create();
bool GfxVkLatency_Has(unsigned int mode);
// The mode from the next GfxVkLatency_Sleep on; one the device lacks changes nothing. On the thread that sleeps.
void GfxVkLatency_SetMode(unsigned int mode);
unsigned long long GfxVkLatency_NextNumber();  // for a frame, on the thread that sleeps

// The start of a frame, before it reads its input: returns when the driver thinks it should.
void GfxVkLatency_Sleep(unsigned long long frame);
void GfxVkLatency_Mark(unsigned long long frame, VkLatencyMarkerNV marker);

// The device layer's own: around the swap chain's replacement (from the first on no thread names it; a new one is told the
// mode), and around a present.
void GfxVkLatency_SwapChainGone();
void GfxVkLatency_SwapChainMade();
unsigned long long GfxVkLatency_BeforePresent();  // returns the present's id
void GfxVkLatency_AfterPresent();
