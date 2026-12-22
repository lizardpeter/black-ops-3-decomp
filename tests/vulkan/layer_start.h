// The `start` part of test_layer.cpp: the renderer's start both ways, then a game's worth of it on Vulkan alone.
//
// The monitors and the window come from a Windows described by the test. The engine's data that the start fills is in one list
// (GLOBALS): after the original's reconstruction has run against a Direct3D that remembers, and the Vulkan version against
// Vulkan, every word of it must be the same, or be alike objects.
#pragma once

#include <setjmp.h>

// ---- Windows ----------------------------------------------------------------------------------------------------
struct Monitor
{
	const char *name;
	DWORD flags;
	int x, y;
	DEVMODEA modes[8];             // until one without a width
	u32 width, height, rate;       // now; 0: Windows doesn't say
};
static const Monitor *s_monitors;
static u32 s_monitorTotal, s_windowOn;
static u32 s_rawInput;
static jmp_buf s_ended;

BOOL EnumDisplayDevicesA(const char *device, DWORD i, DISPLAY_DEVICEA *out, DWORD)
{
	CHECK(!device && out->cb == sizeof(*out), "EnumDisplayDevicesA");
	if (i >= s_monitorTotal)
		return 0;
	strcpy(out->DeviceName, s_monitors[i].name);
	out->StateFlags = s_monitors[i].flags;
	return 1;
}
BOOL EnumDisplaySettingsA(const char *device, DWORD i, DEVMODEA *out)
{
	CHECK(out->dmSize == sizeof(*out), "EnumDisplaySettingsA");
	for (u32 m = 0; m < s_monitorTotal; m++)
	{
		const Monitor *monitor = &s_monitors[m];
		if (strcmp(monitor->name, device))
			continue;
		if (i == ENUM_CURRENT_SETTINGS)
		{
			out->dmPositionX = monitor->x, out->dmPositionY = monitor->y;
			out->dmPelsWidth = monitor->width, out->dmPelsHeight = monitor->height, out->dmDisplayFrequency = monitor->rate;
			return monitor->width != 0;
		}
		if (i >= 8 || !monitor->modes[i].dmPelsWidth)
			return 0;
		out->dmPelsWidth = monitor->modes[i].dmPelsWidth, out->dmPelsHeight = monitor->modes[i].dmPelsHeight;
		out->dmBitsPerPel = monitor->modes[i].dmBitsPerPel, out->dmDisplayFrequency = monitor->modes[i].dmDisplayFrequency;
		return 1;
	}
	return 0;
}
HMONITOR MonitorFromWindow(HWND window, DWORD flags)
{
	CHECK(window == win_hWnd && flags == MONITOR_DEFAULTTONEAREST, "MonitorFromWindow");
	return (HMONITOR)(unsigned long long)(s_windowOn + 1);
}
BOOL GetMonitorInfoA(HMONITOR monitor, MONITORINFO *out)
{
	const u32 i = (u32)(unsigned long long)monitor - 1;
	if (i >= s_monitorTotal)
		return 0;
	const Monitor *m = &s_monitors[i];
	out->rcMonitor = {m->x, m->y, m->x + (int)m->width, m->y + (int)m->height};
	if (out->cbSize == sizeof(MONITORINFOEXA))
		strcpy(((MONITORINFOEXA *)out)->szDevice, m->name);
	return 1;
}
int GetSystemMetrics(int index) { return index == SM_CXSCREEN ? 1111 : index == SM_CYSCREEN ? 777 : 0; }
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE *device, UINT count, UINT size)
{
	CHECK(count == 1 && size == sizeof(*device) && device->hwndTarget == win_hRawInputWnd && device->usUsage == HID_USAGE_GENERIC_MOUSE, "raw input");
	s_rawInput++;
	return 1;
}
long long SendMessageA(HWND, UINT, unsigned long long, long long) { abort(); }
HANDLE CreateEventA(void *, BOOL manual, BOOL set, const char *) { Log("event %d %d;", manual, set); return (HANDLE)0x808; }
DWORD ResumeThread(HANDLE thread) { Log("resume %p;", thread); return 1; }
BOOL QueryPerformanceCounter(LARGE_INTEGER *out) { out->QuadPart = 0x123456789; return 1; }

