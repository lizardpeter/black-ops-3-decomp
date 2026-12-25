// The low latency modes (docs/low-latency.md): the device layer's half with a driver that has the vendors' extensions, played by
// the functions in `fake`, which stand before the real driver, take the extensions out of what it is asked and write down what
// the renderer said; and the built-in mode's pacer on a simulated game.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../../enhanced/frame_pacer.h"
#include "vk_device.h"
#include "vk_platform.h"

static int s_failures;
static void Check(bool ok, const char *what)
{
	if (!ok)
		std::printf("FAILED: %s\n", what), s_failures++;
}

// The built-in mode's pacer (enhanced/frame_pacer.h) on a simulated game, made as BO3's frame is (docs/low-latency.md): the
// main thread starts frame i as soon as i-1 is handed over and r_maxFrameLatency's wait is through (i-2 has left the GPU),
// works on it for `front` and hands it over, which waits until the render thread is ready again; the render thread records for
// `back`, sends it, presents and is ready once i-1 has left the GPU.
struct Simulated
{
	double latency, period;  // averages, input to the GPU's finish (or the display) and frame to frame
};
enum PresentKind { PRESENT_RETURNS, PRESENT_WAITS_FOR_THE_DISPLAY };

static Simulated Run(bool paced, double frontWork, double backWork, double gpuWork, double noise, PresentKind kind)
{
	std::mt19937 rng(7);
	std::uniform_real_distribution<double> unit(-1, 1);
	const auto vary = [&](double value) { return value * (1 + noise * unit(rng)); };
	FramePacer pacer = {};
	const int frames = 3000, warm = 500;
	const double refresh = 16667;
	struct Event { double at; int kind; double value; };  // what the pacer is told when its time has come
	std::vector<Event> events;
	size_t told = 0;
	int sentCount = 0;
	const auto tell = [&](double now) {
		std::sort(events.begin() + told, events.end(), [](const Event &a, const Event &b) { return a.at < b.at; });
		for (; told < events.size() && events[told].at <= now; ++told)
		{
			const Event &e = events[told];
			if (e.kind == 0)
				pacer.Submitted(e.at, e.value), pacer.PresentStarts(e.at), sentCount++;
			else if (e.kind == 1)
				pacer.Finished(e.at);
			else
				pacer.PresentReturned(e.at);
		}
	};
	std::vector<double> finish(frames), shown(frames);
	double handed = 1000, ready = 0, latency = 0;
	for (int i = 0; i < frames; ++i)
	{
		double now = std::max(handed, i >= 2 ? finish[i - 2] : 0.0);
		tell(now);
		for (;;)
		{
			const double start = pacer.NextStart(now, i > sentCount ? 1 : 0);
			if (!paced || start <= now)
				break;
			now = start < now + 500 ? start : now + 500;  // looked at again every half millisecond, as the game does
			tell(now);
		}
		const double input = now, front = vary(frontWork), back = vary(backWork);
		pacer.HandedOver(front);
		handed = std::max(input + front, ready);
		const double sent = handed + back;
		finish[i] = std::max(sent, i ? finish[i - 1] : 0.0) + vary(gpuWork);
		shown[i] = std::max((std::floor(finish[i] / refresh) + 1) * refresh, i ? shown[i - 1] + refresh : 0.0);
		ready = std::max(sent + 80, kind == PRESENT_RETURNS ? (i ? finish[i - 1] : 0.0) : (i ? shown[i - 1] : 0.0));
		events.push_back({sent, 0, front + back});
		events.push_back({finish[i], 1, 0});
		events.push_back({ready, 2, 0});
		if (i >= warm)
			latency += (kind == PRESENT_WAITS_FOR_THE_DISPLAY ? shown[i] : finish[i]) - input;
	}
	const std::vector<double> &last = kind == PRESENT_WAITS_FOR_THE_DISPLAY ? shown : finish;
	return {latency / (frames - warm), (last[frames - 1] - last[warm]) / (frames - 1 - warm)};
}

