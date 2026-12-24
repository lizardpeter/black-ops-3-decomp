// The choice of renderer (enhanced/gfx_vk/renderer_choice.cpp) with this machine's Vulkan: what it reads in config.ini, what it
// does when Vulkan can't start, whatever the step that fails, and after a start that died. Run by test_choice.py.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>

#include "renderer_choice.h"
#include "vk_device.h"
#include "vk_platform.h"

extern bool g_noVulkan;
extern const char *g_cacheFolder, *g_settings;
extern void *(*g_onSymbol)(const char *name, void *found);

#define CHECK(x) \
	do { if (!(x)) { fprintf(stderr, "%s:%d: %s (%s)\n", __FILE__, __LINE__, #x, gfxVk.error); exit(1); } } while (0)

// ---- a Vulkan in which one function is missing or fails -----------------------------------------------------------
typedef unsigned long long u64_t;
typedef u64_t (*Any)(u64_t, u64_t, u64_t, u64_t, u64_t, u64_t);
static const char *const kNames[] = {"vkCreateInstance", "vkDestroyInstance", "vkCreateDevice", "vkDestroyDevice",
	"vkEnumeratePhysicalDevices", "vkEnumerateInstanceExtensionProperties",
	"vkEnumerateDeviceExtensionProperties", "vkCreateCommandPool", "vkDestroyCommandPool", "vkAllocateCommandBuffers", "vkCreateDescriptorPool",
	"vkDestroyDescriptorPool", "vkCreateSemaphore", "vkDestroySemaphore", "vkCreateDescriptorSetLayout", "vkDestroyDescriptorSetLayout",
	"vkCreateSampler", "vkDestroySampler"};
enum { NAMES = sizeof(kNames) / sizeof(kNames[0]) };
static Any s_real[NAMES];
static int s_calls[NAMES];      // that did what they say: not a create that failed or a destroy of nothing
static int s_failing = -1, s_failingCall;
static const char *s_missing;
static void *(*s_instanceSymbol)(void *, const char *), *(*s_deviceSymbol)(void *, const char *);

template <int I>
static u64_t Wrapped(u64_t a, u64_t b, u64_t c, u64_t d, u64_t e, u64_t f)
{
	const bool destroys = !strncmp(kNames[I], "vkDestroy", 9);
	const bool nothing = destroys && !(I == 1 || I == 3 ? a : b);
	if (I == s_failing && !--s_failingCall)
		return (u64_t)(long long)VK_ERROR_INITIALIZATION_FAILED;
	const u64_t result = s_real[I](a, b, c, d, e, f);
	s_calls[I] += !nothing && (destroys || !(int)result);
	return result;
}

template <int I>
static void *Find(const char *name, void *found)
{
	if (!strcmp(name, kNames[I]))
	{
		s_real[I] = (Any)found;
		return (void *)Wrapped<I>;
	}
	if constexpr (I + 1 < NAMES)
		return Find<I + 1>(name, found);
	return found;
}

static void *Replace(const char *name, void *found);

static void *InstanceSymbol(void *instance, const char *name)
{
	return Replace(name, s_instanceSymbol(instance, name));
}

static void *DeviceSymbol(void *device, const char *name)
{
	return Replace(name, s_deviceSymbol(device, name));
}

static void *Replace(const char *name, void *found)
{
	if (!found || (s_missing && !strcmp(name, s_missing)))
		return nullptr;
	if (!strcmp(name, "vkGetInstanceProcAddr"))
		return s_instanceSymbol = (void *(*)(void *, const char *))found, (void *)InstanceSymbol;
	if (!strcmp(name, "vkGetDeviceProcAddr"))
		return s_deviceSymbol = (void *(*)(void *, const char *))found, (void *)DeviceSymbol;
	return Find<0>(name, found);
}

static int Calls(const char *name)
{
	for (int i = 0; i < NAMES; i++)
		if (!strcmp(kNames[i], name))
			return s_calls[i];
	return -1;
}

// Everything made has been destroyed
static bool NothingLeft()
{
	for (const char *what : {"Instance", "Device", "CommandPool", "DescriptorPool", "Semaphore", "DescriptorSetLayout", "Sampler"})
		if (Calls((std::string("vkCreate") + what).c_str()) != Calls((std::string("vkDestroy") + what).c_str()))
			return fprintf(stderr, "a %s is left\n", what), false;
	return !gfxVk.device && !gfxVk.instance;
}

static bool Starting()
{
	return !access((std::string(g_cacheFolder) + "/vulkan_starting").c_str(), F_OK);
}

// ---- config.ini ------------------------------------------------------------------------------------------------
static void TestSetting()
{
	static const struct { const char *text; bool on; } cases[] = {
		{"", false}, {"Vulkan", false}, {"Vulkan =", false}, {"Vulkan = \"", false}, {"Vulkan = \"1\"", true}, {"Vulkan = \"0\"", false},
		{"Vulkan = \"1\" // 0 or 1\r\n", true}, {"VULKAN=1", true}, {"\t vulkan\t=\t\"1\"\r\n", true}, {"Vulkan = \"01\"", true},
		{"Vulkan = \"on\"", false}, {"Vulkan = \"-1\"", false}, {"Vulkan2 = \"1\"", false}, {"NoVulkan = \"1\"", false}, {"Vulka = \"1\"", false},
		{"Vulkan \"1\"", false}, {"//Vulkan = \"1\"", false}, {"// \r\n// Vulkan = 1\r\n", false}, {"/* Vulkan = \"1\" */", false},
		{"/*\r\nVulkan = \"1\"\r\n*/\r\n", false}, {"/* a */\r\nVulkan = \"1\"\r\n", true}, {"// /*\r\nVulkan = \"1\"\r\n", true},
		{"Vulkan = \"0\"\r\nVulkan = \"1\"\r\n", true}, {"Vulkan = \"1\"\nVulkan = \"0\"\n", false},
		{"Vulkan = \"1\"\r\nLateLatch = \"0\"\r\n", true}, {"LateLatch = \"0\"\r\nVulkan = \"1\"", true},
		{"WindowSize = \"640x400\" // text\r\n//Vulkan: draw with Vulkan\r\nVulkan = \"1\" // 0 or 1\r\n", true},
	};
	for (const auto &c : cases)
	{
		// in a block of just its size: reading past it is an error the sanitizer sees
		const unsigned int size = (unsigned int)strlen(c.text);
		char *text = (char *)malloc(size);
		memcpy(text, c.text, size);
		if (GfxVk_SettingIsOn(text, size) != c.on)
			fprintf(stderr, "not %d: %s\n", c.on, c.text), exit(1);
		free(text);
	}
	srand(1);
	for (int i = 0; i < 200000; i++)
	{
		static const char kParts[] = "/*\"= \r\n\tvulkanVULKAN01";
		const unsigned int size = (unsigned int)rand() % 40;
		char *text = (char *)malloc(size);
		for (unsigned int k = 0; k < size; k++)
			text[k] = rand() % 50 ? kParts[rand() % (sizeof(kParts) - 1)] : (char)rand();
		GfxVk_SettingIsOn(text, size);
		free(text);
	}
}

// ---- the choice ------------------------------------------------------------------------------------------------
static const char kOn[] = "Vulkan = \"1\" // 0 or 1\r\n", kOff[] = "Vulkan = \"0\"\r\n";

static void TestChoice()
{
	// not asked for: Vulkan isn't touched, nothing is written
	for (const char *settings : {(const char *)nullptr, kOff})
	{
		g_settings = settings;
		CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_DIRECT3D);
		CHECK(!Calls("vkCreateInstance") && access(g_cacheFolder, F_OK));
	}
	// the setting: marked until the game has shown enough frames
	g_settings = kOn;
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN && gfxVk.device && Starting());
	int frames = 0;
	for (; Starting() && frames < 1000; frames++)
		GfxVk_StartIsGood();
	CHECK(frames == 100);
	GfxVk_Shutdown();
	CHECK(NothingLeft());
	// the next one is as good
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN && Starting());
	GfxVk_StartIsGood();
	GfxVk_Shutdown();
	// that one ended early: Direct3D once, then Vulkan has another chance
	const int instances = Calls("vkCreateInstance");
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN_CRASHED && !gfxVk.device && !Starting());
	CHECK(Calls("vkCreateInstance") == instances);
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN && Starting());
	GfxVk_Shutdown();
	// the command line is above both the setting and the file, and leaves the file alone
	g_settings = kOff;
	CHECK(GfxVk_ChooseRenderer(true) == GFX_RENDERER_VULKAN && Starting());
	for (int i = 0; i < 200; i++)
		GfxVk_StartIsGood();
	CHECK(Starting());
	GfxVk_Shutdown();
	GfxVkPlatform_DeleteFile("vulkan_starting");
	// a folder that can't be written: Vulkan all the same
	const char *folder = g_cacheFolder;
	g_cacheFolder = nullptr;
	g_settings = kOn;
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN);
	GfxVk_StartIsGood();
	GfxVk_Shutdown();
	g_cacheFolder = folder;
	CHECK(NothingLeft());
}