// ---- the engine --------------------------------------------------------------------------------------------------
HWND win_hWnd = (HWND)0x10010, win_hRawInputWnd = (HWND)0x20020;
HANDLE sys_threadHandle[SYS_THREAD_VIDEO + 1];
int dx_desktopWidth, dx_desktopHeight, dx_monitorWidth, dx_monitorHeight, dx_gpuCountDetected;
bool dx_monitorSizeKnown, dx_needVideoChange, dx_needFullscreen, unk_158835227;
void *dx_stereoHandle;
int unk_159B7FA48;
char unk_159B7FA4C[0x200];
extern const GUID IID_IDXGIDevice1, IID_IDXGIAdapter1, IID_IDXGIFactory1;
const GUID IID_IDXGIDevice1 = {}, IID_IDXGIAdapter1 = {}, IID_IDXGIFactory1 = {};
char gfxCmdBufSourceState[STATE_ROOM], *backEndData;

#define DVAR(name) static int s_##name; const dvar_t *name = (const dvar_t *)&s_##name;
DVAR(r_monitor) DVAR(r_currentMonitor) DVAR(r_monitorCount) DVAR(r_fullscreen) DVAR(unk_1486BEFB8) DVAR(r_modelLodLimit)
#undef DVAR
void Dvar_SetInt(const dvar_t *dvar, int value, DvarSetSource source)
{
	CHECK(source == DVAR_SOURCE_INTERNAL || source == DVAR_SOURCE_EXTERNAL, "a dvar's source");
	*(int *)const_cast<dvar_t *>(dvar) = value;
}
void Dvar_SetBool(const dvar_t *dvar, bool value, DvarSetSource) { *(int *)const_cast<dvar_t *>(dvar) = value; }
void Dvar_SetModifiedCallback(const dvar_t *dvar, void (*callback)()) { Log("callback %d %d;", dvar == r_modelLodLimit, callback == sub_141DFDD80); }
void sub_141DFDD80() {}
const char *va(const char *format, ...)
{
	static char text[512];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return text;
}
void sub_141DA7670(const char *message)
{
	Log("ended: %s;", message);
	longjmp(s_ended, 1);
}
void sub_141DD2FF0() { Log("2FF0;"); }
void sub_141DAA490() { Log("low;"); }
void sub_141DA9940(bool a) { Log("chosen %d;", a); }
void sub_142211480(const char *a) { Log("saved %d;", a != nullptr); }
void sub_141DA93E0(int width, int height, int source) { Log("mode %dx%d %d;", width, height, source); }
void sub_141DAB810(const GfxWindowParms *parms) { Log("place %d;", parms->displayWidth); }
void sub_141DAC3E0() { abort(); }