static void TestPacer()
{
	const struct { double front, back, gpu; } loads[] = {{800, 1200, 8000}, {2000, 2000, 6900}, {500, 1000, 16000}, {2500, 2500, 5200},
		{4000, 2000, 2000}, {500, 500, 900}, {2000, 1000, 4000}, {1000, 2000, 2100}, {2000, 3500, 3000}};
	for (int kind = 0; kind < 2; ++kind)
		for (const auto &load : loads)
			for (double noise : {0.0, 0.05, 0.15})
			{
				const Simulated free = Run(false, load.front, load.back, load.gpu, noise, PresentKind(kind));
				const Simulated paced = Run(true, load.front, load.back, load.gpu, noise, PresentKind(kind));
				Check(paced.latency <= free.latency * 1.01, "pacing adds latency");
				Check(paced.period <= free.period * 1.01, "pacing costs frames");
				if (load.gpu >= (load.front + load.back) * 4 || kind == PRESENT_WAITS_FOR_THE_DISPLAY)
					Check(paced.latency < free.latency * 0.8, "pacing doesn't cut the queue when the GPU or the display is the limit");
			}
}

namespace fake
{
struct Event
{
	char kind;  // S sleep, M marker, m sleep mode, A anti-lag input, P anti-lag present, a anti-lag off, Q submit, F present
	uint64_t frame;
	uint32_t value;
	VkSwapchainKHR swapChain;
};
static std::vector<Event> events;
static bool nvidia, amd, silent, latencySwapChain;
static int asked;  // the extensions enabled: 1 low latency, 2 present id, 4 anti-lag; features 8 and 16
static PFN_vkGetInstanceProcAddr next;
static PFN_vkGetDeviceProcAddr nextDevice;
static PFN_vkEnumerateDeviceExtensionProperties enumerate;
static PFN_vkGetPhysicalDeviceFeatures2 features2;
static PFN_vkCreateDevice createDevice;
static PFN_vkCreateSwapchainKHR createSwapChain;
static PFN_vkQueueSubmit2 submit;
static PFN_vkQueuePresentKHR present;

static VkResult VKAPI_CALL Enumerate(VkPhysicalDevice physical, const char *layer, uint32_t *count, VkExtensionProperties *out)
{
	const uint32_t room = *count;
	const VkResult result = enumerate(physical, layer, count, out);
	const auto add = [&](const char *name) {
		if (out && *count < room)
			out[*count] = {}, std::strcpy(out[(*count)++].extensionName, name);
	};
	if (nvidia)
		add(VK_NV_LOW_LATENCY_2_EXTENSION_NAME), add(VK_KHR_PRESENT_ID_EXTENSION_NAME);
	if (amd)
		add("VK_AMD_anti_lag");
	return result;
}

// Takes the structures only the fake driver knows out of a chain; `see` looks at each.
template <class See> static const void *Strip(const void *chain, See see)
{
	VkBaseInStructure head = {};
	head.pNext = static_cast<const VkBaseInStructure *>(chain);
	for (VkBaseInStructure *at = &head; at->pNext;)
	{
		if (see(at->pNext))
			at->pNext = at->pNext->pNext;
		else
			at = const_cast<VkBaseInStructure *>(at->pNext);
	}
	return head.pNext;
}

static void VKAPI_CALL Features2(VkPhysicalDevice physical, VkPhysicalDeviceFeatures2 *features)
{
	const void *all = features->pNext;
	features->pNext = const_cast<void *>(Strip(all, [](const VkBaseInStructure *s) {
		VkBaseInStructure *at = const_cast<VkBaseInStructure *>(s);
		if (nvidia && s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR)
			return reinterpret_cast<VkPhysicalDevicePresentIdFeaturesKHR *>(at)->presentId = VK_TRUE, true;
		if (s->sType == (VkStructureType)AMD_STRUCTURE_ANTI_LAG_FEATURES)
			return reinterpret_cast<AmdAntiLagFeatures *>(at)->antiLag = amd, true;
		return false;
	}));
	features2(physical, features);
}

static VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice physical, const VkDeviceCreateInfo *info, const VkAllocationCallbacks *callbacks, VkDevice *device)
{
	VkDeviceCreateInfo real = *info;
	std::vector<const char *> names;
	for (uint32_t i = 0; i < info->enabledExtensionCount; ++i)
	{
		const char *name = info->ppEnabledExtensionNames[i];
		if (nvidia && !std::strcmp(name, VK_NV_LOW_LATENCY_2_EXTENSION_NAME))
			asked |= 1;
		else if (nvidia && !std::strcmp(name, VK_KHR_PRESENT_ID_EXTENSION_NAME))
			asked |= 2;
		else if (!std::strcmp(name, "VK_AMD_anti_lag"))
			asked |= 4;
		else
			names.push_back(name);
	}
	real.enabledExtensionCount = static_cast<uint32_t>(names.size());
	real.ppEnabledExtensionNames = names.data();
	real.pNext = Strip(info->pNext, [](const VkBaseInStructure *s) {
		if (nvidia && s->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR)
			return asked |= reinterpret_cast<const VkPhysicalDevicePresentIdFeaturesKHR *>(s)->presentId ? 8 : 0, true;
		if (s->sType == (VkStructureType)AMD_STRUCTURE_ANTI_LAG_FEATURES)
			return asked |= reinterpret_cast<const AmdAntiLagFeatures *>(s)->antiLag ? 16 : 0, true;
		return false;
	});
	return createDevice(physical, &real, callbacks, device);
}

