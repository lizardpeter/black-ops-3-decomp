// NVIDIA Reflex and AMD Radeon Anti-Lag 2 (vk_latency.h).

#include "vk_device.h"

// Longest wait for a driver to say a frame may start: past it the frame starts anyway. A driver that never answers must not
// stop the game.
static const uint64_t SLEEP_TIMEOUT = 100000000;  // 100 ms

static bool IsReflex(unsigned int mode)
{
	return mode == GFXVK_LATENCY_REFLEX || mode == GFXVK_LATENCY_REFLEX_BOOST;
}

// The swap chain's sleep mode, with the lock held
static void ApplyReflexMode()
{
	const GfxVkLatency &latency = gfxVk.latency;
	if (!latency.reflex || !latency.swapChain)
		return;
	VkLatencySleepModeInfoNV info = {VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV};
	info.lowLatencyMode = IsReflex(latency.mode);
	info.lowLatencyBoost = latency.mode == GFXVK_LATENCY_REFLEX_BOOST;
	vk.SetLatencySleepModeNV(gfxVk.device, gfxVk.swap.swapchain, &info);
}

static void AntiLagUpdate(AmdAntiLagMode mode, AmdAntiLagStage stage, unsigned long long frame)
{
	const AmdAntiLagPresentationInfo presentation = {(VkStructureType)AMD_STRUCTURE_ANTI_LAG_PRESENTATION_INFO, nullptr, stage, frame};
	const AmdAntiLagData data = {(VkStructureType)AMD_STRUCTURE_ANTI_LAG_DATA, nullptr, mode, 0,
		mode == AMD_ANTI_LAG_ON ? &presentation : nullptr};
	vk.AntiLagUpdateAMD(gfxVk.device, &data);
}

bool GfxVkLatency_Create()
{
	GfxVkLatency &latency = gfxVk.latency;
	latency.reflex = latency.reflex && vk.SetLatencySleepModeNV && vk.LatencySleepNV && vk.SetLatencyMarkerNV;
	latency.antiLag = latency.antiLag && vk.AntiLagUpdateAMD;
	if (!latency.reflex)
		return true;
	VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
	type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
	const VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
	return vk.CreateSemaphore(gfxVk.device, &info, nullptr, &latency.sleep) == VK_SUCCESS;
}

bool GfxVkLatency_Has(unsigned int mode)
{
	switch (mode)
	{
	case GFXVK_LATENCY_OFF:
	case GFXVK_LATENCY_BUILT_IN:
		return true;
	case GFXVK_LATENCY_REFLEX:
	case GFXVK_LATENCY_REFLEX_BOOST:
		return gfxVk.latency.reflex;
	case GFXVK_LATENCY_ANTI_LAG:
		return gfxVk.latency.antiLag;
	default:
		return false;
	}
}

void GfxVkLatency_SetMode(unsigned int mode)
{
	GfxVkLatency &latency = gfxVk.latency;
	const unsigned int before = latency.mode;
	if (before == mode || !GfxVkLatency_Has(mode))
		return;
	{
		const HeldLock held(&latency.lock);
		latency.mode = mode;
		if (IsReflex(before) || IsReflex(mode))
			ApplyReflexMode();
	}
	if (before == GFXVK_LATENCY_ANTI_LAG)
		AntiLagUpdate(AMD_ANTI_LAG_OFF, AMD_ANTI_LAG_STAGE_INPUT, 0);
}

unsigned long long GfxVkLatency_NextNumber()
{
	GfxVkLatency &latency = gfxVk.latency;
	const unsigned long long presented = __atomic_load_n(&latency.presented, __ATOMIC_ACQUIRE);
	return latency.number = (presented > latency.number ? presented : latency.number) + GFXVK_LATENCY_ROOM;
}

void GfxVkLatency_SwapChainGone()
{
	const HeldLock held(&gfxVk.latency.lock);
	gfxVk.latency.swapChain = false;
}

void GfxVkLatency_SwapChainMade()
{
	const HeldLock held(&gfxVk.latency.lock);
	gfxVk.latency.swapChain = true;
	if (IsReflex(gfxVk.latency.mode))
		ApplyReflexMode();
}

void GfxVkLatency_Sleep(unsigned long long frame)
{
	GfxVkLatency &latency = gfxVk.latency;
	if (latency.mode == GFXVK_LATENCY_ANTI_LAG)
		AntiLagUpdate(AMD_ANTI_LAG_ON, AMD_ANTI_LAG_STAGE_INPUT, frame);
	if (!IsReflex(latency.mode))
		return;
	VkLatencySleepInfoNV info = {VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV};
	info.signalSemaphore = latency.sleep;
	info.value = latency.slept + 1;
	{
		// the call returns at once: it is the semaphore that is waited for, without the lock
		const HeldLock held(&latency.lock);
		if (!latency.swapChain || vk.LatencySleepNV(gfxVk.device, gfxVk.swap.swapchain, &info) != VK_SUCCESS)
			return;
	}
	latency.slept++;
	VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
	wait.semaphoreCount = 1;
	wait.pSemaphores = &latency.sleep;
	wait.pValues = &latency.slept;
	vk.WaitSemaphores(gfxVk.device, &wait, SLEEP_TIMEOUT);
}

void GfxVkLatency_Mark(unsigned long long frame, VkLatencyMarkerNV marker)
{
	GfxVkLatency &latency = gfxVk.latency;
	if (!IsReflex(latency.mode) || !frame)
		return;
	const HeldLock held(&latency.lock);
	if (!latency.swapChain)
		return;
	VkSetLatencyMarkerInfoNV info = {VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV};
	info.presentID = frame;
	info.marker = marker;
	vk.SetLatencyMarkerNV(gfxVk.device, gfxVk.swap.swapchain, &info);
}

unsigned long long GfxVkLatency_BeforePresent()
{
	GfxVkLatency &latency = gfxVk.latency;
	__atomic_store_n(&latency.presented, latency.drawn ? latency.drawn : latency.presented + 1, __ATOMIC_RELEASE);
	GfxVkLatency_Mark(latency.drawn, VK_LATENCY_MARKER_PRESENT_START_NV);
	if (latency.mode == GFXVK_LATENCY_ANTI_LAG && latency.drawn)
		AntiLagUpdate(AMD_ANTI_LAG_ON, AMD_ANTI_LAG_STAGE_PRESENT, latency.drawn);
	return latency.presented;
}

void GfxVkLatency_AfterPresent()
{
	GfxVkLatency_Mark(gfxVk.latency.drawn, VK_LATENCY_MARKER_PRESENT_END_NV);
}