// s_memory: the same addresses on both sides
static size_t s_memoryUsed;
enum : size_t { MEMORY_ROOM = 1ull << 30 };
void *_PMem_Alloc(unsigned long long size, unsigned long long alignment, void *, int type)
{
	CHECK(type == 2, "memory of type %d", type);
	s_memoryUsed = (s_memoryUsed + alignment - 1) & ~(size_t)(alignment - 1);
	char *at = s_memory + s_memoryUsed;
	s_memoryUsed += size;
	if (s_memoryUsed > MEMORY_ROOM)
		abort();
	return at;
}
static GfxImage s_white[2], *s_whiteNow;
void *DB_FindXAssetHeader(int type, const char *name, bool, int)
{
	CHECK(type == ASSET_TYPE_IMAGE && !strcmp(name, "$white"), "an asset of type %d, %s", type, name);
	return s_whiteNow;
}
void sub_14156A7D0(void *function)
{
	Log("noise;");
	static const short values[64] = {1, 2, 3};
	static const unsigned short indices[12] = {0, 1, 2};
	sub_141D7EE20(nullptr, values, sizeof(values), indices, sizeof(indices));
	CHECK(((void **)function)[7] == function, "a function that isn't in itself");
}
static void *MakeHeap(void *memory, unsigned int size, int a, int b, void *, const char *name, int) { Log("heap %X %d %d %s;", size, a, b, name); return memory; }
void *sub_141D9C810(GfxGlyphMemory *, long) { return nullptr; }
void sub_141D9C840(GfxGlyphMemory *, void *) {}
void *sub_141D9C860(GfxGlyphMemory *, long, long, void *) { return nullptr; }
static int s_glyphsFail;
int sub_142924D60(GfxGlyphMemory *, void **library) { *library = (void *)0xF7F7; return s_glyphsFail; }
void sub_142929A50(void *library) { Log("modules %p;", library); }
void sub_141D9CA40() { Log("glyphs;"); }
void sub_141D6AFC0() { Log("AFC0;"); }
void sub_141D86C50() { Log("6C50;"); }
void R_BeginFrame() { Log("frame;"); }
void sub_141DE28B0() { Log("28B0;"); }
void Material_Init() { Log("materials;"); }
unsigned int sub_141362390(void *) { return 0; }
void Sys_CreateThread(void *function, int index)
{
	Log("thread %d %d;", function == (void *)sub_141362390, index);
	sys_threadHandle[index] = (HANDLE)0x7E7E;
}
// What the start fills: everything is compared, so it is one list.
#define GLOBALS(X) \
	X(void *, unk_148704FD0, ) X(void *, unk_148704FD8, ) X(void *, unk_15467D100, [3]) X(void *, unk_15465FC68, [3]) X(void *, unk_1546790C8, [3]) \
	X(void *, unk_154660310, [3]) X(void *, unk_154660328, [3]) X(void *, unk_15467D118, [3]) X(void *, unk_15467D0D0, [3]) \
	X(void *, unk_15467D0B0, [4]) X(void *, unk_15467D0E8, [3]) X(GfxBuffer, unk_14A8607D0, [3]) X(GfxBuffer, unk_14A860740, [3]) \
	X(GfxBuffer, unk_14A860640, [3]) X(GfxBuffer, unk_14A8605A0, [3]) X(GfxBuffer, unk_14A8606C0, [3]) X(GfxBuffer, unk_14A860500, [3]) \
	X(GfxBuffer, unk_14A508640, [3]) X(GfxBuffer, unk_14A860870, [4]) X(GfxBuffer, unk_14A860460, [3]) X(float, unk_148704970, [4]) \
	X(GfxMeshData, unk_1487049B8, [24]) X(GfxMeshData, unk_148704EF8, [3]) X(char, unk_14A508AE0, [4 * SCENE_BUFFER_STRIDE]) \
	X(GfxSmallConstants, unk_14A322870, [30]) X(void *, unk_1486C3968, ) X(GfxCountedMemory, unk_14A503F40, [4]) \
	X(GfxCountedMemory, unk_14A503A60, [4]) X(GfxPoolMemory, unk_15488FA50, [4]) X(GfxPoolMemory, unk_15488F9B0, [4]) \
	X(char, unk_14A503FA0, [FRONTEND_BUFFERS * FRONTEND_BUFFER_STRIDE]) X(char, unk_14B21EE80, [4 * 0x21F0]) \
	X(GfxBuffer, unk_14A06DC60, [6 * 0x4A0A8 / sizeof(GfxBuffer) + 4]) X(GfxBuffer, unk_149FADB40, [6 * 0x18030 / sizeof(GfxBuffer) + 1]) X(GfxImage, unk_147C8D700, [2]) X(GfxRWTexture, unk_147C8D6E0, [2]) \
	X(void *, unk_150042D58, ) X(char *, unk_1430FA790, ) X(char, unk_1484B2B00, [0x200080]) X(char, unk_148A65B00, [0xC0100]) \
	X(char, unk_148B4AC00, [0x6000]) X(char, unk_148BEBF80, [0x23000]) X(char, unk_148C14060, [0x160]) X(bool, unk_150446E7B, ) \
	X(GfxIndexBufferState, unk_14A32C1E0, ) X(GfxImage, unk_150446D60, ) X(void *, unk_150446E68, ) X(void *, unk_150446E70, ) \
	X(GfxImage *, unk_1486EFAE8, ) X(GfxGlyphMemory, unk_15065F490, ) X(GfxCorona, unk_1484B08C0, [CORONA_COUNT]) X(GfxImage, unk_14FEB3A30, ) \
	X(void *, unk_14FE33198, ) X(void *, unk_1548A2C88, ) X(char, unk_143B10F80, [0x2300]) X(bool, unk_14F2B48B6, ) X(float, unk_14A333F7C, )