static VkResult VKAPI_CALL CreateSwapChain(VkDevice device, const VkSwapchainCreateInfoKHR *info, const VkAllocationCallbacks *callbacks, VkSwapchainKHR *swapChain)
{
	VkSwapchainCreateInfoKHR real = *info;
	latencySwapChain = false;
	real.pNext = Strip(info->pNext, [](const VkBaseInStructure *s) {
		if (s->sType != VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV)
			return false;
		latencySwapChain = reinterpret_cast<const VkSwapchainLatencyCreateInfoNV *>(s)->latencyModeEnable;
		return true;
	});
	return createSwapChain(device, &real, callbacks, swapChain);
}

static VkResult VKAPI_CALL Submit(VkQueue queue, uint32_t count, const VkSubmitInfo2 *info, VkFence fence)
{
	VkSubmitInfo2 real = *info;
	uint64_t frame = 0;
	real.pNext = Strip(info->pNext, [&](const VkBaseInStructure *s) {
		if (s->sType != VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV)
			return false;
		frame = reinterpret_cast<const VkLatencySubmissionPresentIdNV *>(s)->presentID;
		return true;
	});
	events.push_back({'Q', frame, 0, VK_NULL_HANDLE});
	return submit(queue, count, &real, fence);
}

static VkResult VKAPI_CALL Present(VkQueue queue, const VkPresentInfoKHR *info)
{
	VkPresentInfoKHR real = *info;
	uint64_t frame = 0;
	real.pNext = Strip(info->pNext, [&](const VkBaseInStructure *s) {
		if (s->sType != VK_STRUCTURE_TYPE_PRESENT_ID_KHR)
			return false;
		frame = reinterpret_cast<const VkPresentIdKHR *>(s)->pPresentIds[0];
		return true;
	});
	events.push_back({'F', frame, 0, info->pSwapchains[0]});
	return present(queue, &real);
}

static VkResult VKAPI_CALL SetLatencySleepMode(VkDevice, VkSwapchainKHR swapChain, const VkLatencySleepModeInfoNV *info)
{
	events.push_back({'m', 0, (info->lowLatencyMode ? 1u : 0u) | (info->lowLatencyBoost ? 2u : 0u), swapChain});
	return VK_SUCCESS;
}