static void Fails(const char *what)
{
	gfxVk.error[0] = 0;
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN_FAILED);
	if (!gfxVk.error[0] || !NothingLeft() || Starting())
		fprintf(stderr, "%s fails: \"%s\"\n", what, gfxVk.error), exit(1);
}

// What can't be destroyed for want of the function to do it is left, and only that.
static void WithoutOne()
{
	int created[NAMES];
	memcpy(created, s_calls, sizeof(created));
	if (!strcmp(s_missing, "vkDestroyInstance") || !strcmp(s_missing, "vkDestroyDevice"))
	{
		CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN_FAILED);
		CHECK(gfxVk.error[0] && !gfxVk.device && !gfxVk.instance && !Starting());
		memcpy(s_calls, created, sizeof(created));
		return;
	}
	Fails(s_missing);
}

static void TestFailures()
{
	g_settings = kOn;
	int count = 0;
	// every function the renderer can't do without, missing
#define X(name) s_missing = "vk" #name; WithoutOne(); count++;
	GFXVK_INSTANCE_FUNCTIONS(X)
	GFXVK_DEVICE_FUNCTIONS(X)
	GFXVK_SWAPCHAIN_FUNCTIONS(X)
#undef X
	s_missing = nullptr;
	// every call that can fail, failing
	for (int i = 0; i < NAMES; i++)
	{
		if (!strncmp(kNames[i], "vkDestroy", 9) || !strcmp(kNames[i], "vkCreateSampler"))
			continue;
		for (int call = 1;; call++)
		{
			s_failing = i;
			s_failingCall = call;
			if (GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN)
			{
				CHECK(call > 1 || !strcmp(kNames[i], "vkEnumerateInstanceExtensionProperties"));  // that one only costs exclusive fullscreen
				GfxVk_Shutdown();
				GfxVkPlatform_DeleteFile("vulkan_starting");
				break;
			}
			s_failingCall = call;
			Fails(kNames[i]);
			count++;
		}
		s_failing = -1;
	}
	CHECK(GfxVk_ChooseRenderer(false) == GFX_RENDERER_VULKAN);  // and none of it broke anything
	GfxVk_Shutdown();
	CHECK(NothingLeft());
	printf("%d failures", count);
}

static void TestNoDriver()
{
	g_settings = kOn;
	Fails("no driver");
	CHECK(GfxVk_ChooseRenderer(true) == GFX_RENDERER_VULKAN_FAILED);
}

int main(int count, char **arguments)
{
	const std::string mode = count > 2 ? arguments[1] : "";
	g_cacheFolder = arguments[2];
	g_onSymbol = Replace;
	if (mode == "setting")
		TestSetting();
	else if (mode == "choice")
		TestChoice();
	else if (mode == "failures")
		TestFailures();
	else if (mode == "nodriver")
		TestNoDriver();
	else if (mode == "noloader")
		g_noVulkan = true, TestNoDriver();
	else
		return 2;
	return 0;
}