#define X(type, name, count) alignas(16) type name count;
GLOBALS(X)
#undef X
extern char unk_1486C3970[];
char unk_1486C3970[sizeof(GfxImage)];
char unk_1546607B0[4][0x6240], unk_1546790E0[4][0xFF0], unk_15467D130[4][0x1960], unk_15465F930[3][0x110], unk_14A32C778[16], unk_149AD7A50[16];
GfxMeshData unk_148704FE0[6], unk_148705130[6], unk_148705280[6], unk_1487053D0[6];
extern const char unk_142ECC630[0x400];
const char unk_142ECC630[0x400] = {1, 2, 3, 4, 5};
extern const void *const unk_142F27760[];
const void *const unk_142F27760[4] = {};
extern const unsigned char unk_142EC7630[0xD2C];
const unsigned char unk_142EC7630[0xD2C] = {9, 8, 7};
char unk_150447490[0x200000];
void *(*unk_14310FEC0)(void *, unsigned int, int, int, void *, const char *, int) = MakeHeap;
void *unk_1486EFA90 = (void *)0x90, *unk_1486EFAA8 = (void *)0xA8;
void *unk_150446E80;
bool unk_14FEB3B6E;

// ---- the test ------------------------------------------------------------------------------------------------------
static const struct Region { const char *name; void *at; size_t size; } s_regions[] = {
#define X(type, name, count) {#name, (void *)&name, sizeof(name)},
	GLOBALS(X)
#undef X
	{"the fences", unk_1486F0F18, sizeof(unk_1486F0F18)}, {"the next fence", &unk_1486F0F58, sizeof(unk_1486F0F58)}, {"the quad", &unk_148704980, sizeof(unk_148704980)},
	{"the input", unk_1484B11A0, STATE_INPUT_SIZE}, {"the vertex buffer", &gfxBuf_dynamicVertexBuffer, sizeof(gfxBuf_dynamicVertexBuffer)},
	{"the 16-bit buffer", &unk_14A32C210, sizeof(unk_14A32C210)}, {"the raw buffer", &unk_14A32C240, sizeof(unk_14A32C240)},
	{"the index buffer", &unk_14A32C238, sizeof(unk_14A32C238)}, {"$whiteArray", unk_1486C3970, sizeof(GfxImage)},
};

static u64 HashMemory()
{
	u64 hash = 0;
	for (size_t at = 0; at < s_memoryUsed; at += 8)
		if (const u64 word = *(const u64 *)(s_memory + at))
			hash = (hash ^ (word + at)) * 0x100000001B3ull;
	return hash;
}

static u8 s_whitePixels[8 * 8 * 4 + 4 * 4 * 4];