static VkResult VKAPI_CALL LatencySleep(VkDevice device, VkSwapchainKHR swapChain, const VkLatencySleepInfoNV *info)
{
	events.push_back({'S', 0, static_cast<uint32_t>(info->value), swapChain});
	if (!silent)
	{
		const VkSemaphoreSignalInfo signal = {VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO, nullptr, info->signalSemaphore, info->value};
		reinterpret_cast<PFN_vkSignalSemaphore>(nextDevice(device, "vkSignalSemaphore"))(device, &signal);
	}
	return VK_SUCCESS;
}

static void VKAPI_CALL SetLatencyMarker(VkDevice, VkSwapchainKHR swapChain, const VkSetLatencyMarkerInfoNV *info)
{
	events.push_back({'M', info->presentID, static_cast<uint32_t>(info->marker), swapChain});
}

static void VKAPI_CALL AntiLagUpdate(VkDevice, const AmdAntiLagData *data)
{
	const AmdAntiLagPresentationInfo *info = data->pPresentationInfo;
	const bool typed = data->sType == (VkStructureType)AMD_STRUCTURE_ANTI_LAG_DATA &&
		(!info || info->sType == (VkStructureType)AMD_STRUCTURE_ANTI_LAG_PRESENTATION_INFO);
	const char kind = !typed ? '?' : data->mode == AMD_ANTI_LAG_OFF ? 'a' : info && info->stage == AMD_ANTI_LAG_STAGE_INPUT ? 'A' : 'P';
	events.push_back({kind, info ? info->frameIndex : 0, 0, VK_NULL_HANDLE});
}

#define FAKE(function, keep, with) if (!std::strcmp(name, function)) return keep = reinterpret_cast<decltype(keep)>(real), reinterpret_cast<PFN_vkVoidFunction>(with)
static PFN_vkVoidFunction VKAPI_CALL GetDevice(VkDevice device, const char *name)
{
	const PFN_vkVoidFunction real = nextDevice(device, name);
	FAKE("vkCreateSwapchainKHR", createSwapChain, CreateSwapChain);
	FAKE("vkQueueSubmit2", submit, Submit);
	FAKE("vkQueuePresentKHR", present, Present);
	if (nvidia && !std::strcmp(name, "vkSetLatencySleepModeNV"))
		return reinterpret_cast<PFN_vkVoidFunction>(SetLatencySleepMode);
	if (nvidia && !std::strcmp(name, "vkLatencySleepNV"))
		return reinterpret_cast<PFN_vkVoidFunction>(LatencySleep);
	if (nvidia && !std::strcmp(name, "vkSetLatencyMarkerNV"))
		return reinterpret_cast<PFN_vkVoidFunction>(SetLatencyMarker);
	if (amd && !std::strcmp(name, "vkAntiLagUpdateAMD"))
		return reinterpret_cast<PFN_vkVoidFunction>(AntiLagUpdate);
	return real;
}

static PFN_vkVoidFunction VKAPI_CALL GetInstance(VkInstance instance, const char *name)
{
	const PFN_vkVoidFunction real = next(instance, name);
	FAKE("vkEnumerateDeviceExtensionProperties", enumerate, Enumerate);
	FAKE("vkGetPhysicalDeviceFeatures2", features2, Features2);
	FAKE("vkCreateDevice", createDevice, CreateDevice);
	FAKE("vkGetDeviceProcAddr", nextDevice, GetDevice);
	return real;
}
#undef FAKE

static void *Hook(const char *name, void *real)
{
	if (std::strcmp(name, "vkGetInstanceProcAddr"))
		return real;
	next = reinterpret_cast<PFN_vkGetInstanceProcAddr>(real);
	return reinterpret_cast<void *>(GetInstance);
}

static std::string Take()
{
	std::string text;
	for (const Event &e : events)
	{
		text += e.kind;
		if (e.kind == 'M' || e.kind == 'm')
			text += std::to_string(e.value) + (e.kind == 'M' ? ":" : "");
		if (e.kind != 'S' && e.kind != 'm')  // a frame's number as how many frames there were, and what was presented since
		{
			const uint64_t room = GFXVK_LATENCY_ROOM, since = (e.frame + room - 1) % room;
			text += e.frame ? std::to_string((e.frame - 1) / room) + (since ? "+" + std::to_string(since) : "") : "-";
		}
		text += ' ';
	}
	events.clear();
	return text;
}
}  // namespace fake

extern void *(*g_onSymbol)(const char *name, void *found);  // platform_host.cpp
static int s_submitted;

static void CheckCalls(const char *what, const char *want)
{
	const std::string got = fake::Take();
	Check(got == want, what);
	if (got != want)
		std::printf("     called %s\n     wanted %s\n", got.c_str(), want);
}

static void Draw(GfxVkImage *shown, bool vsync)
{
	VkCommandBuffer cmd = GfxVk_BeginFrame();
	GfxVkImage_Transition(cmd, shown, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	const VkClearColorValue color = {{0.5f, 0.5f, 0.5f, 1}};
	const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
	vk.CmdClearColorImage(cmd, shown->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &all);
	Check(GfxVk_EndFrame(shown, vsync) && GfxVk_LastPresented(), "a frame drawn and presented");
}

static void TestDevice(int vendor)
{
	fake::nvidia = vendor == 1;
	fake::amd = vendor == 2;
	fake::silent = false;
	fake::asked = 0;
	const GfxVkInitParms parms = {true, false};
	if (!GfxVk_Init(&parms) || !GfxVk_AttachWindow(nullptr))
	{
		std::printf("%s\n", gfxVk.error);
		return Check(false, "the device with the fake driver");
	}
	GfxVkImage shown;
	GfxVkImageParms image = {};
	image.format = VK_FORMAT_R8G8B8A8_UNORM;
	image.width = image.height = 64;
	image.depth = image.mipLevels = image.arrayLayers = 1;
	image.samples = VK_SAMPLE_COUNT_1_BIT;
	image.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	Check(GfxVkImage_Create(&shown, &image), "the picture");
	// one of the game's frames, as r_latency.cpp has them
	u64 frame = 0;
	const auto gameFrame = [&] {
		frame = GfxVkLatency_NextNumber();
		GfxVkLatency_Sleep(frame);
		GfxVkLatency_Mark(frame, VK_LATENCY_MARKER_SIMULATION_START_NV);
		GfxVkLatency_Mark(frame, VK_LATENCY_MARKER_INPUT_SAMPLE_NV);
		GfxVkLatency_Mark(frame, VK_LATENCY_MARKER_SIMULATION_END_NV);
		gfxVk.latency.drawn = frame;
		Draw(&shown, false);
	};
	Draw(&shown, false);  // a loading screen's: present 1, on a swap chain made for it
	fake::events.clear();
	if (vendor == 0)
	{
		Check(!fake::asked && !fake::latencySwapChain && GfxVkLatency_Has(GFXVK_LATENCY_BUILT_IN) && !GfxVkLatency_Has(GFXVK_LATENCY_REFLEX) &&
			!GfxVkLatency_Has(GFXVK_LATENCY_REFLEX_BOOST) && !GfxVkLatency_Has(GFXVK_LATENCY_ANTI_LAG), "neither extension: only the built-in mode is there");
		GfxVkLatency_SetMode(GFXVK_LATENCY_REFLEX);
		Check(gfxVk.latency.mode == GFXVK_LATENCY_OFF, "a mode the device lacks is set");
		GfxVkLatency_SetMode(GFXVK_LATENCY_BUILT_IN);
		s_submitted = 0;
		gfxVk.latency.onSubmit = [](u64 point) { s_submitted += point == gfxVk.frameTimeline.submitted; };
		gfxVk.latency.onReady = [] { s_submitted += 100; };
		gameFrame(), gameFrame();
		CheckCalls("built-in: driver calls around the frames", "Q- Q- F- Q- Q- F- ");
		Check(s_submitted == 202, "the built-in mode isn't told of each frame");
	}
	else if (vendor == 1)
	{
		Check(fake::asked == (1 | 2 | 8) && fake::latencySwapChain && GfxVkLatency_Has(GFXVK_LATENCY_REFLEX) && !GfxVkLatency_Has(GFXVK_LATENCY_ANTI_LAG),
			"Reflex: the extensions and the present id feature enabled, the swap chain made for it");
		gameFrame();
		CheckCalls("off: the frames keep their numbers, nothing else is called", "Q1 Q1 F1 ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_REFLEX);
		gameFrame(), gameFrame();
		CheckCalls("on: sleep, then every marker in order under one number, on the submissions and the present too",
			"m1 S M0:2 M6:2 M1:2 M2:2 Q2 Q2 M3:2 M4:2 F2 M5:2 S M0:3 M6:3 M1:3 M2:3 Q3 Q3 M3:3 M4:3 F3 M5:3 ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_REFLEX_BOOST);
		CheckCalls("boost asks for the clocks too", "m3 ");
		const VkSwapchainKHR before = gfxVk.swap.swapchain;
		Draw(&shown, true);
		Check(gfxVk.swap.swapchain != before && fake::events.size() == 4 && fake::events[1].kind == 'm' && fake::events[1].value == 3 &&
			fake::events[1].swapChain == gfxVk.swap.swapchain, "a new swap chain is put in the mode at once");
		fake::events.clear();
		gfxVk.latency.drawn = frame;  // a frame drawn before that present, sent after it
		Draw(&shown, true);
		CheckCalls("a number at or below the last present's isn't used again", "Q- Q- F3+2 ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_OFF);
		CheckCalls("off again tells the driver", "m0 ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_REFLEX);
		fake::silent = true;
		const auto start = std::chrono::steady_clock::now();
		GfxVkLatency_Sleep(++frame);
		const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		Check(waited > 0.05 && waited < 1.0, "a driver that never answers holds a frame a tenth of a second, no longer");
		GfxVk_DetachWindow();
		fake::events.clear();
		GfxVkLatency_Sleep(++frame);
		GfxVkLatency_Mark(frame, VK_LATENCY_MARKER_SIMULATION_START_NV);
		CheckCalls("without a swap chain nothing is called", "");
	}
	else
	{
		Check(fake::asked == (4 | 16) && !fake::latencySwapChain && GfxVkLatency_Has(GFXVK_LATENCY_ANTI_LAG) && !GfxVkLatency_Has(GFXVK_LATENCY_REFLEX),
			"Anti-Lag 2: the extension and its feature enabled");
		gameFrame();
		CheckCalls("off: nothing called", "Q- Q- F- ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_ANTI_LAG);
		gameFrame(), gameFrame();
		CheckCalls("on: told before the input and before the present, with the same frame number", "A2 Q- Q- P2 F- A3 Q- Q- P3 F- ");
		GfxVkLatency_SetMode(GFXVK_LATENCY_BUILT_IN);
		gameFrame();
		CheckCalls("another mode turns it off once", "a- Q- Q- F- ");
	}
	GfxVkImage_Destroy(&shown);
	GfxVk_Shutdown();
}

int main()
{
	TestPacer();
	g_onSymbol = fake::Hook;
	for (int vendor = 0; vendor < 3; ++vendor)
		TestDevice(vendor);
	std::printf("%s: the low latency modes, %d failed\n", s_failures ? "FAIL" : "ok", s_failures);
	return s_failures != 0;
}