// Runs the start on one side and keeps what it left in the globals.
static char *RunStart(int side, const GfxWindowParms *parms, u64 *hash)
{
	size_t total = 0;
	for (const Region &r : s_regions)
		total += r.size, memset(r.at, 0, r.size);
	memset(unk_1484B08C0, 0xCC, sizeof(unk_1484B08C0));  // what the start sets to 0
	unk_1486F0F58 = 5;
	memset(gfxCmdBufSourceState, 0, STATE_ROOM);
	munmap(s_memory, MEMORY_ROOM);
	mmap(s_memory, MEMORY_ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
	s_memoryUsed = 0;
	s_log[0] = 0;
	s_statistics = s_statisticsHash = s_errors = 0;
	s_copies[side] = 0;
	UseVulkan(side == 1);
	GfxImage *white = s_whiteNow = &s_white[side];
	memset(white, 0, sizeof(*white));
	const D3D11_SUBRESOURCE_DATA pixels[2] = {{s_whitePixels, 32, 0}, {s_whitePixels + 256, 16, 0}};
	Image_Create2DTextureArray(white, 8, 8, 1, 2, 0, DXGI_FORMAT_R8G8B8A8_UNORM, pixels);
	white->width = white->height = 8, white->depth = 1, white->levelCount = 2, white->streaming = 3, white->format = DXGI_FORMAT_R8G8B8A8_UNORM;
	CHECK(::sub_141DAB5A0(parms), "the start failed");
	CHECK(!s_errors, "%u errors: %s", s_errors, gfxVk.error);
	*hash = HashMemory();
	char *kept = (char *)malloc(total), *at = kept;
	for (const Region &r : s_regions)
		memcpy(at, r.at, r.size), at += r.size;
	return kept;
}

static void StartBothWays(const GfxWindowParms *parms)
{
	void *const device = dx_device, *const context = dx_context;
	for (u8 &p : s_whitePixels)
		p = (u8)Random(256);
	s_memory = (char *)mmap(nullptr, MEMORY_ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	char *kept[2], log[2][sizeof(s_log)];
	u64 hash[2];
	u32 statistics[2], statisticsHash[2];
	size_t used[2];
	for (int side = 0; side < 2; side++)
	{
		dx_device = side ? device : (void *)&s_deviceObject;
		dx_context = side ? context : (void *)&s_nullObject;
		kept[side] = RunStart(side, parms, &hash[side]);
		memcpy(log[side], s_log, sizeof(s_log));
		statistics[side] = s_statistics, statisticsHash[side] = s_statisticsHash, used[side] = s_memoryUsed;
		CHECK((unk_150446E80 != nullptr) == !side, "the texture glyphs are written to first");
		unk_150446E80 = nullptr;
	}
	CHECK(!strcmp(log[0], log[1]), "other steps:\n%s\nthe original's:\n%s", log[1], log[0]);
	CHECK(!strcmp(log[0], "store;targets 32 24 64 48 0 0;heap 200000 2 2 FreeType;modules 0xf7f7;glyphs;AFC0;6C50;callback 1 1;frame;noise;event 1 0;"
		"thread 1 15;resume 0x7e7e;28B0;materials;"), "the steps: %s", log[0]);
	CHECK(statistics[0] == statistics[1] && statisticsHash[0] == statisticsHash[1], "the memory statistics differ (%u, %u)", statistics[0], statistics[1]);
	CHECK(used[0] == used[1] && hash[0] == hash[1], "the memory asked for differs (%zu, %zu)", used[0], used[1]);
	CHECK(s_copies[0] == 3 && s_copies[1] == 3, "%u copies of $white, the original %u", s_copies[1], s_copies[0]);
	u32 objects = 0;
	const char *a = kept[0], *b = kept[1];
	for (const Region &r : s_regions)
	{
		for (size_t at = 0; at < r.size; at += 8)
		{
			u64 want = 0, got = 0;
			const size_t n = r.size - at < 8 ? r.size - at : 8;
			memcpy(&want, a + at, n), memcpy(&got, b + at, n);
			if (want == got)
				continue;
			bool fake = false;
			for (u32 i = 0; i < s_fakeCount && !fake; i++)
				fake = (u64)s_fakeList[i] == want;
			char what[64];
			snprintf(what, sizeof(what), "%s +%zX", r.name, at);
			CHECK(fake, "%s: %llX, the original's %llX", what, got, want);
			if (fake)
				CompareView(what, (const void *)want, (void *)got), objects++;
		}
		a += r.size, b += r.size;
	}
	CHECK(objects > 800, "only %u objects made", objects);
	printf("%u objects, %zu MB\n", objects, used[1] >> 20);

	const GfxTextureObject *array = (const GfxTextureObject *)((GfxViewObject *)((GfxImage *)unk_1486C3970)->texture)->resource;
	const u8 nothing[64] = {};
	for (u32 slice = 0; slice < 3; slice++)
	{
		CheckLevel("$whiteArray", const_cast<GfxTextureObject *>(array), 0, slice, s_whitePixels, 256);
		CheckLevel("$whiteArray", const_cast<GfxTextureObject *>(array), 1, slice, nothing, 64);
	}
	for (int side = 0; side < 2; side++)
	{
		UseVulkan(side == 1);
		s_glyphsFail = 1;
		unk_150446E68 = nullptr;
		dx_device = side ? device : (void *)&s_deviceObject;
		CHECK(!::FontCache_Init(), "FreeType's failure goes unnoticed");
		CHECK(::FontCache_Init(), "a glyph cache that is there");  // the test's FreeType leaves a library all the same
	}
	dx_device = device, dx_context = context;
	UseVulkan(true);
}

enum : DWORD { SHOWS = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP, FIRST = SHOWS | DISPLAY_DEVICE_PRIMARY_DEVICE };
static DEVMODEA Mode(u32 width, u32 height, u32 rate, u32 bits = 32)
{
	DEVMODEA mode = {};
	mode.dmPelsWidth = width, mode.dmPelsHeight = height, mode.dmDisplayFrequency = rate, mode.dmBitsPerPel = bits;
	return mode;
}

static bool Ends(void (*call)())
{
	if (setjmp(s_ended))
		return true;
	call();
	return false;
}

static int StartTest(u64 number)
{
	s_random = number + 77;
	static const Monitor one[] = {{"\\\\.\\DISPLAY1", FIRST, 0, 0, {Mode(1920, 1080, 144), Mode(640, 480, 60), Mode(1920, 1080, 60), Mode(1024, 768, 60, 16),
		Mode(1920, 1080, 60), Mode(800, 600, 1), Mode(1280, 599, 60), Mode(799, 600, 60)}, 1920, 1080, 60}};
	static const Monitor several[] = {{"off", 0, 0, 0, {Mode(800, 600, 60)}, 800, 600, 60},
		{"left", SHOWS, -1280, 40, {Mode(1280, 1024, 75), Mode(1280, 960, 75)}, 1280, 1024, 75},
		{"mirror", SHOWS | DISPLAY_DEVICE_MIRRORING_DRIVER, 0, 0, {Mode(800, 600, 60)}, 800, 600, 60},
		{"main", FIRST, 0, 0, {Mode(2560, 1440, 165)}, 2560, 1440, 165},
		{"small", SHOWS, 2560, 0, {Mode(640, 480, 60)}, 720, 480, 0}};
	static Monitor many[10];
	for (Monitor &m : many)
		m = {"unknown", SHOWS, 0, 0, {}, 0, 0, 0};
	static const struct
	{
		const Monitor *monitors;
		u32 count, windowOn;
		int number, fullscreen, fullscreenThen, current;
		bool lowest;
		int place[4], size[2];
		const char *modes, *settings;
	} cases[] = {
		{one, 1, 0, 0, 1, 2, 1, false, {0, 0, 1920, 1080}, {1920, 1080}, "800x600@60 1920x1080@60 1920x1080@144;", "2FF0;chosen 0;saved 0;"},
		{several, 5, 1, 2, 0, 0, 2, true, {-1280, 40, 1280, 1024}, {1280, 1024}, "2560x1440@165;1280x960@75 1280x1024@75;720x480@60;", "2FF0;low;"},
		{many, 10, 99, 3, 2, 2, 0, false, {0, 0, 1111, 777}, {1111, 777}, "1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;",
			"2FF0;chosen 0;saved 0;"},
	};
	const auto &c = cases[number % 3];

	// what can stop the game from starting
	s_monitorTotal = 0;
	CHECK(Ends(gfxvk::sub_141DAA790) && strstr(s_log, "ended: No monitor") && !gfxVk.device, "without a monitor: %s", s_log);
	s_monitors = c.monitors, s_monitorTotal = c.count, s_windowOn = c.windowOn;
	s_log[0] = 0;
	g_noVulkan = true;
	CHECK(Ends(gfxvk::sub_141DAA790) && strstr(s_log, "ended: Vulkan could not be started: ") && !dx_device, "without Vulkan: %s", s_log);
	g_noVulkan = false;
	s_log[0] = 0;

	s_r_monitor = c.number, s_r_fullscreen = c.fullscreen, s_r_currentMonitor = 99;
	unk_158835227 = c.lowest;
	dx_gpuCount = 7, dx_nvapiInitialized = dx_stereoActivated = true;
	CHECK(!Ends(gfxvk::sub_141DAA790), "%s", s_log);
	CHECK(!strcmp(s_log, c.settings), "the settings: %s", s_log);
	CHECK(s_unk_1486BEFB8 == !c.lowest, "whether settings were chosen");
	char listed[1024] = "";
	for (int i = 0; i < dx_monitorCount; i++)
		for (u32 m = 0; m < dx_modeCount[i]; m++)
		{
			const DXGI_MODE_DESC *mode = &dx_modes[i][m];
			CHECK(mode->Format == DXGI_FORMAT_R8G8B8A8_UNORM && mode->RefreshRate.Denominator == 1, "a mode's format");
			sprintf(listed + strlen(listed), "%ux%u@%u%c", mode->Width, mode->Height, mode->RefreshRate.Numerator, m + 1 == dx_modeCount[i] ? ';' : ' ');
		}
	CHECK(!strcmp(listed, c.modes) && s_r_monitorCount == dx_monitorCount, "%d monitors: %s", dx_monitorCount, listed);
	CHECK(dx_gpuCount == 1 && dx_gpuCountDetected == 1 && !dx_nvapiInitialized && !dx_stereoActivated && unk_1486F0F5C == 2, "one GPU, no extensions");
	CHECK(s_r_fullscreen == c.fullscreenThen, "r_fullscreen is %d", s_r_fullscreen);
	CHECK(!strcmp(unk_159B7FA4C, gfxVk.properties.deviceName) && unk_159B7FA48 > 0, "the card: %s, %d MB", unk_159B7FA4C, unk_159B7FA48);
	CHECK(((GfxObject *)dx_device)->kind == GFXOBJ_DEVICE && ((GfxObject *)dx_context)->kind == GFXOBJ_CONTEXT && gfxVk.recording, "the device");
	int place[4];
	gfxvk::sub_141DA9270(&place[0], &place[1], &place[2], &place[3]);
	CHECK(!memcmp(place, c.place, sizeof(place)), "the monitor chosen: %d %d %d %d", place[0], place[1], place[2], place[3]);
	s_log[0] = 0;
	gfxvk::sub_141DA94D0();
	char mode[64];
	sprintf(mode, "mode %dx%d 0;", c.place[2], c.place[3]);
	CHECK(!strcmp(s_log, mode), "the borderless mode: %s", s_log);
	gfxvk::sub_141DAC020();
	CHECK(s_r_currentMonitor == 99, "the window's monitor before there is a window");

	// the window, then everything else
	GfxWindowParms parms = {};
	parms.hwnd = win_hWnd;
	parms.displayWidth = 64, parms.displayHeight = 48;
	CHECK(gfxvk::sub_141DAB250(&parms) == 0 && dx_swapChain && gfxVk.swap.surface, "the window: %s", gfxVk.error);
	CHECK(dx_monitorWidth == c.size[0] && dx_monitorHeight == c.size[1] && dx_monitorSizeKnown, "the window's monitor: %dx%d", dx_monitorWidth, dx_monitorHeight);
	CHECK(s_r_currentMonitor == c.current, "the window is on monitor %d", s_r_currentMonitor);
	CHECK(s_rawInput == 1, "raw input");
	s_context = (GfxContext *)dx_context;
	for (u32 i = 0; i < 12; i++)
	{
		const GfxBufferObject *buffer = (const GfxBufferObject *)dx_constantBuffers[i];
		CHECK((buffer != nullptr) == s_constantBufferUsed[i], "constant buffer %u", i);
		if (buffer)
			CHECK(buffer->size == s_constantBufferSize[i] && buffer->constantSlot == (int)i && s_context->constants[GFXVK_PS][i] == buffer, "constant buffer %u", i);
	}
	s_r_fullscreen = 0;  // the borderless size was asked for above; the original asks DXGI for it
	RememberDirect3D();
	CHECK(GfxVkBuffer_Create(&s_readback, 1 << 20, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true), "readback");
	MakeTarget(&s_targets[0], 1, 64, 1, 1, true);
	MakeTarget(&s_targets[RENDER_TARGET_BACK_BUFFER], 1, 64, 1, 1, true);
	StartBothWays(&parms);
	memset(&s_targets[RENDER_TARGET_BACK_BUFFER], 0, sizeof(GfxRenderTarget));
	vidConfig_displayWidth = 64, vidConfig_displayHeight = 48;
	sub_141DD27B0(&s_targets[RENDER_TARGET_BACK_BUFFER]);
	for (u32 i = 0; i < 3; i++)
	{
		gfxvk::sub_141D46720();
		CHECK(GfxVk_LastPresented(), "a frame isn't shown: %s", gfxVk.error);
	}
	s_context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	return s_failures;
}
